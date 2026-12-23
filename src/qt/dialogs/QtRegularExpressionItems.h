// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// RegularExpressionItems (execute.cpp:799-831; inherited from Open Salamander's execute.cpp): the regular expression pieces the viewer's Find dialog and the Find
// window offer from the arrow beside their text (TrackExecuteMenu), one table for both
// (interfaces/ui/menus/regular-expression-items)

#include "lang/lang.rh"
#include "texts.rh2"

#include <cstdint>
#include <iterator>

namespace sally::qt
{
struct QtRegularExpressionItem
{
    const wchar_t* text; // the Keyword put in; nullptr: Help or a separator
    std::uint32_t name;  // the row's string; 0: a separator
    int back;            // EIF_CURSOR_1/2: the caret this many characters back after it
};

inline constexpr QtRegularExpressionItem RegularExpressionItems[] = {
    {L".", IDS_REGEXP_ANYCHAR, 0}, {L"[]", IDS_REGEXP_SETOFCHAR, 1}, {L"[^]", IDS_REGEXP_NOTSETOFCHAR, 1},
    {L"[-]", IDS_REGEXP_RANGEOFCHAR, 2}, {L"^", IDS_REGEXP_BEGINOFLINE, 0}, {L"$", IDS_REGEXP_ENDOFLINE, 0},
    {L"|", IDS_REGEXP_OR, 0}, {L"*", IDS_REGEXP_0ORMORE, 0}, {L"+", IDS_REGEXP_1ORMORE, 0},
    {L"?", IDS_REGEXP_0OR1, 0}, {nullptr, 0, 0}, {L"\\(", IDS_REGEXP_PARENTHESIS_L_CHAR, 0},
    {L"\\)", IDS_REGEXP_PARENTHESIS_R_CHAR, 0}, {L"\\.", IDS_REGEXP_DOT_CHAR, 0},
    {L"\\+", IDS_REGEXP_PLUS_CHAR, 0}, {L"\\*", IDS_REGEXP_ASTERISK_CHAR, 0}, {nullptr, 0, 0},
    {L"[a-zA-Z0-9]", IDS_REGEXP_ALPHANUMERIC_CHAR, 0}, {L"[a-zA-Z]", IDS_REGEXP_ALPHABETIC_CHAR, 0},
    {L"[0-9]", IDS_REGEXP_DECIMAL_DIGIT, 0}, {nullptr, 0, 0}, {L"([0-9]+)", IDS_REGEXP_DECIMAL_NUMBER, 0},
    {L"([0-9a-fA-F]+)", IDS_REGEXP_HEXADECIMAL_NUMBER, 0},
    {L"(([0-9]+\\.[0-9]*)|([0-9]*\\.[0-9]+)|([0-9]+))", IDS_REGEXP_REAL_NUMBER, 0}, {nullptr, 0, 0},
    {L"([a-zA-Z]+)", IDS_REGEXP_ALPHABETIC_STRING, 0}, {L"([a-zA-Z_$][a-zA-Z0-9_$]*)", IDS_REGEXP_IDENTIFIER, 0},
    {L"((\"[^\"]*\")|('[^']*'))", IDS_REGEXP_QUOTED_STRING, 0}, {nullptr, 0, 0},
    {nullptr, IDS_REGEXP_HELP, 0}};

// the row id of item i (separators 0); the item of a chosen row id, nullptr for none
constexpr unsigned RegularExpressionRowId(std::size_t i)
{
    return RegularExpressionItems[i].name == 0 ? 0u : static_cast<unsigned>(i + 1);
}
inline const QtRegularExpressionItem* RegularExpressionItemOf(unsigned rowId)
{
    return rowId == 0 || rowId > std::size(RegularExpressionItems) ? nullptr : &RegularExpressionItems[rowId - 1];
}
}
