// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtDialogControls.h"
#include "QtDialogListBox.h"
#include "QtActionKeys.h"
#include "find/QtFindWindow.h"
#include "find/QtFindLogDialog.h"
#include "mainwindow/QtMainFrame.h"
#include "mainwindow/QtMenuBar.h"
#include "platform/QtPlatformServices.h"
#include "common/commands/CoreFindCatalog.h"
#include "common/lang/LanguageCatalog.h"
#include "plugins/shared/actions/DialogKeyPolicy.h"
#include "lang/lang.rh"
#include "resource.rh2"
#include "texts.rh2"
#include <QApplication>
#include <QPointer>
#include <tuple>

namespace sally::qt
{
    namespace
    {
        int ListButton(unsigned command)
        {
            using namespace commands;
            switch (command)
            {
            case FindListNew:
                return 2;
            case FindListRename:
                return 1;
            case FindListDelete:
                return 3;
            case FindListUp:
                return 5;
            case FindListDown:
                return 6;
            default:
                return 0;
            }
        }

        class DialogActions final : public QObject
        {
        public:
            DialogActions(QtMainFrame& frame, QtDialogHost& dialog, QtMenuBar* menu, const std::wstring& context,
                          std::wstring label, std::function<bool()> current)
                : QObject(&dialog), frame_(&frame), dialog_(dialog), menu_(menu), context_(context),
                  label_(std::move(label)), current_(std::move(current))
            {
                if (context == L"core.find.settings" || context == L"core.find.ignore-list")
                {
                    const bool manager = context == L"core.find.settings";
                    list_ = dynamic_cast<QtDialogListBox*>(dialog.Control(manager ? IDC_FFS_NAMES : IDC_FFI_NAMES));
                    header_ = dynamic_cast<QtDialogToolbarHeader*>(dialog.Control(manager ? IDC_FFS_NAMESLABEL : IDC_FFI_NAMESLABEL));
                }
                dialog.installEventFilter(this);
            }

        private:
            std::wstring Context() const
            {
                return list_ && !list_->Editing() && dialog_.FocusedId() == list_->Id() ? context_ + L".list" : context_;
            }

            bool Enabled(unsigned command) const
            {
                if (command == IDC_FINDLOG_FOCUS)
                    if (auto* log = dynamic_cast<QtFindLogDialog*>(&dialog_); log && !log->FocusCurrent())
                        return false;
                if (const int button = ListButton(command))
                    return header_ && list_ && !list_->Editing() && (header_->Enabled() & (1u << (button - 1)));
                const auto* control = dialog_.Control(command);
                return control && control->Visible() && control->Enabled();
            }

            void Execute(unsigned command)
            {
                if (!Enabled(command))
                    return;
                if (const int button = ListButton(command))
                    header_->InvokeButton(button);
                else
                    dialog_.Control(command)->Click();
            }

            auto Snapshot() const
            {
                std::vector<std::tuple<unsigned, int, int, std::wstring>> result;
                for (size_t i = 0; i < dialog_.ControlCount(); ++i)
                {
                    const auto* control = dialog_.ControlAtIndex(i);
                    int value = -1, end = -1;
                    if (const auto* box = dynamic_cast<const QtDialogCheck*>(control))
                        value = box->CheckState();
                    else if (const auto* list = dynamic_cast<const QtDialogListBox*>(control))
                        value = list->Selected();
                    else if (const auto* view = dynamic_cast<const QtDialogListView*>(control))
                        value = view->FocusedItem();
                    else if (const auto* combo = dynamic_cast<const QtDialogListCombo*>(control))
                        value = combo->Selected();
                    else if (const auto* edit = dynamic_cast<const QtDialogEdit*>(control))
                    {
                        value = edit->SelectionStart();
                        end = edit->SelectionEnd();
                    }
                    else if (const auto* field = dynamic_cast<const QtDialogCombo*>(control))
                    {
                        value = field->SelectionStart();
                        end = field->SelectionEnd();
                    }
                    result.emplace_back(control->Style(), value, end, control->Text());
                }
                const auto* find = dynamic_cast<const QtFindWindow*>(dialog_.parentWidget());
                return std::make_tuple(dialog_.FocusedId(), Context(), std::move(result),
                                       find ? find->DialogRevisions() : std::pair<std::uint64_t, std::uint64_t>{});
            }

            bool Capturing() const
            {
                return (list_ && list_->Dragging()) || QWidget::mouseGrabber() || QApplication::mouseButtons() != Qt::NoButton;
            }

            std::function<void()> Prepare(std::wstring& label)
            {
                std::vector<QtMenuPopupRow> rows(1);
                rows[0].text = label_;
                rows[0].id = CM_COMMAND_PALETTE;
                if (frame_)
                    frame_->WindowShortcutHints(Context(), rows);
                label = std::move(rows[0].text);
                if (!frame_ || !dialog_.isVisible() || (list_ && list_->Dragging()) || !current_())
                    return {};
                return [self = QPointer<DialogActions>(this), captured = Snapshot()]
                {
                    if (self && self->Snapshot() == captured)
                        self->Palette();
                };
            }

            void Palette()
            {
                if (!frame_ || !dialog_.isVisible() || Capturing() || !current_())
                    return;
                const auto captured = Snapshot();
                frame_->OpenWindowPalette(&dialog_, Context(), [this, captured]
                                          { return frame_ && current_() && Snapshot() == captured; }, [this](unsigned command)
                                          { return Enabled(command); }, [this](unsigned command)
                                          { Execute(command); });
            }

            bool eventFilter(QObject*, QEvent* event) override
            {
                if (!frame_)
                    return false;
                if (event->type() == QEvent::Show && !installed_)
                {
                    installed_ = QtPlatformDialogPalette(dialog_, label_, [self = QPointer<DialogActions>(this)](std::wstring& label)
                                                         { return self ? self->Prepare(label) : std::function<void()>{}; });
                }
                if (event->type() != QEvent::KeyPress || QApplication::activeModalWidget() != &dialog_ ||
                    QApplication::activePopupWidget() || Capturing())
                    return false;
                const auto& key = *static_cast<QKeyEvent*>(event);
                if (menu_ && key.key() == Qt::Key_Space && key.modifiers() == Qt::AltModifier)
                {
                    if (installed_ && key.nativeVirtualKey())
                        return false;
                    std::vector<QtMenuPopupRow> rows(1);
                    rows[0].id = CM_COMMAND_PALETTE;
                    auto invoke = Prepare(rows[0].text);
                    rows[0].unavailable = !invoke;
                    menu_->OpenDropDown(rows, QRect(dialog_.mapToGlobal(QPoint()), QSize()), label_, {}, false, 0,
                                        [invoke = std::move(invoke)](unsigned command)
                                        {
                                            if (invoke && command == CM_COMMAND_PALETTE)
                                                invoke();
                                        });
                    return true;
                }
                const auto chord = QtActionChord(key);
                if (!chord.Valid())
                    return false;
                const auto context = Context();
                const bool listFocus = context != context_;
                const auto* focus = dialog_.Control(dialog_.FocusedId());
                const bool editing = (list_ && list_->Editing()) || dynamic_cast<const QtDialogEdit*>(focus) ||
                                     dynamic_cast<const QtDialogCombo*>(focus) || dynamic_cast<const QtDialogMultiEdit*>(focus);
                const bool help = context_.rfind(L"core.find.", 0) == 0 && key.key() == Qt::Key_F1 && !key.modifiers();
                const bool listCommand = listFocus && (key.key() == Qt::Key_F2 || key.key() == Qt::Key_Insert ||
                                                       key.key() == Qt::Key_Delete || ((key.modifiers() & Qt::AltModifier) && (key.key() == Qt::Key_Up || key.key() == Qt::Key_Down)));
                if (list_ && list_->Editing() && (key.key() == Qt::Key_F2 || key.key() == Qt::Key_F4))
                    return false;
                if (!help && !listCommand && plugin_actions::ProtectedDialogKey(chord.Key, chord.Modifiers & commands::Control, chord.Modifiers & commands::Shift, chord.Modifiers & commands::Alt, editing, false, false))
                    return false;
                const auto mapped = frame_->WindowShortcut(context, key, editing);
                if (!mapped)
                    return false;
                if (*mapped == CM_COMMAND_PALETTE)
                    Palette();
                else if (*mapped && current_())
                    Execute(*mapped);
                return true;
            }

            QPointer<QtMainFrame> frame_;
            QtDialogHost& dialog_;
            QPointer<QtMenuBar> menu_;
            std::wstring context_, label_;
            std::function<bool()> current_;
            QtDialogListBox* list_ = nullptr;
            QtDialogToolbarHeader* header_ = nullptr;
            bool installed_ = false;
        };
    }

    void QtMainFrame::AttachDialogActions(QtDialogHost& dialog, QtMenuBar* menu, const std::wstring& context,
                                          std::function<bool()> current)
    {
        if (spec_.client.catalog)
            if (const auto* label = spec_.client.catalog->FindStringPointer(IDS_ACTION_PALETTE))
                new DialogActions(*this, dialog, menu, context, *label, std::move(current));
    }
}
