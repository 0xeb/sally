// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>
#include <uxtheme.h>

namespace sally::qt
{
inline HTHEME OpenThemeDataAtDpi(LPCWSTR classes, UINT dpi)
{
    using ForDpi = HTHEME(WINAPI*)(HWND, LPCWSTR, UINT);
    static const auto forDpi = [] {
        HMODULE uxtheme = GetModuleHandleW(L"uxtheme.dll");
        if (uxtheme == nullptr)
            uxtheme = LoadLibraryW(L"uxtheme.dll");
        return uxtheme != nullptr ? reinterpret_cast<ForDpi>(GetProcAddress(uxtheme, "OpenThemeDataForDpi")) : nullptr;
    }();
    return forDpi != nullptr ? forDpi(nullptr, classes, dpi) : OpenThemeData(nullptr, classes);
}

inline HTHEME OpenThemeData96(LPCWSTR classes)
{
    return OpenThemeDataAtDpi(classes, 96);
}

inline BOOL AdjustWindowRectEx96(RECT* rect, DWORD style, BOOL menu, DWORD exStyle)
{
    using ForDpi = BOOL(WINAPI*)(LPRECT, DWORD, BOOL, DWORD, UINT);
    static const auto forDpi = reinterpret_cast<ForDpi>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "AdjustWindowRectExForDpi"));
    return forDpi != nullptr ? forDpi(rect, style, menu, exStyle, 96) : AdjustWindowRectEx(rect, style, menu, exStyle);
}
}
