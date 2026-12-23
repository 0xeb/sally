// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

// The Options menu's configuration commands (CMainWindow::OnCommand: CM_SAVECONFIG, CM_EXPORTCONFIG,
// CM_IMPORTCONFIG, CM_SKILLLEVEL)

#include "QtMainFrame.h"

#include "QtMainClient.h"
#include "QtMenuBar.h"
#include "../controls/QtControlPainter.h"
#include "../dialogs/QtMessageBox.h"
#include "../dialogs/QtSallyMessageBox.h"
#include "../dialogs/QtSkillLevelDialog.h"
#include "../platform/QtPlatformServices.h"
#include "common/PaneDelete.h" // PaneFormatOne
#include "common/PathModel.h"
#include "common/lang/LanguageCatalog.h"
#include "common/ui/MainMenuTemplate.h"
#include "texts.rh2"

#include "../controls/QtFileDialogColumns.h"

#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QPointer>

namespace sally::qt
{
namespace
{
std::wstring Text(const CLanguageCatalog* catalog, std::uint32_t id)
{
    const std::wstring* s = catalog != nullptr ? catalog->FindStringPointer(id) : nullptr;
    return s != nullptr ? *s : std::wstring();
}

constexpr int IdOk = 1, IdCancel = 2, IdYes = 6;
} // namespace

bool QtMainFrame::SaveConfigurationOrReportError()
{
    const auto status = saveConfiguration_ ? saveConfiguration_() : RegistryResult::Error(ERROR_INVALID_HANDLE);
    if (status.success)
        return true;
    const auto* catalog = spec_.client.catalog;
    QtMessageBox::Start(Text(catalog, IDS_ERRORSAVECONFIG),
                        Text(catalog, IDS_CFG_SAVE_FAILED) + L"\n\n" + QtPlatformErrorText(status.errorCode),
                        QtSystemIcon::Exclamation, QtControls(), this);
    return false;
}

void QtMainFrame::SaveConfigurationCommand()
{
    // CM_SAVECONFIG: an exported configuration found (FileExistsW(ConfigurationNameW)) is loaded at every start, so
    // gPrompter->ConfirmError warns first (MessageBoxW, MB_OKCANCEL | MB_ICONEXCLAMATION); Cancel focuses that file in
    // the active panel and saves nothing
    const std::wstring file = spec_.configurationFile;
    if (file.empty() || !QFileInfo::exists(QString::fromStdWString(file)))
    {
        SaveConfigurationOrReportError();
        return;
    }
    const CLanguageCatalog* catalog = spec_.client.catalog;
    QPointer<QtMainFrame> self(this);
    QtMessageBox::Start(
        Text(catalog, IDS_INFOTITLE), PaneFormatOne(Text(catalog, IDS_SAVECFG_EXPFILEEXISTS), file), QtSystemIcon::Exclamation,
        QtControls(), this,
        [self, file](int result) {
            if (self == nullptr)
                return;
            if (result == IdCancel)
            {
                // the folder up to the last separator, the name after it (WM_USER_FOCUSFILEW)
                const wchar_t separator = NativePathFlavor() == PathFlavor::Windows ? L'\\' : L'/';
                const size_t s = file.find_last_of(separator);
                if (s != std::wstring::npos && self->mainClient_ != nullptr)
                    self->mainClient_->FocusFile(s == 0 ? file.substr(0, 1) : file.substr(0, s), file.substr(s + 1));
                return;
            }
            self->SaveConfigurationOrReportError();
        },
        QtMessageBoxButtons::OkCancel);
}

void QtMainFrame::ExportConfigurationCommand()
{
    // CM_EXPORTCONFIG: the file is made from the configuration as saved, so it asks first whether to save
    // (gPrompter->AskYesNoCancel: MessageBoxW, MB_YESNOCANCEL | MB_ICONQUESTION; Cancel stops)
    const CLanguageCatalog* catalog = spec_.client.catalog;
    if (catalog == nullptr)
        return;
    QPointer<QtMainFrame> self(this);
    QtMessageBox::Start(
        Text(catalog, IDS_QUESTION), Text(catalog, IDS_PREDCONFIGEXPORT), QtSystemIcon::Question, QtControls(), this,
        [self, catalog](int answer) {
            if (self == nullptr || (answer != IdYes && answer != 7 /* IDNO */))
                return;
            if (answer == IdYes && !self->SaveConfigurationOrReportError())
                return;
            // gPrompter->ShowInfoWithCheckbox (SalMessageBoxEx: MB_OK | MB_ICONINFORMATION | MSGBOXEX_HINT): config.reg
            // and -C explained, "Add clearing of registry key with configuration directly to exported file" on
            QtSallyMessageBoxSpec box;
            box.title = Text(catalog, IDS_INFOTITLE);
            box.text = Text(catalog, IDS_CONFIGEXPVISTA);
            box.type = SallyBoxOk;
            box.icon = QtSystemIcon::Asterisk;
            box.checkText = Text(catalog, IDS_CONFIGEXPCLEARKEY);
            box.hint = true;
            box.checked = true;
            QtSallyMessageBox::Start(*catalog, box, QtControls(), self, [self, catalog](int, bool clearKey) {
                if (self == nullptr)
                    return;
                // GetSaveFileName: "Registry file (*.reg)", in Sally's application data folder (made when missing),
                // config_.reg suggested, .reg added, an existing file asked about (OFN_OVERWRITEPROMPT)
                QDir().mkpath(QString::fromStdWString(self->spec_.exportFolder));
                const QStringList parts = QString::fromStdWString(Text(catalog, IDS_REGFILTER)).split(QLatin1Char('|'));
                QString filter = parts.value(0);
                if (!filter.contains(QLatin1Char('(')))
                    filter += QStringLiteral(" (") + parts.value(1) + QLatin1Char(')');
                auto* chooser = new QFileDialog(self, QString(), QString::fromStdWString(self->spec_.exportFolder));
                QtFitFileDialogColumns(chooser); // the Detail view's columns as wide as their values
                chooser->setObjectName(QStringLiteral("exportConfiguration"));
                chooser->setAttribute(Qt::WA_DeleteOnClose);
                chooser->setAcceptMode(QFileDialog::AcceptSave);
                chooser->setFileMode(QFileDialog::AnyFile);
                chooser->setNameFilter(filter);
                chooser->setDefaultSuffix(QStringLiteral("reg"));
                chooser->selectFile(QStringLiteral("config_.reg"));
                QObject::connect(chooser, &QFileDialog::finished, self, [self](int) {
                    if (self != nullptr)
                        self->activateWindow();
                });
                QObject::connect(chooser, &QFileDialog::fileSelected, self, [self, catalog, clearKey](const QString& chosen) {
                    if (self == nullptr)
                        return;
                    const std::wstring file = QDir::toNativeSeparators(QFileInfo(chosen).absoluteFilePath()).toStdWString();
                    bool readFailed = false;
                    if (self->exportConfiguration_ && self->exportConfiguration_(file, clearKey, readFailed))
                    {
                        QtMessageBox::Start(Text(catalog, IDS_INFOTITLE), Text(catalog, IDS_CONFIGEXPORTED),
                                            QtSystemIcon::Asterisk, QtControls(), self);
                        return;
                    }
                    // ShowFileErrorW (gPrompter->ShowError), then the file deleted
                    const std::wstring text = readFailed ? Text(catalog, IDS_EXPORTCFG_REGERR)
                                                         : PaneFormatOne(Text(catalog, IDS_EXPORTCFG_FILEERR), file);
                    QtMessageBox::Start(Text(catalog, IDS_ERRORTITLE), text, QtSystemIcon::Exclamation, QtControls(), self);
                    if (!readFailed)
                        QFile::remove(QString::fromStdWString(file));
                });
                chooser->open();
            });
        },
        QtMessageBoxButtons::YesNoCancel);
}

void QtMainFrame::ImportConfigurationCommand()
{
    // CM_IMPORTCONFIG: only how to import (gPrompter->ShowInfo: MessageBoxW, MB_OK | MB_ICONINFORMATION)
    const CLanguageCatalog* catalog = spec_.client.catalog;
    QtMessageBox::Start(Text(catalog, IDS_INFOTITLE), Text(catalog, IDS_CONFIGHOWTOIMPORT), QtSystemIcon::Asterisk,
                        QtControls(), this);
}

void QtMainFrame::SkillLevelCommand()
{
    // CM_SKILLLEVEL: CSkillLevelDialog over Configuration.SkillLevel; OK gives the menu the level at once
    // (MainMenu.SetSkillLevel(CfgSkillLevelToMenu(...))), saved with the rest of the configuration
    if (spec_.client.catalog == nullptr || QtSkillLevelDialog::Template(*spec_.client.catalog) == nullptr)
        return;
    auto* dialog = new QtSkillLevelDialog(*spec_.client.catalog, spec_.skillLevel, QtControls(), this);
    dialog->setObjectName(QStringLiteral("skillLevel"));
    QPointer<QtMainFrame> self(this);
    dialog->Open([self, dialog](int result) {
        dialog->deleteLater();
        if (self == nullptr || result != IdOk)
            return;
        self->spec_.skillLevel = dialog->Level();
        if (self->spec_.menuBar.popupsForSkill)
        {
            self->spec_.menuBar.popups = self->spec_.menuBar.popupsForSkill(MainMenuSkillFromConfig(self->spec_.skillLevel));
            self->ApplyMenuPopups();
        }
    });
}
}
