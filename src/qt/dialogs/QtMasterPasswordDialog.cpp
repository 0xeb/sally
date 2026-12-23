// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtMasterPasswordDialog.h"
#include "QtDialogControls.h"
#include "QtMessageBox.h"
#include "../platform/QtPlatformServices.h"
#include "lang/lang.rh"
#include "texts.rh2"

#include <QPointer>
#include <QString>

#include <random>

namespace sally::qt
{
namespace
{
std::string Utf8(const std::wstring& text)
{
    return QString::fromStdWString(text).toUtf8().toStdString();
}

passwords::RandomByte SystemRandom()
{
    return [] {
        static std::random_device device;
        return static_cast<std::uint8_t>(device() & 0xFF);
    };
}

std::uint32_t PasswordEdit(QtMasterPasswordDialog::Kind kind)
{
    switch (kind)
    {
    case QtMasterPasswordDialog::Kind::Change: return IDC_CHMP_CURRENTPWD;
    case QtMasterPasswordDialog::Kind::Remove: return IDC_RMP_CURRENTPWD;
    case QtMasterPasswordDialog::Kind::Enter: return IDC_MPR_PASSWORD;
    }
    return 0;
}
}

const SalLangDialog* QtMasterPasswordDialog::Template(const CLanguageCatalog& catalog, Kind kind)
{
    switch (kind)
    {
    case Kind::Change: return catalog.FindDialog(IDD_CHANGE_MASTERPWD);
    case Kind::Remove: return catalog.FindDialog(IDD_REMOVE_MASTERPWD);
    case Kind::Enter: return catalog.FindDialog(IDD_ENTER_MASTERPWD);
    }
    return nullptr;
}

QtMasterPasswordDialog::QtMasterPasswordDialog(const CLanguageCatalog& catalog, Kind kind,
                                               passwords::PasswordManagerState& state, const QtControlPainter& painter,
                                               QWidget* owner)
    : QtDialogHost(*Template(catalog, kind), painter, owner), catalog_(catalog), kind_(kind), state_(state)
{
    setObjectName(kind == Kind::Change   ? "changeMasterPasswordDialog"
                  : kind == Kind::Remove ? "removeMasterPasswordDialog"
                                         : "enterMasterPasswordDialog");
    if (kind_ != Kind::Change)
        return;
    for (std::uint32_t id : {IDC_CHMP_CURRENTPWD, IDC_CHMP_NEWPWD, IDC_CHMP_RETYPEPWD})
        if (auto* box = dynamic_cast<QtDialogEdit*>(Control(id)))
            box->SetLimit(128);
    if (!state_.IsUsingMasterPassword())
        if (auto* current = dynamic_cast<QtDialogEdit*>(Control(IDC_CHMP_CURRENTPWD)))
        {
            current->SetPasswordMask(0);
            current->SetText(String(IDS_MASTERPASSWORD_NOTSET));
            current->SetEnabled(false);
        }
    EnableOk();
}

std::wstring QtMasterPasswordDialog::String(unsigned id) const
{
    const auto* text = catalog_.FindStringPointer(id);
    return text ? *text : std::wstring();
}

void QtMasterPasswordDialog::EnableOk()
{
    const QtDialogControl* typed = Control(IDC_CHMP_NEWPWD);
    const QtDialogControl* retyped = Control(IDC_CHMP_RETYPEPWD);
    if (QtDialogControl* ok = Control(DialogIdOk); ok && typed && retyped)
        ok->SetEnabled(passwords::ChangeOkEnabled(state_.IsUsingMasterPassword(), typed->Text(), retyped->Text()));
}

void QtMasterPasswordDialog::EditUpdated(std::uint32_t id)
{
    if (kind_ == Kind::Change && (id == IDC_CHMP_NEWPWD || id == IDC_CHMP_RETYPEPWD))
    {
        weakAccepted_ = false;
        EnableOk();
        Repaint();
    }
}

void QtMasterPasswordDialog::Error(unsigned text, std::uint32_t edit)
{
    QtMessageBox::Start(String(IDS_WARNINGTITLE), String(text), QtSystemIcon::Exclamation, Painter(), this);
    SetFocusToId(edit);
}

bool QtMasterPasswordDialog::Validate()
{
    const std::uint32_t passwordId = PasswordEdit(kind_);
    const QtDialogControl* password = Control(passwordId);
    const std::string current = password ? Utf8(password->Text()) : std::string();
    if (kind_ != Kind::Change)
    {
        if (state_.Verify(current))
            return true;
        if (auto* box = Control(passwordId))
            box->SetText(L"");
        Error(IDS_WRONG_MASTERPASSWORD, passwordId);
        return false;
    }
    const std::wstring typed = Control(IDC_CHMP_NEWPWD) ? Control(IDC_CHMP_NEWPWD)->Text() : std::wstring();
    switch (passwords::CheckChange(state_, current, typed, Utf8(typed), weakAccepted_))
    {
    case passwords::ChangeCheck::Ok:
    {
        if (state_.IsUsingMasterPassword())
            state_.Enter(current);
        const RegistryResult changed = change ? change(Utf8(typed))
                                       : state_.SetMaster(Utf8(typed), SystemRandom()) ? RegistryResult::Ok()
                                                                                       : RegistryResult::Error(ERROR_INVALID_DATA);
        if (changed.success)
            return true;
        QtMessageBox::Start(String(IDS_WARNINGTITLE), QtPlatformErrorText(changed.errorCode), QtSystemIcon::Exclamation, Painter(), this);
        SetFocusToId(IDC_CHMP_NEWPWD);
        return false;
    }
    case passwords::ChangeCheck::WrongCurrent:
        if (auto* box = Control(IDC_CHMP_CURRENTPWD))
            box->SetText(L"");
        Error(IDS_WRONG_MASTERPASSWORD, IDC_CHMP_CURRENTPWD);
        return false;
    case passwords::ChangeCheck::TooLong:
        Error(IDS_MASTERPASSWORD_TOO_LONG, IDC_CHMP_NEWPWD);
        return false;
    case passwords::ChangeCheck::AskWeak:
    {
        QPointer<QtMasterPasswordDialog> self(this);
        QtMessageBox::Start(String(IDS_WARNINGTITLE), String(IDS_INSECUREPASSWORD), QtSystemIcon::Question, Painter(),
                            this,
                            [self](int result) {
                                if (self == nullptr)
                                    return;
                                if (result == 6)
                                {
                                    self->weakAccepted_ = true;
                                    self->Command(DialogIdOk);
                                }
                                else
                                    self->SetFocusToId(IDC_CHMP_NEWPWD);
                            },
                            QtMessageBoxButtons::YesNo);
        return false;
    }
    }
    return false;
}

void QtMasterPasswordDialog::TransferFromControls()
{
    if (kind_ == Kind::Change)
        return;
    const QtDialogControl* password = Control(PasswordEdit(kind_));
    state_.Enter(password ? Utf8(password->Text()) : std::string());
}
}
