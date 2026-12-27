// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <functional>
#include <string>

namespace winscp {
enum class CopyNameCase { NoChange, Upper, Lower, FirstUpper, LowerShort };
enum class InvalidNamePolicy { Tokens, Replace, Off };
struct CopyNameOptions {
    CopyNameCase nameCase = CopyNameCase::NoChange;
    InvalidNamePolicy invalid = InvalidNamePolicy::Tokens;
    bool windowsLocal = false;
    char replacement = '_';
    std::function<std::string(const std::string&, bool upper)> changeCase;
};
// The caller applies the first-level operation mask before this transformation.
// Each result is still one component; decoded separators/NUL/dot entries are refused.
std::string MapCopyName(std::string name, bool upload, const CopyNameOptions&);
}
