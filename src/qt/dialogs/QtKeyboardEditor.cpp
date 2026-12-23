// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtKeyboardEditor.h"

#include <algorithm>
#include "QtSizedDialogPlacement.h"
#include "QtActionKeys.h"
#include "QtDialogControls.h"
#include "QtDialogListBox.h"
#include "../controls/QtControlPainter.h"
#include "../platform/QtDpiImage.h"
#include "common/ui/KeyboardEditorLayout.h"
#include "texts.rh2"
#include <QInputMethodEvent>
#include <QWheelEvent>

namespace sally::qt
{
    namespace k = ui::keyboard;
    namespace
    {
        std::wstring Resource(const CLanguageCatalog& language, unsigned id)
        {
            const auto* value = language.FindStringPointer(id);
            return value ? *value : std::wstring{};
        }
        SalLangDialog EditorTemplate(const CLanguageCatalog& lang, const configuration::FontSetting& font, int dpi)
        {
            SalLangDialog d;
            d.Name = "SallyKeyboardShortcuts";
            d.Caption = Resource(lang, IDS_KEY_TITLE);
            d.Style = {"WS_POPUP", "WS_CAPTION", "WS_SYSMENU", "WS_THICKFRAME", "DS_MODALFRAME", "DS_SETFONT"};
            d.Font = QtConfigurationFont(font, dpi, lang.LangId());
            d.HasFont = true;
            d.Rect = {0, 0, 420, 260};
            auto add = [&](int id, const wchar_t* type, std::vector<std::string> flags, unsigned text = 0)
            {
                SalLangControl c;
                c.Id = id;
                c.Class = type;
                c.Style = std::move(flags);
                c.Style.insert(c.Style.end(), {"WS_CHILD", "WS_VISIBLE"});
                if (text)
                    c.Text = Resource(lang, text);
                c.Rect = {0, 0, 10, id == k::Context ? 120 : 10};
                d.Controls.push_back(std::move(c));
            };
            add(k::QueryLabel, L"Static", {}, IDS_ACTION_SEARCH);
            add(k::Query, L"Edit", {"WS_TABSTOP", "WS_BORDER", "ES_AUTOHSCROLL"});
            add(k::Commands, L"SysListView32", {"WS_TABSTOP", "WS_BORDER", "LVS_REPORT", "LVS_SINGLESEL", "LVS_SHOWSELALWAYS"}, IDS_ACTION_COMMAND);
            add(k::BindingLabel, L"Static", {}, IDS_KEY_BINDINGS);
            add(k::Bindings, L"ListBox", {"WS_TABSTOP", "WS_BORDER", "WS_VSCROLL", "LBS_NOTIFY", "LBS_NOINTEGRALHEIGHT"});
            add(k::ContextLabel, L"Static", {}, IDS_KEY_CONTEXT);
            add(k::Context, L"ComboBox", {"WS_TABSTOP", "CBS_DROPDOWNLIST", "WS_VSCROLL"});
            add(k::Record, L"Button", {"WS_TABSTOP", "BS_AUTOCHECKBOX", "BS_PUSHLIKE"}, IDS_KEY_RECORD);
            add(k::Recorded, L"Edit", {"WS_TABSTOP", "WS_BORDER", "ES_READONLY", "ES_AUTOHSCROLL"});
            for (const auto& b : {std::pair<int, unsigned>{k::Add, IDS_KEY_ADD}, {k::Replace, IDS_KEY_REPLACE}, {k::Remove, IDS_KEY_REMOVE}, {k::Reset, IDS_KEY_RESET}, {k::Swap, IDS_KEY_SWAP}, {k::Apply, IDS_KEY_APPLY}, {1, IDS_KEY_SAVE}, {2, IDS_ACTION_CANCEL}})
                add(b.first, L"Button", {"WS_TABSTOP", b.first == 1 ? "BS_DEFPUSHBUTTON" : "BS_PUSHBUTTON"}, b.second);
            add(k::Status, L"Edit", {"WS_TABSTOP", "WS_VSCROLL", "ES_MULTILINE", "ES_READONLY", "ES_AUTOVSCROLL"});
            return d;
        }
    }

    QtKeyboardEditor::QtKeyboardEditor(const CLanguageCatalog& language, std::shared_ptr<const commands::CommandCatalog> catalog,
                                       commands::BindingMap preset, commands::BindingSettings applied, const std::wstring& action,
                                       Commit commit, std::function<bool(const commands::Action&)> supported,
                                       const configuration::FontSetting& font, QWidget* owner)
        : QtDialogHost(EditorTemplate(language, font, owner ? qRound(96 * owner->devicePixelRatioF()) : 96), QtControls(), owner), language_(language), catalog_(std::move(catalog)),
          preset_(std::move(preset)), draft_(*catalog_, preset_, std::move(applied)), commit_(std::move(commit)), supported_(std::move(supported)), selected_(action)
    {
        setObjectName("keyboardShortcuts");
        for (int id : {k::Query, k::Recorded, k::Status})
            static_cast<QtDialogEdit*>(Control(id))->CreatedBeforeLayout();
        for (const auto& [id, metadata] : catalog_->All())
        {
            const auto label = Label(id);
            if (!label.empty())
                rows_.push_back({id, label, metadata.Category.empty() ? String(metadata.CategoryResource) : metadata.Category, metadata.Aliases, true, {}, metadata.Provider});
        }
        list_ = ReplaceControl<QtDialogListView>(k::Commands);
        list_->InsertColumn(String(IDS_ACTION_COMMAND), false);
        list_->SetFullRowSelect(true);
        list_->SetDisplayInfo([this](int i, int)
                              { return rows_.at(hits_.at(i).Index).Name; }, {});
        list_->SetOnChanged([this]
                            {if(!updating_) SelectAction(); });
        aliasesBox_ = ReplaceControl<QtDialogListBox>(k::Bindings);
        auto aliasText = [this](int i)
        {
            const auto& alias = aliases_.at(i);
            return QtActionChordText(alias.Key) + L" \u2014 " + ContextName(alias.Context);
        };
        aliasesBox_->SetTextRows(aliasText);
        aliasesBox_->SetSelChange([this](int)
                                  {if(!updating_) SelectBinding(); });
        contextBox_ = static_cast<QtDialogListCombo*>(Control(k::Context));
        contextBox_->SetSelChange([this](int)
                                  {if(!updating_) CheckConflicts(); });
        MakeResizable();
        setWindowFlag(Qt::MSWindowsFixedSizeDialogHint, false);
        Filter();
        SetFocusToId(k::Query);
        KeepOwnFocus();
    }

    int QtKeyboardEditor::Scale(int value) const { return (value * std::max(16, Text().Metrics().height) + 8) / 16; }
    std::wstring QtKeyboardEditor::String(unsigned id) const { return Resource(language_, id); }
    std::wstring QtKeyboardEditor::Label(const std::wstring& id) const
    {
        const auto* a = catalog_->Find(id);
        if (a == nullptr)
            return id;
        auto label = commands::DisplayActionText(a->Label.empty() ? String(a->LabelResource) : a->Label);
        return labels_ ? labels_(*a, std::move(label)) : label;
    }
    void QtKeyboardEditor::SetLabels(std::function<std::wstring(const commands::Action&, std::wstring)> labels)
    {
        labels_ = std::move(labels);
        for (auto& row : rows_)
            if (auto label = Label(row.Id); !label.empty())
                row.Name = std::move(label);
        Filter();
    }
    std::wstring QtKeyboardEditor::ContextName(const std::wstring& id) const
    {
        const std::pair<const wchar_t*, unsigned> names[] = {{L"core.main", IDS_KEY_CONTEXT_MAIN}, {L"core.main.panel", IDS_KEY_CONTEXT_PANEL}, {L"core.main.edit", IDS_KEY_CONTEXT_TEXT}, {L"core.main.command-line", IDS_KEY_CONTEXT_COMMANDLINE}, {L"core.viewer", IDS_KEY_CONTEXT_VIEWER}, {L"core.find", IDS_KEY_CONTEXT_FIND}, {L"core.find.results", IDS_KEY_CONTEXT_RESULTS}, {L"core.find.criteria", IDS_ACTION_FIND_CRITERIA}, {L"core.find.settings", IDS_ACTION_FIND_SETTINGS}, {L"core.find.ignore-list", IDS_ACTION_FIND_IGNORE_LIST}, {L"core.find.duplicates", IDS_ACTION_FIND_DUPLICATES}, {L"core.find.messages", IDS_ACTION_FIND_LOG}, {L"core.find.settings.list", IDS_ACTION_FIND_SETTINGS_NAMES}, {L"core.find.ignore-list.list", IDS_ACTION_FIND_IGNORE_NAMES}};
        for (const auto& n : names)
            if (id == n.first)
                return String(n.second);
        if (id.find(L"core.main.panel.") == 0)
        {
            auto name = commands::DisplayActionText(String(id.find(L".tree") != std::wstring::npos ? IDS_TREE_TOGGLE : IDS_KEY_CONTEXT_PANEL));
            if (id != L"core.main.panel.tree")
                name += L" \u2014 " + String(id.find(L".typing") != std::wstring::npos ? IDS_FOLDER_TYPING : IDS_FOLDER_BROWSING);
            return name;
        }
        return String(IDS_KEY_CONTEXT_PLUGIN) + L" \u2014 " + id.substr(id.find_last_of(L'.') + 1);
    }
    void QtKeyboardEditor::PlaceOnScreen(const QRect& work, const QRect& owner, const QMargins& frame, bool nativeFrame)
    {
        PlaceResizableDialog(*this, work, owner, frame, nativeFrame, {Scale(940), Scale(630)},
                             {Scale(820), Scale(580)}, Scale(24), Scale(40));
    }
    void QtKeyboardEditor::ClientResized()
    {
        if (!list_)
            return;
        const int content = std::max(height(), Scale(380));
        scroll_ = std::clamp(scroll_, 0, content - height());
        const int column = k::PlaceControls(width(), content, [this](int n)
                                            { return Scale(n); }, [this](int id, int x, int y, int w, int h)
                                            { SetControlRect(id, QRect(x, y - scroll_, std::max(1, w), id == k::Context ? Text().Metrics().height + 8 : std::max(1, h))); });
        list_->SetColumnWidth(0, std::max(1, column));
    }
    void QtKeyboardEditor::wheelEvent(QWheelEvent* event)
    {
        if (WheelToControl(event))
            return;
        if (height() < Scale(380) && event->angleDelta().y())
        {
            scroll_ -= event->angleDelta().y() * Scale(28) / 120;
            ClientResized();
            event->accept();
            return;
        }
        QWidget::wheelEvent(event);
    }
    void QtKeyboardEditor::Filter()
    {
        hits_ = commands::SearchLiteralNames(rows_, Control(k::Query)->Text(), false);
        int chosen = hits_.empty() ? -1 : 0;
        for (size_t i = 0; i < hits_.size(); ++i)
            if (rows_[hits_[i].Index].Id == selected_)
                chosen = static_cast<int>(i);
        updating_ = true;
        std::vector<bool> flags(hits_.size(), false);
        if (chosen >= 0)
            flags[chosen] = true;
        list_->SetItemCount(static_cast<int>(hits_.size()));
        list_->SetItemStates(flags, chosen);
        updating_ = false;
        SelectAction();
    }
    void QtKeyboardEditor::SelectAction()
    {
        const int index = list_->FocusedItem();
        selected_ = index >= 0 && static_cast<size_t>(index) < hits_.size() ? rows_[hits_[index].Index].Id : std::wstring{};
        ShowBindings();
    }
    void QtKeyboardEditor::ShowBindings()
    {
        const int oldContext = contextBox_->Selected();
        const auto prior = contextAction_ == selected_ && oldContext >= 0 && static_cast<size_t>(oldContext) < contexts_.size()
                               ? contexts_[oldContext]
                               : std::wstring{};
        contextAction_ = selected_;
        updating_ = true;
        aliasesBox_->ResetContent();
        aliases_.clear();
        contexts_.clear();
        const auto* action = catalog_->Find(selected_);
        std::vector<std::wstring> labels;
        if (action)
        {
            const auto bindings = draft_.Effective();
            aliases_ = bindings.at(selected_);
            for (const auto& [scope, interval] : catalog_->Graph().SubtreeIntervals())
                if (catalog_->Supports(*action, scope))
                {
                    contexts_.push_back(scope);
                    labels.push_back(ContextName(scope));
                }
        }
        for (size_t i = 0; i < aliases_.size(); ++i)
            aliasesBox_->InsertRow(-1);
        aliasesBox_->SetCurSel(aliases_.empty() ? -1 : 0);
        contextBox_->SetItems(std::move(labels));
        const auto preferred = prior.empty() && action && !action->Contexts.empty() ? action->Contexts.front() : prior;
        const auto it = std::find(contexts_.begin(), contexts_.end(), preferred);
        contextBox_->SetSelected(it != contexts_.end() ? static_cast<int>(it - contexts_.begin()) : contexts_.empty() ? -1
                                                                                                                      : 0);
        updating_ = false;
        SelectBinding();
    }
    void QtKeyboardEditor::SelectBinding()
    {
        int i = aliasesBox_->Selected();
        if (i >= 0 && static_cast<size_t>(i) < aliases_.size())
        {
            auto at = std::find(contexts_.begin(), contexts_.end(), aliases_[i].Context);
            if (at != contexts_.end())
                contextBox_->SetSelected(static_cast<int>(at - contexts_.begin()));
        }
        CheckConflicts();
    }
    void QtKeyboardEditor::Detail(const std::wstring& message)
    {
        auto detail = message;
        if (!selected_.empty())
        {
            if (!detail.empty())
                detail += L"\r\n";
            detail += Label(selected_);
            if (auto a = catalog_->Find(selected_); a && !a->Provider.empty())
                detail += L"\r\n" + String(IDS_ACTION_PROVIDER) + L": " + a->Provider;
        }
        Control(k::Status)->SetText(detail);
        Repaint();
    }
    void QtKeyboardEditor::CheckConflicts()
    {
        collisions_.clear();
        const auto* action = catalog_->Find(selected_);
        const bool editable = action && supported_(*action);
        const int alias = aliasesBox_->Selected(), scope = contextBox_->Selected();
        const bool key = chord_.Valid() && scope >= 0 && static_cast<size_t>(scope) < contexts_.size();
        if (key)
            for (const auto& [id, list] : draft_.Effective())
                for (size_t i = 0; i < list.size(); ++i)
                    if (!(id == selected_ && static_cast<int>(i) == alias) && list[i].Key == chord_ &&
                        catalog_->Graph().Overlaps(contexts_[scope], list[i].Context))
                        collisions_.emplace_back(id, i);
        Control(k::Record)->SetEnabled(editable);
        Control(k::Reset)->SetEnabled(editable && action->DefaultsKnown);
        Control(k::Remove)->SetEnabled(editable && alias >= 0);
        Control(k::Replace)->SetEnabled(editable && key && alias >= 0);
        Control(k::Add)->SetEnabled(editable && key);
        Control(k::Swap)->SetEnabled(editable && !recording_ && alias >= 0 && collisions_.size() == 1 &&
                                     collisions_[0].first != selected_ && supported_(*catalog_->Find(collisions_[0].first)));
        std::wstring message;
        if (!collisions_.empty())
        {
            message = String(IDS_KEY_CONFLICT);
            for (const auto& collision : collisions_)
                message += L"\r\n" + Label(collision.first);
            if (collisions_.size() > 1)
                message += L"\r\n" + String(IDS_KEY_MULTI);
        }
        Detail(!editable && action ? String(IDS_ACTION_UNAVAILABLE) : message);
    }
    void QtKeyboardEditor::Recording(bool active)
    {
        recording_ = active;
        static_cast<QtDialogCheck*>(Control(k::Record))->SetChecked(active);
        if (active)
            SetFocusToId(k::Recorded);
        Detail(String(active ? IDS_KEY_PRESS : IDS_KEY_DRAFT));
    }
    void QtKeyboardEditor::keyPressEvent(QKeyEvent* event)
    {
        if (recording_ && ControlAtIndex(FocusIndex()) != Control(k::Recorded))
            Recording(false);
        if (recording_)
        {
            event->accept();
            if (composing_ || event->isAutoRepeat())
                return;
            if (event->key() == Qt::Key_Escape)
            {
                Recording(false);
                return;
            }
            if (event->key() == Qt::Key_F4 && event->modifiers() & Qt::AltModifier)
            {
                Recording(false);
                End(2);
                return;
            }
            const auto key = QtActionChord(*event);
            if (!key.Valid())
                return;
            chord_ = key;
            Control(k::Recorded)->SetText(QtActionChordText(key));
            Recording(false);
            CheckConflicts();
            return;
        }
        QtDialogHost::keyPressEvent(event);
    }
    void QtKeyboardEditor::inputMethodEvent(QInputMethodEvent* event)
    {
        composing_ = !event->preeditString().isEmpty();
        QWidget::inputMethodEvent(event);
    }
    void QtKeyboardEditor::Clicked(uint32_t id)
    {
        if (id == k::Record)
            Recording(static_cast<QtDialogCheck*>(Control(k::Record))->Checked());
    }
    void QtKeyboardEditor::EditUpdated(uint32_t id)
    {
        if (id == k::Query)
            Filter();
    }
    void QtKeyboardEditor::Command(uint32_t id)
    {
        if (id == 2)
        {
            if (recording_)
                Recording(false);
            else
                End(2);
            return;
        }
        if (id == 1 || id == k::Apply)
        {
            if (recording_ || composing_)
                return;
            if (!commit_(draft_.Settings(), id == 1))
            {
                Detail(String(id == 1 ? IDS_KEY_SAVE_FAILED : IDS_KEY_INVALID));
                return;
            }
            if (id == 1)
                End(1);
            else
                Detail(String(IDS_KEY_APPLIED));
            return;
        }
        const int i = aliasesBox_->Selected(), scope = contextBox_->Selected();
        bool changed = false;
        if (id == k::Remove && i >= 0)
            changed = draft_.Remove(selected_, i);
        else if (id == k::Reset)
            changed = draft_.Reset(selected_);
        else if (id == k::Add || id == k::Replace || id == k::Swap)
        {
            if (scope < 0 || static_cast<size_t>(scope) >= contexts_.size() || !chord_.Valid())
                return;
            const commands::Binding b{contexts_[scope], chord_};
            if (QtActionReserved(*catalog_, preset_, b) || std::find(reserved_.begin(), reserved_.end(), b.Key) != reserved_.end())
            {
                Detail(String(IDS_KEY_RESERVED));
                return;
            }
            CheckConflicts();
            if (id == k::Swap && i >= 0 && collisions_.size() == 1)
                changed = draft_.Swap(selected_, i, collisions_[0].first, collisions_[0].second);
            else if (!collisions_.empty())
                return;
            else if (id == k::Add)
                changed = draft_.Add(selected_, b);
            else if (id == k::Replace && i >= 0)
                changed = draft_.Replace(selected_, i, b);
        }
        else
        {
            QtDialogHost::Command(id);
            return;
        }
        if (changed)
            ShowBindings();
        Detail(String(changed ? IDS_KEY_DRAFT : IDS_KEY_INVALID));
    }
}
