// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"

#include <QTimer>

#include <functional>

namespace sally::qt
{
// CExitingOpenSal (IDD_EXITINGOPENSAL, "Exiting Sally"): Sally closed while disk operations run - why
// it cannot end yet, the number of operations still running (every 200 ms); it ends by itself (IDOK)
// once none runs. Cancel All Operations cancels each of them without asking, Focus Next Operation
// brings the next one's window up, Cancel keeps Sally open.
class QtExitingDialog final : public QtDialogHost
{
public:
    struct Callbacks
    {
        std::function<int()> running;     // ProgressDlgArray.RemoveFinishedDlgs: the operations still running
        std::function<void()> cancelAll;  // PostCancelToAllDlgs
        std::function<void()> focusNext;  // GetNextOpenedDlg, WM_USER_FOCUSPROGRDLG
    };

    QtExitingDialog(const CLanguageCatalog& catalog, const QtControlPainter& painter, QWidget* owner, Callbacks callbacks);

    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    void Start(); // WM_INITDIALOG's timer and its first tick (posted)

protected:
    void Command(std::uint32_t id) override;

private:
    void Tick();

    Callbacks callbacks_;
    QTimer timer_;
};
}
