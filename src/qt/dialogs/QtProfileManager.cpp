// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtProfileManager.h"
#include "QtDialogControls.h"
#include "QtDialogListBox.h"
#include "QtMessageBox.h"
#include "../app/QtProfileCatalog.h"
#include "../platform/QtPlatformServices.h"
#include "lang/lang.rh"
#include "texts.rh2"
#include <QPointer>

namespace sally::qt
{
    namespace
    {
        class ProfileManager final : public QtDialogHost
        {
        public:
            ProfileManager(const SalLangDialog& resource, const CLanguageCatalog& language, QtProfileCatalog& catalog,
                           std::wstring draft, QtDialogHost& owner)
                : QtDialogHost(resource, owner.Painter(), &owner), language_(language), catalog_(catalog), draft_(std::move(draft))
            {
                setObjectName("profileManager");
                list_ = ReplaceControl<QtDialogListBox>(IDC_PROFILE_LIST);
                list_->SetTextRows([this](int i)
                                   { return names_.at(i); });
                list_->SetSelChange([this](int i)
                                    {
            bool enabled = false;
            if (i >= 0 && static_cast<size_t>(i) < names_.size())
            {
                const auto status = catalog_.CanRemove(names_[i], draft_, enabled);
                if (!status.success) Report(status);
            }
            Control(IDC_PROFILE_DELETE)->SetEnabled(enabled); });
                static_cast<QtDialogEdit*>(Control(IDC_PROFILE_NAME))->SetLimit(64);
            }

            void Refresh()
            {
                Control(IDC_PROFILE_DELETE)->SetEnabled(false);
                list_->ResetContent();
                std::wstring startup;
                const auto status = catalog_.List(names_, startup);
                if (!status.success)
                {
                    Report(status);
                    return;
                }
                int width = 0;
                for (const auto& name : names_)
                {
                    list_->InsertRow(-1);
                    width = std::max(width, Text().PlainWidth(name) + 8);
                }
                list_->SetHorizontalExtent(width);
            }

            void Command(std::uint32_t id) override
            {
                if (id == IDC_PROFILE_CREATE)
                {
                    const auto name = Control(IDC_PROFILE_NAME)->Text();
                    if (!profile::IsValidProfileName(name))
                    {
                        SetFocusToId(IDC_PROFILE_NAME);
                        QtMessageBox::Start(Label(IDS_ERRORTITLE), Label(IDS_PROFILE_NAME_RULE), QtSystemIcon::Exclamation, Painter(), this);
                        return;
                    }
                    const auto result = catalog_.Create(name);
                    if (!result.success)
                    {
                        Report(result);
                        return;
                    }
                    Control(IDC_PROFILE_NAME)->SetText({});
                    Refresh();
                    return;
                }
                if (id == IDC_PROFILE_DELETE)
                {
                    const int index = list_->Selected();
                    if (index < 0 || static_cast<size_t>(index) >= names_.size())
                        return;
                    const auto name = names_[index];
                    std::function<RegistryResult()> remove;
                    const auto checked = catalog_.ConfirmRemoval(name, draft_, remove);
                    if (!checked.success)
                    {
                        Refresh();
                        Report(checked);
                        return;
                    }
                    QPointer<ProfileManager> self(this);
                    QtMessageBox::Start(Label(IDS_PROFILE_MANAGER), Label(IDS_PROFILE_DELETE_CONFIRM) + L"\n\n" + name, QtSystemIcon::Question, Painter(), this, [self, remove = std::move(remove)](int answer)
                                        {
                                    if (!self || answer != 6) return;
                                    const auto result = remove();
                                    self->Refresh();
                                    if (!result.success) self->Report(result); }, QtMessageBoxButtons::YesNo);
                    return;
                }
                QtDialogHost::Command(id);
            }

        private:
            std::wstring Label(unsigned id) const
            {
                const auto* label = language_.FindStringPointer(id);
                return label ? *label : std::wstring();
            }
            void Report(RegistryResult status)
            {
                QtMessageBox::Start(Label(IDS_ERRORTITLE), QtPlatformErrorText(status.errorCode), QtSystemIcon::Exclamation, Painter(), this);
            }
            const CLanguageCatalog& language_;
            QtProfileCatalog& catalog_;
            std::wstring draft_;
            std::vector<std::wstring> names_;
            QtDialogListBox* list_;
        };
    }

    void OpenQtProfileManager(const CLanguageCatalog& language, QtProfileCatalog& catalog, std::wstring draft,
                              QtDialogHost& owner, std::function<void()> closed)
    {
        const auto* resource = language.FindDialog(IDD_PROFILE_MANAGER);
        if (!resource)
        {
            QtMessageBox::Start(owner.windowTitle().toStdWString(), QtPlatformErrorText(ERROR_FILE_NOT_FOUND),
                                QtSystemIcon::Exclamation, owner.Painter(), &owner);
            return;
        }
        auto* manager = new ProfileManager(*resource, language, catalog, std::move(draft), owner);
        manager->Open([manager, closed = std::move(closed)](int)
                      { manager->deleteLater(); closed(); });
        manager->Refresh();
    }
}
