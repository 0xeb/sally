// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The command line's decisions, toolkit-neutral (native's CEditLine and CEditWindow, editwnd.cpp):
// - its history (Configuration.EditHistory: 30 lines, newest first, a line run again moved to the
//   top, compared with case: AddValueToWideHistory(..., TRUE));
// - walking the history with Ctrl+Up and Ctrl+Down while the list is closed (the combo's edit hands
//   the keys to its closed list, which moves its selection one row and puts that row in the edit);
// - a line that looks like an attempt to change the panel's folder ("cd ...": IsChangeDirAttempt);
// - whether the shell stays open after the line ("Close shell window after command execution" or
//   Alt held, not both);
// - how long a line may be: on Windows GetCmdLineLimit (the longest command cmd.exe takes less the
//   shell's quoted name and " /K " with the line's quotes), elsewhere the system's own limits for
//   what the line runs (the platform layer reads them and passes them in);
// - the words Ctrl+Left, Ctrl+Right and Ctrl+Backspace move over (EditWordBreakCoreW: space, '/',
//   '\', ';', ',' and '.' end a word; BSHandlerSubclassProc: Ctrl+Backspace deletes back to the
//   previous word's start, a selection first dropped to its end);
// - what Ctrl+Enter and Ctrl+[ / Ctrl+] / Ctrl+Space put into the line (a name and a space; a
//   panel's path ending in its separator).
// The Qt frontend's command line takes them from here.

#include "CommandLinePathText.h"
#include "HistoryList.h"
#include "PathModel.h"

#include <algorithm>
#include <climits>
#include <string>
#include <vector>

constexpr int CommandLineHistorySize = 30; // EDIT_HISTORY_SIZE (consts.h)

// The line run (and started) goes to the top of the history; the same line already there moves up
inline void CommandLineHistoryAdd(std::vector<std::wstring>& history, const std::wstring& line)
{
    HistoryAddToFront(history, CommandLineHistorySize, line,
                      [](const std::wstring& a, const std::wstring& b) { return a == b; });
}

// The history's list while it is closed (the combo's ComboLBox, which its edit hands Ctrl+Up and
// Ctrl+Down): its caret row, its selected row, and whether the edit's next change leaves it alone
// (a row put into the edit by the list sets the combo's CBF_NOLBSELECT; the user's next change clears
// it instead of searching the list)
struct CommandLineHistoryList
{
    int caret = 0;      // focus_item
    int selected = -1;  // selected_item
    bool skipNextEdit = false;
};

// FillHistory: the list filled again (CB_RESETCONTENT, CB_ADDSTRING): its caret on the first row,
// none selected
inline void CommandLineHistoryRefilled(CommandLineHistoryList& list)
{
    list.caret = 0;
    list.selected = -1;
}

// Ctrl+Up ('down' false) or Ctrl+Down with the list closed (LISTBOX_HandleKeyDown): a caret row not
// selected is selected first; otherwise one row up or down, at most to the last, none above the
// first. The row whose text goes into the edit (selected), or -1 when nothing happens.
inline int CommandLineHistoryKey(CommandLineHistoryList& list, int count, bool down)
{
    if (count <= 0)
        return -1;
    int row;
    if (list.selected != list.caret)
        row = list.caret;
    else if (down)
        row = (std::min)(list.caret + 1, count - 1);
    else
        row = list.caret > 0 ? list.caret - 1 : -1;
    if (row < 0 || row >= count)
        return -1;
    list.caret = list.selected = row;
    list.skipNextEdit = true;
    return row;
}

// The user changed the edit's text (EN_CHANGE, CBUpdateLBox with the list closed): unless the list
// just put its row there, nothing is selected and the caret goes to the first row the text begins
// (LB_FINDSTRING: a prefix, without case), else to the first row. 'fold' maps a character to its
// case-free form.
template <class Fold>
void CommandLineHistoryEdited(CommandLineHistoryList& list, const std::vector<std::wstring>& rows, const std::wstring& text,
                              Fold fold)
{
    if (list.skipNextEdit)
    {
        list.skipNextEdit = false;
        return;
    }
    int found = -1;
    if (!text.empty())
        for (size_t i = 0; i < rows.size() && found < 0; i++)
            if (rows[i].size() >= text.size() &&
                std::equal(text.begin(), text.end(), rows[i].begin(), [&](wchar_t a, wchar_t b) { return fold(a) == fold(b); }))
                found = static_cast<int>(i);
    list.selected = -1;
    list.caret = found < 0 ? 0 : found;
}

// IsChangeDirAttempt: "cd " after any spaces, in any case
inline bool CommandLineIsChangeDirAttempt(const std::wstring& line)
{
    size_t i = 0;
    while (i < line.size() && line[i] == L' ')
        i++;
    return line.size() - i >= 3 && (line[i] == L'c' || line[i] == L'C') && (line[i + 1] == L'd' || line[i + 1] == L'D') &&
           line[i + 2] == L' ';
}

// The shell's window stays open after the line: Configuration.CloseShell off, unless Alt was held
// (Alt+Enter runs the line with the opposite choice)
constexpr bool CommandLineKeepShellOpen(bool closeShell, bool alt)
{
    return !(closeShell != alt);
}

// The line's limit (CB_LIMITTEXT), decided here from the numbers the platform layer reads.
//
// Windows (GetCmdLineLimit): the command the console's shell gets, "<shell>" /K "<line>", fits the
// longest command cmd.exe takes. The system reports neither number.
constexpr int CommandLineWindowsCommandMax = 8191; // ;! TODO cmd.exe's longest command, hard-coded (documented, not reported by any API)
constexpr int CommandLineWindowsShellSyntax = 6;   // ;! TODO " /K " and the line's two quotes: cmd.exe's syntax, hard-coded
inline int CommandLineWindowsLimit(size_t quotedShellLength)
{
    return CommandLineWindowsCommandMax - static_cast<int>(quotedShellLength) - CommandLineWindowsShellSyntax;
}

// Linux and macOS: the line goes to /bin/sh in a script, so no command line of the system carries it;
// what it runs gets its words as one exec's arguments, and the system's limits for those are the
// line's: 'argMax' (sysconf(_SC_ARG_MAX), bytes) for the arguments and the environment together, less
// the environment the program inherits ('environmentBytes': its strings with their terminating zeros
// and their pointers), and 'argStringMax' (Linux's MAX_ARG_STRLEN, bytes with the terminating zero;
// 0 where the system has none, macOS) for any one argument - a quoted line can be one. The line's
// characters are counted against these bytes (each at least one).
inline int CommandLinePosixLimit(long long argMax, long long environmentBytes, long long argStringMax)
{
    long long limit = argMax - environmentBytes;
    if (argStringMax > 0)
        limit = (std::min)(limit, argStringMax - 1);
    return static_cast<int>((std::max)(0LL, (std::min)(limit, static_cast<long long>(INT_MAX))));
}

// IsCharacterDelimiterW
constexpr bool CommandLineWordDelimiter(wchar_t c)
{
    return c == L' ' || c == L'/' || c == L'\\' || c == L';' || c == L',' || c == L'.';
}

// EditWordBreakCoreW's WB_LEFT: from 'current', back over delimiters, then over the word, to the
// word's first character (0 at the text's start). 'rightBreak' is the procedure's own state (set by
// WB_ISDELIMITER, cleared by a word's character and WB_RIGHT): set, the walk stops at the first
// delimiter.
inline int CommandLineWordLeft(const std::wstring& text, int current, int textLength, bool& rightBreak)
{
    if (textLength == 0)
        return 0;
    // SalCharPrev: one UTF-16 unit back (a surrogate pair's low half counts as a character of
    // the word, as neither half is a delimiter)
    int at = current;
    bool sawWord = false;
    for (;;)
    {
        if (at > 0)
            at--;
        if (at == 0)
            break;
        if (!CommandLineWordDelimiter(text[static_cast<size_t>(at)]))
        {
            rightBreak = false;
            sawWord = true;
            continue;
        }
        if (rightBreak || sawWord)
            break;
    }
    if (at <= 0)
        return 0;
    if (at >= textLength)
        return at;
    return at + 1;
}

// EditWordBreakCoreW's WB_RIGHT: from 'current' to the next word's first character (or the end)
inline int CommandLineWordRight(const std::wstring& text, int current, int textLength, bool& rightBreak)
{
    if (textLength == 0)
        return 0;
    rightBreak = false;
    int at = current;
    if (at == textLength)
        return at;
    bool inWord = !CommandLineWordDelimiter(text[static_cast<size_t>(at)]);
    for (;;)
    {
        at++;
        if (at == textLength)
            return at;
        if (CommandLineWordDelimiter(text[static_cast<size_t>(at)]))
            inWord = false;
        else if (!inWord)
            return at;
    }
}

// The edit's Ctrl+Left and Ctrl+Right with the word-break procedure (EDIT_MoveWordBackward and
// EDIT_MoveWordForward of a single-line edit): the caret's new place
inline int CommandLineWordBackward(const std::wstring& text, int caret, bool& rightBreak)
{
    if (caret == 0)
        return 0;
    return CommandLineWordLeft(text, caret, static_cast<int>(text.size()), rightBreak);
}

inline int CommandLineWordForward(const std::wstring& text, int caret, bool& rightBreak)
{
    const int length = static_cast<int>(text.size());
    if (caret == length)
        return caret;
    return CommandLineWordRight(text, caret + 1, length, rightBreak); // the edit asks from the next character
}

// A double click's word (EDIT_WM_LButtonDblClk): from WB_LEFT to WB_RIGHT around the caret
inline void CommandLineWordAt(const std::wstring& text, int caret, int& start, int& end, bool& rightBreak)
{
    const int length = static_cast<int>(text.size());
    start = CommandLineWordLeft(text, caret, length, rightBreak);
    end = CommandLineWordRight(text, caret, length, rightBreak);
}

// BSHandlerSubclassProc's Ctrl+Backspace: the selection [start, end) first dropped to its end, then
// the text from the previous word's start to there deleted; the caret where the deletion began.
inline bool CommandLineDeleteWordBefore(std::wstring& text, int start, int end, int& caret, bool& rightBreak)
{
    if (start != end)
        start = end;
    const int from = CommandLineWordLeft(text, start, start + 1, rightBreak);
    text.erase(static_cast<size_t>(from), static_cast<size_t>(end - from));
    caret = from;
    return true;
}

// A file's name or path put on the command line: in quotes where the Windows shell would take it apart, as native's.
// Elsewhere as it is: a POSIX shell quotes by other rules
inline std::wstring CommandLineFileArgument(PathFlavor flavor, const std::wstring& name)
{
    return flavor == PathFlavor::Windows ? sally::input::QuoteCommandLinePath(name) : name;
}

// Ctrl+Enter (Ctrl+Shift+Enter: the short name, the long one where there is none): the name and a
// space, inserted at the caret
inline std::wstring CommandLineInsertedName(PathFlavor flavor, const std::wstring& name)
{
    return CommandLineFileArgument(flavor, name) + L' ';
}

// Ctrl+[ / Ctrl+] / Ctrl+Space: the panel's path ending in its separator (SalPathAddBackslashW)
inline std::wstring CommandLineInsertedPath(PathFlavor flavor, std::wstring path)
{
    if (path.empty() || path.back() != PathSeparator(flavor))
        path.push_back(PathSeparator(flavor));
    return path;
}
