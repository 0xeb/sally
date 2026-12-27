// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtChangeDirDialog.h"
#include "common/ConnectionPathPrivacy.h"

#include "QtDialogControls.h"
#include "common/ChangeDirectoryPath.h"
#include "common/ui/IconPixels.h"
#include "lang/lang.rh"
#include "texts.rh2"

#include <QFile>
#include <QPointer>

namespace sally::qt
{
namespace
{
std::wstring String(const CLanguageCatalog& catalog, std::uint32_t id)
{
    const std::wstring* text = catalog.FindStringPointer(id);
    return text != nullptr ? *text : std::wstring();
}

DialogControlLayout* Item(DialogLayout& layout, std::uint32_t id)
{
    for (DialogControlLayout& item : layout.controls)
        if (item.control != nullptr && item.control->Id == id)
            return &item;
    return nullptr;
}

// IDI_DIRECTORY: the 32 x 32 frame LoadIcon gives the button
const SalIconPixels& DirectoryIcon()
{
    static SalIconPixels icon;
    if (!icon.IsValid())
    {
        QFile file(":/sally/directory");
        if (file.open(QIODevice::ReadOnly))
        {
            const QByteArray data = file.readAll();
            ReadIcoFrame(reinterpret_cast<const unsigned char*>(data.constData()), static_cast<size_t>(data.size()), 32, icon);
        }
    }
    return icon;
}
}

const SalLangDialog* QtChangeDirDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_CHANGEDIR);
}

QtChangeDirDialog::QtChangeDirDialog(const CLanguageCatalog& catalog, const std::wstring& path, QtChangeDirDialogContext context,
                                     const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner,
                   [](DialogLayout& layout, const QtGdiText&, const DialogBaseUnits&) {
                       // ChangeToIconButton: the browse button as high as the combo before it, at its top
                       const DialogControlLayout* combo = Item(layout, IDE_PATH);
                       if (DialogControlLayout* browse = Item(layout, IDB_BROWSE); browse != nullptr && combo != nullptr)
                       {
                           browse->rect.y = combo->rect.y;
                           browse->rect.cy = combo->rect.cy;
                       }
                   }),
      catalog_(catalog),
      context_(std::move(context)),
      path_(path)
{
    // Transfer, ttDataToWindow: the history into the list (LoadComboFromStdHistoryValues), the path
    // into the box; WM_INITDIALOG: all of it selected (CB_SETEDITSEL 0, -1)
    if (auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDE_PATH)))
    {
        combo->SetPathOrder(true);
        std::vector<std::wstring> rows;
        if (context_.history != nullptr)
            for (const std::wstring& entry : *context_.history)
                if (!entry.empty())
                    rows.push_back(entry);
        combo->SetItems(std::move(rows));
        combo->SetText(path_);
        combo->SetEditSelection(0, -1);
    }
    // ChangeToIconButton(IDB_BROWSE, IDI_DIRECTORY): the folder icon and an arrow at its right
    if (auto* browse = dynamic_cast<QtDialogPushButton*>(Control(IDB_BROWSE)))
        browse->SetSallyButton(QtDialogPushButton::SallyRightArrow, &DirectoryIcon());
    // "Send path directly to plugin": only for a plugin file system's panel, unchecked every time
    if (QtDialogControl* send = Control(IDC_SENDDIRECTTOPLG))
        send->SetEnabled(context_.pluginPanel);
    // the path hints link (CHyperLink, SetActionShowHint(IDS_CHANGEDIR_HINT))
    if (auto* link = dynamic_cast<QtDialogLink*>(Control(IDC_CHANGEDIR_HINT)))
    {
        const std::wstring hint = String(catalog_, IDS_CHANGEDIR_HINT);
        auto show = context_.showHint;
        link->SetHint([show, hint](const QPoint& at) {
            if (show)
                show(at, hint);
        }, hint);
    }
}

void QtChangeDirDialog::Command(std::uint32_t id)
{
    if (id == IDB_BROWSE) // WM_USER_BUTTON: the folder button's menu
    {
        DirectoryMenu(false);
        return;
    }
    QtDialogHost::Command(id);
}

bool QtChangeDirDialog::ForwardedKey(std::uint32_t id, int key, Qt::KeyboardModifiers modifiers)
{
    // OnDirectoryKeyDownW in the box: Alt+Right the folder button's menu (its first row selected),
    // Ctrl+B Browse..., Ctrl+[ and Ctrl+] the panels' paths, Ctrl+1..Ctrl+0 the hot paths
    if (id != IDE_PATH)
        return false;
    const Qt::KeyboardModifiers held = modifiers & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier);
    if (held == Qt::AltModifier && key == Qt::Key_Right)
    {
        DirectoryMenu(true);
        return true;
    }
    if (held != Qt::ControlModifier)
        return false;
    if (key == Qt::Key_B)
        DirectoryCommand(ChangeDirMenuBrowse);
    else if (key == Qt::Key_BracketLeft || key == Qt::Key_BracketRight)
        DirectoryCommand(key == Qt::Key_BracketLeft ? ChangeDirMenuLeft : ChangeDirMenuRight);
    else if (key >= Qt::Key_0 && key <= Qt::Key_9)
        DirectoryCommand(ChangeDirMenuHotPath + static_cast<unsigned>(key == Qt::Key_0 ? 9 : key - Qt::Key_1));
    else
        return false;
    return true;
}

void QtChangeDirDialog::DirectoryMenu(bool keyboard)
{
    // TrackDirectoryMenu at the button's right top, the button excluded; the command then carried out
    if (!context_.openDirectoryMenu)
        return;
    const QtDialogControl* button = Control(IDB_BROWSE);
    if (button == nullptr)
        return;
    const QRect global(mapToGlobal(button->Rect().topLeft()), button->Rect().size());
    QPointer<QtChangeDirDialog> self(this);
    context_.openDirectoryMenu(global, keyboard, [self](unsigned command) {
        if (self != nullptr && command != 0)
            self->DirectoryCommand(command);
    });
}

void QtChangeDirDialog::DirectoryCommand(unsigned command)
{
    auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDE_PATH));
    if (combo != nullptr && command == ChangeDirMenuBrowse && context_.browse)
    {
        QPointer<QtChangeDirDialog> self(this);
        context_.browse(combo->Text(), [self](const std::wstring& path) {
            auto* box = self != nullptr ? dynamic_cast<QtDialogCombo*>(self->Control(IDE_PATH)) : nullptr;
            if (box == nullptr || path.empty())
                return;
            box->SetText(path); // SetWindowTextW
            self->Repaint();
        });
        return;
    }
    std::wstring path;
    if (combo == nullptr || !context_.directoryCommand || !context_.directoryCommand(command, combo->Text(), path))
        return;
    combo->SetText(path); // SetWindowTextW
    Repaint();
}

void QtChangeDirDialog::TransferFromControls()
{
    // Transfer, ttDataFromWindow: the text, to the front of the history (AddValueToStdHistoryValues,
    // no case), whatever it is; the check box
    if (const auto* combo = dynamic_cast<const QtDialogCombo*>(Control(IDE_PATH)))
        path_ = combo->Text();
    if (context_.history != nullptr && context_.equalNoCase)
        ChangeDirRemember(*context_.history, ConnectionPathWithoutPassword(path_), context_.equalNoCase);
    if (const auto* send = dynamic_cast<const QtDialogCheck*>(Control(IDC_SENDDIRECTTOPLG)))
        sendToPlugin_ = context_.pluginPanel && send->Checked();
}
}
