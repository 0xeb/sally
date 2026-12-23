// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <wchar.h>

namespace sally::actions
{

inline bool EqualsIgnoringAsciiCase(const wchar_t* a, const wchar_t* b)
{
    for (;; ++a, ++b)
    {
        wchar_t x = *a, y = *b;
        if (x >= L'A' && x <= L'Z')
            x = wchar_t(x - L'A' + L'a');
        if (y >= L'A' && y <= L'Z')
            y = wchar_t(y - L'A' + L'a');
        if (x != y)
            return false;
        if (x == 0)
            return true;
    }
}

enum class StartupAction
{
    View,
    Edit,
};

struct StartupActionName
{
    const wchar_t* Name;
    StartupAction Action;
};

inline constexpr StartupActionName kStartupActions[] = {
    {L"view", StartupAction::View},
    {L"edit", StartupAction::Edit},
};

inline bool FindStartupAction(const std::wstring& name, StartupAction& action)
{
    for (const StartupActionName& entry : kStartupActions)
    {
        if (EqualsIgnoringAsciiCase(name.c_str(), entry.Name))
        {
            action = entry.Action;
            return true;
        }
    }
    return false;
}

}
