// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// CSalamanderGeneral::ValidateVarString and ExpandVarString: a text with "$(name)" variables of a plugin. The errors go to
// the caller, which shows them. Include it after the plugin SDK (spl_gen.h)

#include "PluginStringBuffer.h"
#include "unicode/WideTextRange.h"
#include "unicode/WideVariableExpansion.h"

#include <limits>
#include <new>
#include <stdexcept>
#include <string>
#include <vector>

namespace sally::plugin_variables
{
inline const CSalamanderVarStrEntry* FindVarEntryW(
    const CSalamanderVarStrEntry* variables, const wchar_t* name, int nameLength)
{
    if (variables == NULL)
        return NULL;
    for (const CSalamanderVarStrEntry* entry = variables;
         entry->Name != NULL; ++entry)
    {
        if (sally::unicode::SegmentEqualsNoCase(name, nameLength, entry->Name))
            return entry;
    }
    return NULL;
}

template <class Report>
BOOL Validate(const wchar_t* varText, int& errorPos1, int& errorPos2, const CSalamanderVarStrEntry* variables, Report&& report)
{
    if (varText == NULL || variables == NULL)
        return FALSE;

    const auto resolve = [&](const wchar_t* name, int nameLength, bool,
                             int, std::wstring&, int&) {
        return FindVarEntryW(variables, name, nameLength) != NULL
                   ? sally::unicode::WideVarResolveResult::Found
                   : sally::unicode::WideVarResolveResult::NotFound;
    };
    const auto ignoreEnvironmentError =
        [](const sally::unicode::WideVarError&) { return true; };

    sally::unicode::WideVarError error;
    if (sally::unicode::ExpandWideVarStringCore(
            varText, true, resolve, NULL, NULL, false, NULL, 0,
            (std::numeric_limits<std::size_t>::max)(), &error,
            ignoreEnvironmentError))
        return TRUE;

    report(error);
    errorPos1 = error.Position1;
    errorPos2 = error.Position2;
    return FALSE;
}

// 'environment': a variable of the environment that is missing or too long; true goes on without it
template <class Report, class Environment>
BOOL Expand(HWND msgParent, const wchar_t* varText, CSalamanderStringBuffer* buffer, const CSalamanderVarStrEntry* variables, void* param,
            CSalamanderTextRangeBuffer* varPlacements, BOOL detectMaxVarWidths, int* maxVarWidths, int maxVarWidthsCount,
            Report&& report, Environment&& environment)
{
    if (buffer == NULL ||
        !sally::plugin_abi::IsValidStringBuffer(*buffer) ||
        (varPlacements != NULL &&
         !sally::plugin_abi::IsValidTextRangeBuffer(*varPlacements)) ||
        varText == NULL || variables == NULL)
        return FALSE;

    const auto resolve = [&](const wchar_t* name, int nameLength, bool execute,
                             int requestedWidth, std::wstring& value,
                             int& measurementWidth) {
        const CSalamanderVarStrEntry* entry =
            FindVarEntryW(variables, name, nameLength);
        if (entry == NULL)
            return sally::unicode::WideVarResolveResult::NotFound;
        if (!execute)
            return sally::unicode::WideVarResolveResult::Found;
        if (entry->Execute == NULL)
            return sally::unicode::WideVarResolveResult::Failed;

        const wchar_t* rawValue = entry->Execute(msgParent, param);
        if (rawValue == NULL)
            return sally::unicode::WideVarResolveResult::Failed;

        value.assign(rawValue);
        if (value.size() >
            static_cast<std::size_t>((std::numeric_limits<int>::max)()))
            return sally::unicode::WideVarResolveResult::Failed;
        measurementWidth = static_cast<int>(value.size());

        if (requestedWidth < 0)
            return sally::unicode::WideVarResolveResult::Failed;
        if (requestedWidth > 0)
        {
            const std::size_t width = static_cast<std::size_t>(requestedWidth);
            if (value.size() > width)
                value.resize(width);
            else if (value.size() < width)
                value.append(width - value.size(), L' ');
        }
        return sally::unicode::WideVarResolveResult::Found;
    };

    std::wstring expanded;
    std::vector<sally::unicode::WideTextRange> expandedRanges;
    sally::unicode::WideVarError error;
    if (!sally::unicode::ExpandWideVarStringCore(
            varText, false, resolve, &expanded,
            varPlacements != NULL ? &expandedRanges : NULL,
            detectMaxVarWidths != FALSE, maxVarWidths,
            maxVarWidthsCount, (std::numeric_limits<std::size_t>::max)(), &error,
            environment))
    {
        if (error.Kind != sally::unicode::WideVarErrorKind::EnvironmentNotFound &&
            error.Kind != sally::unicode::WideVarErrorKind::EnvironmentTooLarge)
            report(error);
        return FALSE;
    }

    if (varPlacements == NULL)
        return sally::plugin_abi::WriteStringBuffer(*buffer, expanded) ? TRUE : FALSE;

    try
    {
        std::vector<CSalamanderTextRange> publishedRanges;
        publishedRanges.reserve(expandedRanges.size());
        for (const sally::unicode::WideTextRange& range : expandedRanges)
        {
            if (range.Offset > (std::numeric_limits<DWORD>::max)() ||
                range.Length > (std::numeric_limits<DWORD>::max)())
            {
                SetLastError(ERROR_FILENAME_EXCED_RANGE);
                return FALSE;
            }
            publishedRanges.push_back(
                {static_cast<DWORD>(range.Offset), static_cast<DWORD>(range.Length)});
        }
        return sally::plugin_abi::WriteTextAndRanges(
                   *buffer, *varPlacements, expanded, publishedRanges)
                   ? TRUE
                   : FALSE;
    }
    catch (const std::bad_alloc&)
    {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return FALSE;
    }
    catch (const std::length_error&)
    {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return FALSE;
    }
}
} // namespace sally::plugin_variables
