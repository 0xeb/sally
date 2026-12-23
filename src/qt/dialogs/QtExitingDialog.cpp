// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtExitingDialog.h"

#include "lang/lang.rh"
#include "texts.rh2"

#include <string>

namespace sally::qt
{
const SalLangDialog* QtExitingDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_EXITINGOPENSAL);
}

QtExitingDialog::QtExitingDialog(const CLanguageCatalog& catalog, const QtControlPainter& painter, QWidget* owner, Callbacks callbacks)
    : QtDialogHost(*Template(catalog), painter, owner), callbacks_(std::move(callbacks))
{
    // WM_INITDIALOG: why Sally waits (IDS_EXITING_RUNNING_INFO); the count every 200 ms
    if (QtDialogControl* info = Control(1150)) // IDC_STATIC_1
    {
        const std::wstring* text = catalog.FindStringPointer(IDS_EXITING_RUNNING_INFO);
        info->SetText(text != nullptr ? *text : std::wstring());
    }
    timer_.setInterval(200);
    QObject::connect(&timer_, &QTimer::timeout, this, [this] { Tick(); });
}

void QtExitingDialog::Start()
{
    timer_.start();
    QTimer::singleShot(0, this, [this] { Tick(); }); // PostMessage(WM_TIMER)
}

void QtExitingDialog::Tick()
{
    const int running = callbacks_.running ? callbacks_.running() : 0;
    if (running == 0)
    {
        timer_.stop();
        End(1); // IDOK: Sally can end
        return;
    }
    QtDialogControl* count = Control(IDT_RUNNINGOPERS);
    const std::wstring number = std::to_wstring(running);
    if (count != nullptr && count->Text() != number)
        count->SetText(number);
}

void QtExitingDialog::Command(std::uint32_t id)
{
    if (id == IDB_CANCELALLOPERS)
    {
        if (callbacks_.cancelAll)
            callbacks_.cancelAll();
        return;
    }
    if (id == IDB_FOCUSNEXTOPER)
    {
        if (callbacks_.focusNext)
            callbacks_.focusNext();
        return;
    }
    if (id == 2)
        timer_.stop();
    QtDialogHost::Command(id);
}
}
