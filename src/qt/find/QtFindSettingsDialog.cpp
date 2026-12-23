// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtFindSettingsDialog.h"
#include "dialogs/QtDialogControls.h"
#include "dialogs/QtDialogListBox.h"
#include "dialogs/QtMessageBox.h"
#include "platform/QtThemeParts.h"
#include "common/ConfigHotPaths.h"
#include "lang/lang.rh"
#include "texts.rh2"
#include <algorithm>

namespace sally::qt
{
    QtFindSettingsDialog::QtFindSettingsDialog(const CLanguageCatalog& catalog, std::shared_ptr<QtFindKept> kept,
                                               find::FindPreset current, QWidget* parent)
        : QtDialogHost(*catalog.FindDialog(IDD_FINDSETTINGS), QtControls(), parent), catalog_(catalog),
          kept_(std::move(kept)), revision_(kept_->revision), current_(std::move(current)), draft_(kept_->presets),
          list_(ReplaceControl<QtDialogListBox>(IDC_FFS_NAMES)), header_(ReplaceControl<QtDialogToolbarHeader>(IDC_FFS_NAMESLABEL)),
          bold_(QtDialogFont(catalog.FindDialog(IDD_FINDSETTINGS)->Font.Face, catalog.FindDialog(IDD_FINDSETTINGS)->Font.Size, 700, false))
    {
        kept_->managing = true;
        setObjectName("findSettingsDialog");
        std::vector<std::wstring> tips;
        for (unsigned id : {IDS_EDTLB_MODIFY, IDS_EDTLB_NEW, IDS_EDTLB_DELETE, IDS_EDTLB_SORT, IDS_EDTLB_UP, IDS_EDTLB_DOWN})
            tips.push_back(String(id));
        header_->Align(list_->Rect(), ConfigHeaderModify | ConfigHeaderNew | ConfigHeaderDelete | ConfigHeaderUp | ConfigHeaderDown, tips);
        header_->SetOnButton([this](int button)
                             { ListCommand(button); });
        list_->SetEditableRows([this](int i)
                               { return Existing(i) ? draft_[i].ItemName : std::wstring(); },
                               [this](int i) -> const QtGdiText&
                               { return draft_[i].AutoLoad ? bold_ : Text(); });
        list_->SetSelChange([this](int)
                            { Preview(); });
        list_->SetDoubleClick([this]
                              { Edit({}); });
        list_->SetDragList([this](int row)
                           { dragFrom_ = row; return Existing(row); }, [](const QPoint&) {},
                           [this](const QPoint&)
                           {
                               const int to = list_->DropRow();
                               Move(dragFrom_, Existing(to) ? to : static_cast<int>(draft_.size()) - 1);
                           });
        list_->SetOnKey([this](int key, Qt::KeyboardModifiers mods, const std::wstring& typed)
                        {
            if (key == Qt::Key_F2 || key == Qt::Key_Insert || key == Qt::Key_Delete)
                ListCommand(key == Qt::Key_F2 ? 1 : key == Qt::Key_Insert ? 2 : 3);
            else if ((mods & Qt::AltModifier) && (key == Qt::Key_Up || key == Qt::Key_Down))
                ListCommand(key == Qt::Key_Up ? 5 : 6);
            else if (!typed.empty() && typed.front() > L' ' && !(mods & (Qt::ControlModifier | Qt::AltModifier)))
                Edit(typed);
            else
                return false;
            return true; });
        list_->SetOnEndEdit([this](int i, const std::wstring* value)
                            {
            if (value && i >= 0)
            {
                if (static_cast<size_t>(i) == draft_.size())
                    draft_.push_back(current_);
                draft_[i].ItemName = *value;
                Select(i);
            } });
        Select(0);
        SetFocusToId(IDC_FFS_NAMES);
        KeepOwnFocus();
    }

    QtFindSettingsDialog::~QtFindSettingsDialog()
    {
        kept_->managing = false;
    }

    std::wstring QtFindSettingsDialog::String(unsigned id) const
    {
        std::wstring text;
        catalog_.FindString(id, text);
        return text;
    }

    void QtFindSettingsDialog::Select(int row)
    {
        list_->ResetContent();
        for (size_t i = 0; i <= draft_.size(); ++i)
            list_->InsertRow(-1);
        list_->SetCurSel(row);
        Preview();
    }

    void QtFindSettingsDialog::Preview()
    {
        const int i = list_->Selected();
        const bool present = Existing(i);
        auto& item = present ? draft_[i] : current_;
        Control(IDC_FFS_NAMED)->SetText(item.NamedText);
        Control(IDC_FFS_LOOKIN)->SetText(item.LookInText);
        Control(IDC_FFS_SUBDIRS)->SetText(String(item.SubDirectories ? IDS_INFODLGYES : IDS_INFODLGNO));
        Control(IDC_FFS_CONTAINING)->SetText(item.GrepText);
        BOOL dirty = FALSE;
        Control(IDC_FFS_ADVANCED)->SetText(item.Criteria.Description({String(IDS_FFA_OPTIONS), String(IDS_FFA_ATTRIBUTES), String(IDS_FFA_SIZE), String(IDS_FFA_DATE), String(IDS_FFA_TIME), String(IDS_FFA_NONE)}, dirty));
        auto* check = static_cast<QtDialogCheck*>(Control(IDC_FFS_AUTOLOAD));
        check->SetEnabled(present);
        check->SetChecked(present && item.AutoLoad);
        unsigned mask = ConfigHeaderModify | ConfigHeaderNew;
        if (present)
            mask |= ConfigHeaderDelete | (i > 0 ? ConfigHeaderUp : 0) | (Existing(i + 1) ? ConfigHeaderDown : 0);
        header_->EnableButtons(mask);
        Repaint();
    }

    void QtFindSettingsDialog::Edit(const std::wstring& typed)
    {
        const int i = list_->Selected();
        const auto& text = typed.empty() && Existing(i) ? draft_[i].ItemName : typed;
        list_->EditRow(text, typed.empty() ? 0 : static_cast<int>(text.size()), -1);
    }

    void QtFindSettingsDialog::Move(int from, int to)
    {
        if (!Existing(from) || !Existing(to) || from == to)
            return;
        auto row = std::move(draft_[from]);
        draft_.erase(draft_.begin() + from);
        draft_.insert(draft_.begin() + to, std::move(row));
        Select(to);
    }

    void QtFindSettingsDialog::ListCommand(int button)
    {
        list_->EndEdit(button != 3);
        SetFocusToId(IDC_FFS_NAMES);
        const int i = list_->Selected();
        if (button == 1 || button == 2)
        {
            if (button == 2)
                Select(static_cast<int>(draft_.size()));
            Edit({});
        }
        else if (button == 3 && Existing(i))
        {
            draft_.erase(draft_.begin() + i);
            Select(i);
        }
        else if (button == 5 || button == 6)
            Move(i, button == 5 ? i - 1 : i + 1);
    }

    void QtFindSettingsDialog::Clicked(std::uint32_t id)
    {
        if (id != IDC_FFS_AUTOLOAD || !Existing(list_->Selected()))
            return;
        const bool checked = static_cast<QtDialogCheck*>(Control(id))->Checked();
        for (auto& p : draft_)
            p.AutoLoad = false;
        draft_[list_->Selected()].AutoLoad = checked;
        Repaint();
    }

    void QtFindSettingsDialog::Command(std::uint32_t id)
    {
        if (id == IDC_FFS_ADD)
        {
            list_->EndEdit(true);
            draft_.push_back(current_);
            Select(static_cast<int>(draft_.size()) - 1);
            SetFocusToId(IDC_FFS_NAMES);
            return;
        }
        if (id == 1)
        {
            list_->EndEdit(true);
            if (revision_ != kept_->revision)
            {
                QtMessageBox::Start(String(IDS_ERRORTITLE), String(IDS_FIND_PRESETS_CHANGED), QtSystemIcon::Exclamation, Painter(), this);
                return;
            }
            kept_->presets = std::move(draft_);
            ++kept_->revision;
        }
        QtDialogHost::Command(id);
    }
}
