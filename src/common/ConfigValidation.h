// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "ConfigGeneral.h"
#include "ConfigHotPaths.h"

#include <cstdint>
#include <string>

namespace sally::config
{

enum class ValidationIssue
{
    None,
    InvalidNumber,
    BadTimeResolution,
};

struct PageValidationResult
{
    ValidationIssue issue = ValidationIssue::None;
    int parsedNumber = 0;

    bool Ok() const { return issue == ValidationIssue::None; }
};

inline PageValidationResult ValidateGeneralTimeResolution(bool useTimeResolution, const std::wstring& rawText)
{
    PageValidationResult result;
    if (!ConfigEditLineNumber(rawText, result.parsedNumber))
    {
        result.issue = ValidationIssue::InvalidNumber;
        return result;
    }
    if (!ConfigGeneralTimeResolutionValid(useTimeResolution, result.parsedNumber))
    {
        result.issue = ValidationIssue::BadTimeResolution;
        return result;
    }
    return result;
}

inline bool ValidateGeneralTimeResolutionValue(bool useTimeResolution, int seconds)
{
    return ConfigGeneralTimeResolutionValid(useTimeResolution, seconds);
}

inline PageValidationResult ValidateDragDropMinTime(const std::wstring& rawText)
{
    PageValidationResult result;
    if (!ConfigEditLineNumber(rawText, result.parsedNumber) || result.parsedNumber < 0)
        result.issue = ValidationIssue::InvalidNumber;
    return result;
}

}
