// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "PathModel.h"
#include "SalTimeConvert.h"
#include <iomanip>
#include <sstream>

namespace sally::diagnostics
{
    inline std::wstring ManualReportPath(PathFlavor flavor, const std::wstring& localData)
    {
        SYSTEMTIME now{};
        SalGetLocalTime(&now);
        std::wostringstream name;
        name.imbue(std::locale::classic());
        name << L"Sally-report-" << std::setfill(L'0') << std::setw(4) << now.wYear << std::setw(2) << now.wMonth
             << std::setw(2) << now.wDay << L'-' << std::setw(2) << now.wHour << std::setw(2) << now.wMinute
             << std::setw(2) << now.wSecond << L".TXT";
        return PathJoin(flavor, PathJoin(flavor, localData, L"Open Salamander"), name.str());
    }
}
