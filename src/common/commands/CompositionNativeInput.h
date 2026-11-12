// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <windows.h>
#include <cstdint>

namespace sally::commands
{
inline constexpr wchar_t CompositionActiveProperty[] = L"Sally.ContextActionCompositionV1";
inline constexpr wchar_t CompositionTerminatorProperty[] = L"Sally.ActionCompositionEndKeyV1";
inline bool CompositionTerminatorPending(HWND window)
{
    return GetPropW(window, CompositionTerminatorProperty) != nullptr;
}
inline bool IsCompositionTerminator(HWND window, WPARAM key)
{
    return key && reinterpret_cast<std::uintptr_t>(GetPropW(window, CompositionTerminatorProperty)) == key;
}
// TSF may finish before delivering Escape/Enter. The IME already handled that
// key; allowing a native combo to forward it can close or submit its dialog.
inline bool ObserveCompositionInput(HWND window, UINT message, WPARAM key)
{
    if (message == WM_IME_STARTCOMPOSITION) SetPropW(window, CompositionActiveProperty, reinterpret_cast<HANDLE>(1));
    if (message == WM_IME_ENDCOMPOSITION || message == WM_KILLFOCUS || message == WM_DESTROY || message == WM_NCDESTROY || message == WM_INPUTLANGCHANGE)
        RemovePropW(window, CompositionActiveProperty);
    if (message == WM_IME_ENDCOMPOSITION)
    {
        const unsigned endKey = GetKeyState(VK_ESCAPE) < 0 ? VK_ESCAPE : (GetKeyState(VK_RETURN) < 0 ? VK_RETURN : 0);
        if (endKey) SetPropW(window, CompositionTerminatorProperty, reinterpret_cast<HANDLE>(static_cast<std::uintptr_t>(endKey)));
    }
    if (message == WM_KILLFOCUS || message == WM_DESTROY || message == WM_NCDESTROY || message == WM_INPUTLANGCHANGE ||
        ((message == WM_KEYUP || message == WM_SYSKEYUP) &&
         reinterpret_cast<std::uintptr_t>(GetPropW(window, CompositionTerminatorProperty)) == key))
        RemovePropW(window, CompositionTerminatorProperty);
    return key && (message == WM_KEYDOWN || message == WM_SYSKEYDOWN) &&
        reinterpret_cast<std::uintptr_t>(GetPropW(window, CompositionTerminatorProperty)) == key;
}
}
