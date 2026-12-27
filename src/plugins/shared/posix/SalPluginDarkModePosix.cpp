// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SalWin32Posix.h"
#include "plugins/shared/plugindarkmode.h"

void PluginDarkMode_Initialize() {}
void PluginDarkMode_SetColorProvider(BOOL (*)()) {}
BOOL PluginDarkMode_ShouldUseDark() { return FALSE; }
BOOL PluginDarkMode_GetColors(PluginDarkModeColors* colors)
{
    if (colors == nullptr)
        return FALSE;
    colors->DialogBackground = GetSysColor(COLOR_BTNFACE);
    colors->DialogText = GetSysColor(COLOR_BTNTEXT);
    colors->InputBackground = GetSysColor(COLOR_WINDOW);
    colors->InputText = GetSysColor(COLOR_WINDOWTEXT);
    colors->DisabledText = GetSysColor(COLOR_GRAYTEXT);
    colors->Border = GetSysColor(COLOR_BTNSHADOW);
    colors->Highlight = GetSysColor(COLOR_HIGHLIGHT);
    colors->HighlightText = GetSysColor(COLOR_HIGHLIGHTTEXT);
    colors->InactiveSelection = GetSysColor(COLOR_3DFACE);
    colors->ToolTipBackground = GetSysColor(COLOR_INFOBK);
    colors->ToolTipText = GetSysColor(COLOR_INFOTEXT);
    colors->CaptionBackground = GetSysColor(COLOR_ACTIVECAPTION);
    colors->CaptionText = GetSysColor(COLOR_CAPTIONTEXT);
    colors->InactiveCaptionBackground = GetSysColor(COLOR_INACTIVECAPTION);
    colors->InactiveCaptionText = GetSysColor(COLOR_INACTIVECAPTIONTEXT);
    return FALSE;
}
BOOL PluginDarkMode_OnSettingChange(LPARAM) { return FALSE; }
void PluginDarkMode_ApplyTitleBar(HWND) {}
void PluginDarkMode_ApplyDialogTheme(HWND window)
{
    if (window)
        InvalidateRect(window, nullptr, TRUE);
}
void PluginDarkMode_ApplyListTreeThemeRecursive(HWND) {}
void PluginDarkMode_ApplyTooltipTheme(HWND) {}
HBRUSH PluginDarkMode_GetDialogCtlColorBrush(UINT, HDC, HWND) { return nullptr; }
BOOL PluginDarkMode_FillRect(HDC, const RECT*, COLORREF) { return FALSE; }
BOOL PluginDarkMode_FillDialogBackground(HDC, const RECT*) { return FALSE; }
void PluginDarkMode_FillOwnerDrawBackground(HDC, const RECT*, BOOL, BOOL) {}
COLORREF PluginDarkMode_GetOwnerDrawTextColor(BOOL, BOOL) { return 0; }
