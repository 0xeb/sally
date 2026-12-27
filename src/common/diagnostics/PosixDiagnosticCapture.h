// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "DiagnosticReport.h"
namespace sally::diagnostics
{
std::filesystem::path PosixDiagnosticDirectory();
bool StartPosixDiagnostics(const char* executable);
void StopPosixDiagnostics();
void RefreshPosixDiagnosticModules();
Report CapturePosixManualReport(const std::string& version);
}
