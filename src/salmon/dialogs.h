// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include "common/diagnostics/DiagnosticReport.h"

enum CDialogTaskEnum
{
    dteCompress,
    dteMinidump,
    dteDialog
};

class CMainDialog : public CDialog
{
protected:
    HFONT HBoldFont;
    BOOL Compressing;
    BOOL MinidumpPending;
    CCompressParams CompressParams;
    CMinidumpParams MinidumpParams;
    std::wstring CurrentProgressText;
    BOOL MinidumpOnOpen;    // should minidump generation start after opening the window?
    std::wstring IssueAddress; // the new GitHub issue, filled in from the newest report
    sally::diagnostics::Report CurrentReport;
    sally::diagnostics::Context CurrentContext;
    std::filesystem::path ReportBase;
    int SelectedReport = 0;
    bool OpenBrowserAfterPacking = false;
    bool ReportReadable = false;
    void LoadSelectedReport();
    bool SaveReportContext(bool requireComplete);
    bool CopyCompleteReport();
    void RefreshReportSelection();

public:
    CMainDialog(HINSTANCE modul, int resID, BOOL minidumpOnOpen);
    ~CMainDialog();

    virtual void Transfer(CTransferInfo& ti);

protected:
    virtual INT_PTR DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam);

    virtual void ShowMinidumpProblem(const std::wstring& message);
    void ShowChilds(CDialogTaskEnum task, BOOL enable);
    void CenterControl(int resID);

    // Opens the prepared issue in the browser and closes the reporter; 'packed' tells whether
    // the report files were packed into archives, which are then all that is kept of them.
    void FinishReport(BOOL packed);
};
