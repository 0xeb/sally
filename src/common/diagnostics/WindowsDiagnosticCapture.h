// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "DiagnosticReport.h"
#include <windows.h>
namespace sally::diagnostics
{
void InitializeWindowsDiagnostics(bool qtFrontend);
std::string RealWindowsVersion();
Report CaptureWindowsReport(HANDLE process, DWORD processId, DWORD threadId,
                            const EXCEPTION_RECORD& exception, const CONTEXT& context);
Report CaptureWindowsManualReport();
}
