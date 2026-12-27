// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <vector>

namespace sally::qt
{
bool QtIsUpdateApply(const std::vector<std::string>& utf8Arguments);
int QtRunUpdateApply(int argc, char* argv[], const std::vector<std::string>& utf8Arguments);

struct QtUpdateReport
{
    std::wstring Title;
    std::wstring Text;
    bool Updated = false;
};
QtUpdateReport QtTakeUpdateReport();
}
