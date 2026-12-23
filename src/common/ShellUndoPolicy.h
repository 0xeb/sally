// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

namespace sally::undo
{
enum class Focus
{
    Other,
    Text,
    Panel
};
enum class Target
{
    None,
    Text,
    Shell
};

inline Target ChooseTarget(Focus focus, bool textCanUndo, bool shellAvailable, bool busy)
{
    if (focus == Focus::Text)
        return textCanUndo ? Target::Text : Target::None;
    if (focus == Focus::Panel && shellAvailable && !busy)
        return Target::Shell;
    return Target::None;
}

inline bool UndoItemEnabled(Focus focus, bool textCanUndo, bool busy)
{
    return ChooseTarget(focus, textCanUndo, true, busy) != Target::None;
}

inline std::wstring PlainMenuText(const std::wstring& caption)
{
    const size_t end = caption.find(L'\t');
    const size_t length = end == std::wstring::npos ? caption.size() : end;
    std::wstring text;
    for (size_t i = 0; i < length; ++i)
    {
        const wchar_t c = caption[i];
        if ((c == L'(' || c == L'\xFF08') && i + 3 < length && caption[i + 1] == L'&' &&
            caption[i + 2] != L'&' && (caption[i + 3] == L')' || caption[i + 3] == L'\xFF09'))
        {
            i += 3;
            continue;
        }
        if (c == L'&')
        {
            ++i;
            if (i < length)
                text.push_back(caption[i]);
            continue;
        }
        text.push_back(c);
    }
    while (!text.empty() && text.back() == L' ')
        text.pop_back();
    return text;
}

inline std::wstring UndoConfirmation(const std::wstring& pattern, const std::wstring& shellCaption,
                                     const std::wstring& fallback)
{
    std::wstring what = PlainMenuText(shellCaption);
    if (what.empty())
        what = PlainMenuText(fallback);
    std::wstring text = pattern;
    const size_t at = text.find(L"%s");
    if (at != std::wstring::npos)
        text.replace(at, 2, what);
    return text;
}

template <class Prompt, class StillIdle>
bool DecideFileUndo(bool available, const std::wstring& caption, const std::wstring& label,
                    const std::wstring& nothing, const std::wstring& pattern, Prompt prompt, StillIdle stillIdle)
{
    const auto title = PlainMenuText(label);
    const bool yes = prompt(available, title, available ? UndoConfirmation(pattern, caption, label) : nothing);
    return available && yes && stillIdle();
}
}
