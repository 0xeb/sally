// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

// Also compiled into standalone support/update windows; keep this Win32 adapter
// independent of either the core or a plugin precompiled header.
#include <windows.h>
#include <algorithm>
#include <mutex>
#include "plugindarkmode.h"
#include "combo_dark_paint.h"
#include "button_dark_paint.h"
#include "plugin_window_text.h"

#include <climits>
#include <new>
#include <string>
#include <vector>

#include <commctrl.h>

#include "registry_names.h"

// Imported, not looked up at run time: a pointer taken from a dwmapi.dll the plugin did not
// load itself dangles once another module unloads it. See the same note in Sally's darkmode.cpp.
#pragma comment(lib, "dwmapi.lib")
extern "C" __declspec(dllimport) HRESULT WINAPI DwmSetWindowAttribute(HWND hwnd, DWORD dwAttribute,
                                                                      LPCVOID pvAttribute, DWORD cbAttribute);

namespace
{
std::wstring ProfileRootOverride;
std::mutex ProfileRootMutex;
typedef HRESULT(WINAPI* PFNSETWINDOWTHEME)(HWND hwnd, LPCWSTR pszSubAppName, LPCWSTR pszSubIdList);

const int PLUGIN_THEME_MODE_LIGHT = 0;
const int PLUGIN_THEME_MODE_DARK = 1;
const int PLUGIN_THEME_MODE_SYSTEM = 2;

const DWORD DWMWA_USE_IMMERSIVE_DARK_MODE_NEW = 20;
const DWORD DWMWA_USE_IMMERSIVE_DARK_MODE_OLD = 19;
const DWORD DWMWA_CAPTION_COLOR = 35;
const DWORD DWMWA_TEXT_COLOR = 36;
const COLORREF DWMWA_COLOR_DEFAULT = 0xFFFFFFFF;

const COLORREF DARK_DIALOG_BG = RGB(45, 45, 48);
const COLORREF DARK_DIALOG_TEXT = RGB(232, 232, 232);
const COLORREF DARK_INPUT_BG = RGB(30, 30, 30);
const COLORREF DARK_INPUT_TEXT = RGB(245, 245, 245);
const COLORREF DARK_DISABLED_TEXT = RGB(160, 160, 160);
const COLORREF DARK_BORDER = RGB(70, 70, 70);
const COLORREF DARK_HIGHLIGHT = RGB(0, 120, 215);
const COLORREF DARK_INACTIVE_SELECTION = RGB(75, 75, 78);
const COLORREF DARK_TOOLTIP_BG = RGB(43, 43, 43);
const COLORREF DARK_CAPTION_BG = RGB(32, 32, 32);
const COLORREF DARK_INACTIVE_CAPTION_BG = RGB(48, 48, 48);

const wchar_t* IMMERSIVE_COLOR_SET_PARAM = L"ImmersiveColorSet";
const wchar_t* WINDOWS_THEME_ELEMENT_PARAM = L"WindowsThemeElement";
const wchar_t* SCROLLBAR_CLASS_NAME = L"ScrollBar";
const wchar_t* BUTTON_CLASS_NAME = L"Button";
const wchar_t* EDIT_CLASS_NAME = L"Edit";
const wchar_t* COMBOBOX_CLASS_NAME = L"ComboBox";
const WCHAR* UXTHEME_DARKMODE_EXPLORER = L"DarkMode_Explorer";
const UINT_PTR PLUGIN_EDIT_FRAME_SUBCLASS_ID = 16;
const UINT_PTR PLUGIN_HEADER_SUBCLASS_ID = 17;

BOOL Initialized = FALSE;
PFNSETWINDOWTHEME SetWindowThemePtr = NULL;
BOOL CaptionColorAttrSupported = TRUE;
BOOL TextColorAttrSupported = TRUE;
HBRUSH DialogDarkBrush = NULL;
HBRUSH InputDarkBrush = NULL;
thread_local int ListTreeThemeApplyDepth = 0;

BOOL ReadEnvironmentVariableOwned(const wchar_t* name, std::wstring& output)
{
    try
    {
        DWORD capacity = GetEnvironmentVariableW(name, NULL, 0);
        while (capacity > 0)
        {
            std::wstring staged(static_cast<size_t>(capacity), L'\0');
            const DWORD written = GetEnvironmentVariableW(name, staged.data(), capacity);
            if (written == 0)
                return FALSE;
            if (written < capacity)
            {
                staged.resize(written);
                output.swap(staged);
                return TRUE;
            }
            capacity = written + 1;
        }
    }
    catch (const std::bad_alloc&)
    {
    }
    return FALSE;
}

int NormalizeThemeMode(int mode)
{
    if (mode == PLUGIN_THEME_MODE_DARK || mode == PLUGIN_THEME_MODE_SYSTEM)
        return mode;
    return PLUGIN_THEME_MODE_LIGHT;
}

BOOL IsTopLevelWindow(HWND hwnd)
{
    if (hwnd == NULL || !IsWindow(hwnd))
        return FALSE;

    LONG_PTR style = GetWindowLongPtr(hwnd, GWL_STYLE);
    return (style & WS_CHILD) == 0;
}

BOOL IsHighContrastEnabled()
{
    HIGHCONTRAST highContrast = {0};
    highContrast.cbSize = sizeof(highContrast);
    if (!SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(highContrast), &highContrast, 0))
        return FALSE;
    return (highContrast.dwFlags & HCF_HIGHCONTRASTON) != 0;
}

BOOL ReadRegistryDword(HKEY rootKey, const wchar_t* subKey, const wchar_t* valueName, DWORD* value)
{
    HKEY hKey = NULL;
    if (RegOpenKeyExW(rootKey, subKey, 0, KEY_READ, &hKey) != ERROR_SUCCESS)
        return FALSE;

    DWORD type = 0;
    DWORD size = sizeof(*value);
    LONG result = RegQueryValueExW(hKey, valueName, NULL, &type, (LPBYTE)value, &size);
    RegCloseKey(hKey);

    return result == ERROR_SUCCESS && type == REG_DWORD;
}

BOOL ReadSystemPrefersDarkApps()
{
    DWORD value = 1;
    if (!ReadRegistryDword(HKEY_CURRENT_USER,
                           SAL_REG_KEY_WINDOWS_THEME_PERSONALIZE_W,
                           SAL_REG_VALUE_APPS_USE_LIGHT_THEME_W,
                           &value))
    {
        return FALSE;
    }

    return value == 0;
}

// Reads "Theme mode" from the configuration key the HOST is actually using.
//
// This used to try two hardcoded roots. That is wrong whenever Sally is not running on the
// default one: a Debug build lives under "Software\\Sally\\1.0 Debug", so the core read the
// theme from that key while every plugin dialog read it from "Software\\Sally\\1.0". Switching
// the core to the light theme left the FTP and Welcome dialogs black across restarts, because
// the two keys really did hold different values. Preview builds and imported configurations
// split the same way.
//
// The core now publishes the root it resolved into the process environment
// (PublishConfigRootToEnvironment), so prefer that and treat the hardcoded roots as a fallback
// for a plugin running outside a Sally that publishes it.
BOOL ReadConfiguredThemeMode(int* themeMode)
{
    try
    {
        std::wstring hostRoot;
        { std::lock_guard<std::mutex> lock(ProfileRootMutex); hostRoot = ProfileRootOverride; }
        if (!hostRoot.empty() || ReadEnvironmentVariableOwned(SAL_ENV_CONFIG_ROOT_W, hostRoot))
        {
            const std::wstring hostKey = hostRoot + L"\\" SAL_REG_SUBKEY_CONFIGURATION_W;
            DWORD value = PLUGIN_THEME_MODE_LIGHT;
            if (ReadRegistryDword(HKEY_CURRENT_USER, hostKey.c_str(), L"Theme mode", &value))
            {
                *themeMode = NormalizeThemeMode((int)value);
                return TRUE;
            }
            // The host named its root and it carries no "Theme mode" yet: that means the
            // default, NOT "go look in some other build's key".
            *themeMode = PLUGIN_THEME_MODE_LIGHT;
            return TRUE;
        }

        static const wchar_t* configRoots[] = {
            SAL_REG_ROOT_SALLY_1_0_W L"\\" SAL_REG_SUBKEY_CONFIGURATION_W,
            SAL_REG_ROOT_OPENSAL_5_0_W L"\\" SAL_REG_SUBKEY_CONFIGURATION_W,
        };

        for (int i = 0; i < _countof(configRoots); i++)
        {
            DWORD value = PLUGIN_THEME_MODE_LIGHT;
            if (ReadRegistryDword(HKEY_CURRENT_USER, configRoots[i], L"Theme mode", &value))
            {
                *themeMode = NormalizeThemeMode((int)value);
                return TRUE;
            }
        }
    }
    catch (const std::bad_alloc&)
    {
    }

    return FALSE;
}

void EnsureInitialized()
{
    if (Initialized)
        return;

    Initialized = TRUE;

    HMODULE hUxTheme = GetModuleHandleW(L"uxtheme.dll");
    if (hUxTheme == NULL)
        hUxTheme = LoadLibraryW(L"uxtheme.dll");
    if (hUxTheme != NULL)
        SetWindowThemePtr = (PFNSETWINDOWTHEME)GetProcAddress(hUxTheme, "SetWindowTheme");
}

void EnsureDialogBrushes()
{
    if (DialogDarkBrush == NULL)
        DialogDarkBrush = CreateSolidBrush(DARK_DIALOG_BG);
    if (InputDarkBrush == NULL)
        InputDarkBrush = CreateSolidBrush(DARK_INPUT_BG);
}

void MaybeSetWindowTheme(HWND hwnd, BOOL useDark)
{
    EnsureInitialized();
    if (SetWindowThemePtr != NULL)
        SetWindowThemePtr(hwnd, useDark ? UXTHEME_DARKMODE_EXPLORER : NULL, NULL);
}

BOOL IsThemeSettingHint(LPARAM lParam)
{
    if (lParam == 0)
        return FALSE;

    const wchar_t* valueName = reinterpret_cast<const wchar_t*>(lParam);
    if (valueName == NULL || *valueName == 0)
        return FALSE;

    return _wcsicmp(valueName, IMMERSIVE_COLOR_SET_PARAM) == 0 ||
           _wcsicmp(valueName, WINDOWS_THEME_ELEMENT_PARAM) == 0;
}

// Same white hairline as in the core - the control's NON-CLIENT frame, painted by
// Windows with system (light) colours. No theme class governs it, so paint it ourselves, the
// way the core's Find dialog has always done for its combos.
// A combobox has to be OWNER-DRAWN, not outlined.
//
// Painting the control normally and then drawing a 1px frame over the edge leaves the
// control's own white 2px frame and its white drop-down button underneath - measured on the
// FTP Connect dialog. Kept in lockstep with darkmode.cpp's PaintDarkComboClient().
const COLORREF DARK_COMBO_LINE = RGB(55, 55, 58);
const COLORREF DARK_COMBO_BUTTON = RGB(52, 52, 56);

void PluginFillRectSolid(HDC hdc, const RECT* rect, COLORREF color)
{
    HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(DC_BRUSH));
    COLORREF oldColor = SetDCBrushColor(hdc, color);
    FillRect(hdc, rect, (HBRUSH)GetStockObject(DC_BRUSH));
    SetDCBrushColor(hdc, oldColor);
    SelectObject(hdc, oldBrush);
}

void PluginDrawComboArrow(HDC hdc, const RECT* rect, COLORREF color)
{
    int centerX = (rect->left + rect->right) / 2;
    int centerY = (rect->top + rect->bottom) / 2;
    POINT arrow[3] = {
        {centerX - 3, centerY - 1},
        {centerX + 4, centerY - 1},
        {centerX, centerY + 3},
    };

    HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(DC_PEN));
    HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(DC_BRUSH));
    COLORREF oldPenColor = SetDCPenColor(hdc, color);
    COLORREF oldBrushColor = SetDCBrushColor(hdc, color);
    Polygon(hdc, arrow, 3);
    SetDCBrushColor(hdc, oldBrushColor);
    SetDCPenColor(hdc, oldPenColor);
    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldPen);
}

BOOL PluginGetChildRectInParent(HWND hParent, HWND hChild, RECT* rect)
{
    if (hParent == NULL || hChild == NULL || rect == NULL || !IsWindow(hParent) || !IsWindow(hChild))
        return FALSE;

    // A drop-list combo reports itself (or nothing) as hwndItem; treating the control as its own
    // child yields a rect covering the whole client, and ExcludeClipRect then erases everything
    // the painter is about to draw.
    if (hChild == hParent)
        return FALSE;
    if (!GetWindowRect(hChild, rect))
        return FALSE;
    MapWindowPoints(NULL, hParent, (POINT*)rect, 2);
    return TRUE;
}

BOOL PluginIsComboBoxControl(HWND hwnd)
{
    std::wstring className;
    if (!ReadWindowClassOwnedW(hwnd, className))
        return FALSE;
    return _wcsicmp(className.c_str(), COMBOBOX_CLASS_NAME) == 0;
}

BOOL PaintPluginDarkComboClient(HWND hwnd, HDC paintDC)
{
    PluginDarkModeColors colors;
    if (!PluginDarkMode_GetColors(&colors))
        return FALSE;

    RECT client;
    GetClientRect(hwnd, &client);
    if (client.right <= client.left || client.bottom <= client.top)
        return TRUE;

    COMBOBOXINFO cbi = {0};
    cbi.cbSize = sizeof(cbi);
    GetComboBoxInfo(hwnd, &cbi);

    RECT editRect;
    BOOL haveEditRect = PluginGetChildRectInParent(hwnd, cbi.hwndItem, &editRect);

    int savedDC = SaveDC(paintDC);
    if (haveEditRect)
        ExcludeClipRect(paintDC, editRect.left, editRect.top, editRect.right, editRect.bottom);

    PluginFillRectSolid(paintDC, &client, colors.InputBackground);

    int scrollWidth = GetSystemMetrics(SM_CXVSCROLL);
    int clientHeight = client.bottom - client.top;
    int buttonWidth = scrollWidth > clientHeight ? scrollWidth : clientHeight;
    RECT button = client;
    int buttonLeft = client.right - buttonWidth - 1;
    button.left = buttonLeft > client.left + 1 ? buttonLeft : client.left + 1;
    button.top = client.top + 1;
    button.right = client.right - 1;
    button.bottom = client.bottom - 1;
    if (button.right > button.left && button.bottom > button.top)
    {
        PluginFillRectSolid(paintDC, &button, DARK_COMBO_BUTTON);
        HGDIOBJ oldPen = SelectObject(paintDC, GetStockObject(DC_PEN));
        COLORREF oldPenColor = SetDCPenColor(paintDC, DARK_COMBO_LINE);
        MoveToEx(paintDC, button.left, button.top, NULL);
        LineTo(paintDC, button.left, button.bottom);
        SetDCPenColor(paintDC, oldPenColor);
        SelectObject(paintDC, oldPen);
        PluginDrawComboArrow(paintDC, &button,
                             IsWindowEnabled(hwnd) ? colors.InputText : colors.DisabledText);
    }

    // A CBS_DROPDOWNLIST combo has no edit child, so without this its selected item is never
    // drawn and the control renders as an empty box with an arrow. Plugin dialogs are full of
    // them - the FTP Logs picker, the confirmation combos, 7zip and renamer settings.
    if (!haveEditRect)
        ComboDarkDrawSelectedItem(hwnd, paintDC, client, button, {colors.InputText, colors.DisabledText, colors.Highlight, colors.HighlightText});

    RestoreDC(paintDC, savedDC);
    HBRUSH frameBrush = CreateSolidBrush(colors.Border);
    if (frameBrush != NULL)
    {
        FrameRect(paintDC, &client, frameBrush);
        DeleteObject(frameBrush);
    }
    return TRUE;
}

void PaintPluginDarkControlFrame(HWND hwnd)
{
    PluginDarkModeColors colors;
    if (!PluginDarkMode_GetColors(&colors))
        return;
    HDC hdc = GetWindowDC(hwnd);
    if (hdc == NULL)
        return;
    RECT rect;
    GetWindowRect(hwnd, &rect);
    OffsetRect(&rect, -rect.left, -rect.top);
    HBRUSH hBrush = CreateSolidBrush(colors.Border);
    if (hBrush != NULL)
    {
        FrameRect(hdc, &rect, hBrush);
        DeleteObject(hBrush);
    }
    ReleaseDC(hwnd, hdc);
}

LRESULT CALLBACK PluginEditFrameSubclassProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam,
                                             UINT_PTR uIdSubclass, DWORD_PTR dwRefData)
{
    UNREFERENCED_PARAMETER(dwRefData);

    switch (uMsg)
    {
    case WM_NCPAINT:
    {
        if (PluginDarkMode_ShouldUseDark())
        {
            // Scrollbars are non-client and painted by the default handler. Suppressing it left
            // multiline edits - the FTP log window, renamer stderr, dbviewer properties - with a
            // blank gutter and no usable scrollbar.
            const LONG style = GetWindowLong(hwnd, GWL_STYLE);
            if ((style & (WS_VSCROLL | WS_HSCROLL)) != 0)
            {
                LRESULT ret = DefSubclassProc(hwnd, uMsg, wParam, lParam);
                PaintPluginDarkControlFrame(hwnd);
                return ret;
            }
            PaintPluginDarkControlFrame(hwnd);
            return 0;
        }
        break;
    }

    case WM_PAINT:
    {
        // A combobox is owner-drawn outright - see PaintPluginDarkComboClient.
        if (PluginDarkMode_ShouldUseDark() && PluginIsComboBoxControl(hwnd))
        {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (hdc != NULL)
                PaintPluginDarkComboClient(hwnd, hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }

        LRESULT ret = DefSubclassProc(hwnd, uMsg, wParam, lParam);
        if (PluginDarkMode_ShouldUseDark())
            PaintPluginDarkControlFrame(hwnd);
        return ret;
    }

    case WM_PRINTCLIENT:
    {
        if (PluginDarkMode_ShouldUseDark() && PluginIsComboBoxControl(hwnd) &&
            PaintPluginDarkComboClient(hwnd, (HDC)wParam))
        {
            return 0;
        }
        break;
    }

    case WM_ERASEBKGND:
    {
        if (PluginDarkMode_ShouldUseDark() && PluginIsComboBoxControl(hwnd))
            return TRUE;
        break;
    }

    case WM_NCDESTROY:
    {
        RemoveWindowSubclass(hwnd, PluginEditFrameSubclassProc, uIdSubclass);
        break;
    }
    }

    return DefSubclassProc(hwnd, uMsg, wParam, lParam);
}

// Reads a header item's caption; the control does not report the required length,
// so grow the buffer while the text fills it. It stops when the text fits or when a
// larger buffer returns no more text (the control's own limit), so no fixed cap is needed.
static std::wstring ReadPluginHeaderItemText(HWND hwnd, int index, int* format)
{
    std::vector<wchar_t> text(128);
    size_t previousLength = 0;
    for (;;)
    {
        std::fill(text.begin(), text.end(), L'\0');
        HDITEMW item = {0};
        item.mask = HDI_TEXT | HDI_FORMAT;
        item.pszText = text.data();
        item.cchTextMax = (int)text.size();
        if (!SendMessageW(hwnd, HDM_GETITEMW, index, (LPARAM)&item))
            return std::wstring();
        *format = item.fmt;
        size_t length = wcsnlen(text.data(), text.size());
        if (length + 1 < text.size() || (previousLength != 0 && length == previousLength))
            return std::wstring(text.data(), length);
        previousLength = length;
        text.resize(text.size() * 2);
    }
}

// The list view's header is a separate control that the list's window theme does not
// recolor, so plugin list views kept a light header in dark mode. Same look as the
// core's dark header: input background, input text, border separators.
static BOOL PaintPluginDarkHeader(HWND hwnd, HDC paintDC, const PluginDarkModeColors& colors)
{
    PAINTSTRUCT ps;
    HDC hdc = paintDC != NULL ? paintDC : BeginPaint(hwnd, &ps);
    if (hdc == NULL)
        return FALSE;

    RECT client;
    GetClientRect(hwnd, &client);
    PluginFillRectSolid(hdc, &client, colors.InputBackground);

    HFONT font = (HFONT)SendMessage(hwnd, WM_GETFONT, 0, 0);
    HFONT oldFont = font != NULL ? (HFONT)SelectObject(hdc, font) : NULL;
    int oldBkMode = SetBkMode(hdc, TRANSPARENT);
    COLORREF oldTextColor = SetTextColor(hdc, colors.InputText);
    HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(DC_PEN));
    COLORREF oldPenColor = SetDCPenColor(hdc, colors.Border);

    const int padding = MulDiv(6, GetDeviceCaps(hdc, LOGPIXELSX), 96);
    int count = Header_GetItemCount(hwnd);
    for (int i = 0; i < count; i++)
    {
        RECT itemRect;
        if (!Header_GetItemRect(hwnd, i, &itemRect))
            continue;
        int format = 0;
        std::wstring text = ReadPluginHeaderItemText(hwnd, i, &format);

        RECT textRect = itemRect;
        textRect.left += padding;
        textRect.right -= padding;
        UINT flags = DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX;
        if ((format & HDF_CENTER) != 0)
            flags |= DT_CENTER;
        else if ((format & HDF_RIGHT) != 0)
            flags |= DT_RIGHT;
        else
            flags |= DT_LEFT;
        DrawTextW(hdc, text.c_str(), (int)text.size(), &textRect, flags);

        MoveToEx(hdc, itemRect.right - 1, itemRect.top, NULL);
        LineTo(hdc, itemRect.right - 1, itemRect.bottom);
    }
    MoveToEx(hdc, client.left, client.bottom - 1, NULL);
    LineTo(hdc, client.right, client.bottom - 1);

    SetDCPenColor(hdc, oldPenColor);
    SelectObject(hdc, oldPen);
    SetTextColor(hdc, oldTextColor);
    SetBkMode(hdc, oldBkMode);
    if (oldFont != NULL)
        SelectObject(hdc, oldFont);
    if (paintDC == NULL)
        EndPaint(hwnd, &ps);
    return TRUE;
}

static LRESULT CALLBACK PluginHeaderSubclassProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam,
                                                 UINT_PTR uIdSubclass, DWORD_PTR dwRefData)
{
    UNREFERENCED_PARAMETER(dwRefData);

    switch (uMsg)
    {
    case WM_PAINT:
    case WM_PRINTCLIENT:
    {
        // One theme lookup per paint: hot tracking repaints the header often.
        PluginDarkModeColors colors;
        HDC dc = uMsg == WM_PRINTCLIENT || wParam != 0 ? (HDC)wParam : NULL;
        if (PluginDarkMode_GetColors(&colors) && PaintPluginDarkHeader(hwnd, dc, colors))
            return 0;
        break;
    }

    case WM_ERASEBKGND:
        if (PluginDarkMode_ShouldUseDark())
            return TRUE;
        break;

    case WM_THEMECHANGED:
    case WM_SETTINGCHANGE:
    case WM_SYSCOLORCHANGE:
    case WM_SIZE:
    {
        LRESULT ret = DefSubclassProc(hwnd, uMsg, wParam, lParam);
        InvalidateRect(hwnd, NULL, TRUE);
        return ret;
    }

    case WM_NCDESTROY:
        RemoveWindowSubclass(hwnd, PluginHeaderSubclassProc, uIdSubclass);
        break;
    }

    return DefSubclassProc(hwnd, uMsg, wParam, lParam);
}

static void ApplyPluginHeaderTheme(HWND listView, BOOL useDark)
{
    HWND header = ListView_GetHeader(listView);
    if (header == NULL)
        return;
    MaybeSetWindowTheme(header, useDark);
    if (useDark)
        SetWindowSubclass(header, PluginHeaderSubclassProc, PLUGIN_HEADER_SUBCLASS_ID, 0);
    else
        RemoveWindowSubclass(header, PluginHeaderSubclassProc, PLUGIN_HEADER_SUBCLASS_ID);
    InvalidateRect(header, NULL, TRUE);
}

void ApplyPluginEditLikeTheme(HWND hwnd, BOOL useDark)
{
    if (hwnd == NULL || !IsWindow(hwnd))
        return;
    MaybeSetWindowTheme(hwnd, useDark);
    if (useDark)
        SetWindowSubclass(hwnd, PluginEditFrameSubclassProc, PLUGIN_EDIT_FRAME_SUBCLASS_ID, 0);
    else
        RemoveWindowSubclass(hwnd, PluginEditFrameSubclassProc, PLUGIN_EDIT_FRAME_SUBCLASS_ID);
    SetWindowPos(hwnd, NULL, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    InvalidateRect(hwnd, NULL, TRUE);
}

void ApplyComboBoxChildThemes(HWND hwnd, BOOL useDark)
{
    COMBOBOXINFO cbi = {0};
    cbi.cbSize = sizeof(cbi);
    if (!GetComboBoxInfo(hwnd, &cbi))
        return;
    if (cbi.hwndItem != NULL)
        ApplyPluginEditLikeTheme(cbi.hwndItem, useDark); // the edit inside the combo
    if (cbi.hwndList != NULL)
        MaybeSetWindowTheme(cbi.hwndList, useDark); // the drop-down list
}

const UINT_PTR PLUGIN_BUTTON_SUBCLASS_ID = 0x1831;
const wchar_t* PLUGIN_BUTTON_HOT_PROP = L"Sally.Plugin.DarkButtonHot";

LRESULT CALLBACK PluginButtonSubclassProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam,
                                         UINT_PTR subclass, DWORD_PTR)
{
    switch (message)
    {
    case WM_PAINT:
    case WM_PRINTCLIENT:
    {
        PluginDarkModeColors colors;
        if (PluginDarkMode_GetColors(&colors))
        {
            const ButtonDarkColors buttonColors{colors.DialogBackground, colors.DialogText, colors.DisabledText, colors.Border};
            HDC dc = message == WM_PRINTCLIENT ? reinterpret_cast<HDC>(wParam) : nullptr;
            const auto style = GetWindowLongPtrW(hwnd, GWL_STYLE);
            const BOOL painted = (style & BS_TYPEMASK) == BS_GROUPBOX
                ? ButtonDarkPaintGroupBox(hwnd, dc, buttonColors)
                : ButtonDarkPaintCheckRadio(hwnd, dc, buttonColors, GetPropW(hwnd, PLUGIN_BUTTON_HOT_PROP) != nullptr);
            if (painted) return 0;
        }
        break;
    }
    case WM_ERASEBKGND:
    {
        const auto style = GetWindowLongPtrW(hwnd, GWL_STYLE);
        if (PluginDarkMode_ShouldUseDark() &&
            ((style & BS_TYPEMASK) == BS_GROUPBOX || ButtonDarkIsCheckOrRadioStyle(style))) return TRUE;
        break;
    }
    case WM_MOUSEMOVE:
        if (!GetPropW(hwnd, PLUGIN_BUTTON_HOT_PROP))
        {
            SetPropW(hwnd, PLUGIN_BUTTON_HOT_PROP, reinterpret_cast<HANDLE>(1));
            TRACKMOUSEEVENT tracking{sizeof(tracking), TME_LEAVE, hwnd, 0};
            TrackMouseEvent(&tracking);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        break;
    case WM_MOUSELEAVE:
        RemovePropW(hwnd, PLUGIN_BUTTON_HOT_PROP);
        InvalidateRect(hwnd, nullptr, FALSE);
        break;
    case WM_SETTEXT:
    case WM_SETFONT:
    case WM_ENABLE:
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
    case WM_UPDATEUISTATE:
    case WM_THEMECHANGED:
    case WM_SETTINGCHANGE:
    case WM_SYSCOLORCHANGE:
    case WM_SIZE:
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
    case WM_LBUTTONUP:
    case WM_KEYDOWN:
    case WM_KEYUP:
    case WM_CANCELMODE:
    case WM_CAPTURECHANGED:
    case BM_SETSTYLE:
    case BM_SETCHECK:
    case BM_SETSTATE:
    {
        const auto result = DefSubclassProc(hwnd, message, wParam, lParam);
        InvalidateRect(hwnd, nullptr, TRUE);
        return result;
    }
    case WM_NCDESTROY:
        RemovePropW(hwnd, PLUGIN_BUTTON_HOT_PROP);
        RemoveWindowSubclass(hwnd, PluginButtonSubclassProc, subclass);
        break;
    }
    return DefSubclassProc(hwnd, message, wParam, lParam);
}

const UINT_PTR PLUGIN_TAB_SUBCLASS_ID = 0x1832;
const UINT_PTR PLUGIN_DIALOG_SUBCLASS_ID = 0x1833;

BOOL PaintPluginTabs(HWND hwnd, HDC supplied)
{
    PluginDarkModeColors colors;
    if (!PluginDarkMode_GetColors(&colors)) return FALSE;
    PAINTSTRUCT paint{};
    HDC dc = supplied ? supplied : BeginPaint(hwnd, &paint);
    if (!dc) return FALSE;
    const int saved = SaveDC(dc);
    RECT client{};
    GetClientRect(hwnd, &client);
    PluginDarkMode_FillRect(dc, &client, colors.DialogBackground);
    HFONT font = reinterpret_cast<HFONT>(SendMessageW(hwnd, WM_GETFONT, 0, 0));
    SelectObject(dc, font ? font : GetStockObject(DEFAULT_GUI_FONT));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, IsWindowEnabled(hwnd) ? colors.DialogText : colors.DisabledText);
    const int selected = TabCtrl_GetCurSel(hwnd);
    HBRUSH border = CreateSolidBrush(colors.Border);
    for (int index = 0; index < TabCtrl_GetItemCount(hwnd); ++index)
    {
        RECT tab{};
        if (!TabCtrl_GetItemRect(hwnd, index, &tab)) continue;
        PluginDarkMode_FillRect(dc, &tab, index == selected ? colors.DialogBackground : colors.InputBackground);
        if (border) FrameRect(dc, &tab, border);
        std::vector<wchar_t> text(64);
        TCITEMW item{};
        for (;;)
        {
            item.mask = TCIF_TEXT | TCIF_IMAGE;
            item.pszText = text.data();
            item.cchTextMax = static_cast<int>(text.size());
            item.iImage = -1;
            if (!SendMessageW(hwnd, TCM_GETITEMW, index, reinterpret_cast<LPARAM>(&item)))
            { text[0] = 0; break; }
            if (wcslen(text.data()) + 1 < text.size()) break;
            text.resize(text.size() * 2);
        }
        InflateRect(&tab, -4, -2);
        const HIMAGELIST images = TabCtrl_GetImageList(hwnd);
        if (images && item.iImage >= 0)
        {
            int width = 0, height = 0;
            ImageList_GetIconSize(images, &width, &height);
            ImageList_Draw(images, item.iImage, dc, tab.left, tab.top + (tab.bottom - tab.top - height) / 2, ILD_TRANSPARENT);
            tab.left += width + 4;
        }
        DWORD flags = DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_END_ELLIPSIS;
        const auto uiState = SendMessageW(hwnd, WM_QUERYUISTATE, 0, 0);
        if (uiState & UISF_HIDEACCEL) flags |= DT_HIDEPREFIX;
        DrawTextW(dc, text.data(), -1, &tab, flags);
        if (index == selected && GetFocus() == hwnd && !(uiState & UISF_HIDEFOCUS))
            DrawFocusRect(dc, &tab);
    }
    if (border) DeleteObject(border);
    RestoreDC(dc, saved);
    if (!supplied) EndPaint(hwnd, &paint);
    return TRUE;
}

LRESULT CALLBACK PluginTabSubclassProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam,
                                      UINT_PTR subclass, DWORD_PTR)
{
    if ((message == WM_PAINT || message == WM_PRINTCLIENT) &&
        PaintPluginTabs(hwnd, message == WM_PRINTCLIENT ? reinterpret_cast<HDC>(wParam) : nullptr)) return 0;
    if (message == WM_ERASEBKGND && PluginDarkMode_ShouldUseDark()) return TRUE;
    if (message == WM_NCDESTROY) RemoveWindowSubclass(hwnd, PluginTabSubclassProc, subclass);
    const auto result = DefSubclassProc(hwnd, message, wParam, lParam);
    switch (message)
    {
    case WM_SETFOCUS: case WM_KILLFOCUS: case WM_SETFONT: case WM_SETTEXT:
    case WM_UPDATEUISTATE: case WM_THEMECHANGED: case WM_SIZE: case TCM_SETCURSEL:
    case WM_KEYDOWN: case WM_LBUTTONDOWN:
        InvalidateRect(hwnd, nullptr, TRUE);
        break;
    }
    return result;
}

LRESULT CALLBACK PluginDialogSubclassProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam,
                                         UINT_PTR subclass, DWORD_PTR)
{
    // Native property sheets paint their frame with their own light brush,
    // including during PrintWindow, independently of WM_CTLCOLORDLG.
    const bool sheetPaint = (message == WM_PAINT || message == WM_PRINTCLIENT) && GetDlgItem(hwnd, 0x3020) != nullptr;
    if ((message == WM_ERASEBKGND || sheetPaint) && PluginDarkMode_ShouldUseDark())
    {
        PAINTSTRUCT paint{};
        HDC dc = message == WM_PAINT ? BeginPaint(hwnd, &paint) : reinterpret_cast<HDC>(wParam);
        if (!dc) return DefSubclassProc(hwnd, message, wParam, lParam);
        RECT client;
        GetClientRect(hwnd, &client);
        EnsureDialogBrushes();
        const int saved = SaveDC(dc);
        for (HWND child = GetWindow(hwnd, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
        {
            if (!IsWindowVisible(child)) continue;
            RECT bounds;
            GetWindowRect(child, &bounds);
            MapWindowPoints(nullptr, hwnd, reinterpret_cast<POINT*>(&bounds), 2);
            ExcludeClipRect(dc, bounds.left, bounds.top, bounds.right, bounds.bottom);
        }
        FillRect(dc, &client, DialogDarkBrush);
        if (saved) RestoreDC(dc, saved);
        if (message == WM_PAINT) EndPaint(hwnd, &paint);
        return message == WM_ERASEBKGND ? TRUE : 0;
    }
    if (message >= WM_CTLCOLORMSGBOX && message <= WM_CTLCOLORSTATIC)
        if (const auto brush = PluginDarkMode_GetDialogCtlColorBrush(message, reinterpret_cast<HDC>(wParam), reinterpret_cast<HWND>(lParam)))
            return reinterpret_cast<LRESULT>(brush);
    if (message == WM_NCDESTROY) RemoveWindowSubclass(hwnd, PluginDialogSubclassProc, subclass);
    const auto result = DefSubclassProc(hwnd, message, wParam, lParam);
    if (message == WM_THEMECHANGED || message == WM_SYSCOLORCHANGE ||
        (message == WM_SETTINGCHANGE && (wParam == SPI_SETHIGHCONTRAST || PluginDarkMode_OnSettingChange(lParam))))
    {
        PluginDarkMode_ApplyTitleBar(hwnd);
        PluginDarkMode_ApplyListTreeThemeRecursive(hwnd);
        RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
    }
    return result;
}

void ApplyListTreeThemeToControl(HWND hwnd, BOOL useDark)
{
    if (hwnd == NULL || !IsWindow(hwnd))
        return;

    std::wstring className;
    if (!ReadWindowClassOwnedW(hwnd, className))
        return;

    PluginDarkModeColors colors;
    PluginDarkMode_GetColors(&colors);

    if (_wcsicmp(className.c_str(), WC_TABCONTROLW) == 0)
    {
        if (useDark) SetWindowSubclass(hwnd, PluginTabSubclassProc, PLUGIN_TAB_SUBCLASS_ID, 0);
        else RemoveWindowSubclass(hwnd, PluginTabSubclassProc, PLUGIN_TAB_SUBCLASS_ID);
        InvalidateRect(hwnd, nullptr, TRUE);
        return;
    }

    if (_wcsicmp(className.c_str(), SCROLLBAR_CLASS_NAME) == 0)
    {
        MaybeSetWindowTheme(hwnd, useDark);
        InvalidateRect(hwnd, NULL, TRUE);
        return;
    }

    if (_wcsicmp(className.c_str(), WC_LISTVIEWW) == 0)
    {
        MaybeSetWindowTheme(hwnd, useDark);
        ApplyPluginHeaderTheme(hwnd, useDark);
        ListView_SetBkColor(hwnd, colors.InputBackground);
        ListView_SetTextBkColor(hwnd, colors.InputBackground);
        ListView_SetTextColor(hwnd, colors.InputText);
        InvalidateRect(hwnd, NULL, FALSE);
        return;
    }

    if (_wcsicmp(className.c_str(), WC_TREEVIEWW) == 0)
    {
        MaybeSetWindowTheme(hwnd, useDark);
        TreeView_SetBkColor(hwnd, colors.InputBackground);
        TreeView_SetTextColor(hwnd, colors.InputText);
        InvalidateRect(hwnd, NULL, FALSE);
        return;
    }

    if (_wcsicmp(className.c_str(), TOOLTIPS_CLASSW) == 0)
    {
        PluginDarkMode_ApplyTooltipTheme(hwnd);
        return;
    }

    // Plugin dialogs already got dark BACKGROUNDS (WM_CTLCOLOR* in winliblt), but
    // buttons, edits and comboboxes were never themed, so Windows drew them with their
    // light frames - bright white borders on every control in dark mode. The core does
    // theme these classes (darkmode.cpp ApplyListTreeThemeToControl); this helper did not,
    // which is why EVERY plugin dialog (not just FTP) looked half-themed.
    if (_wcsicmp(className.c_str(), BUTTON_CLASS_NAME) == 0)
    {
        MaybeSetWindowTheme(hwnd, useDark);
        const auto style = GetWindowLongPtrW(hwnd, GWL_STYLE);
        if (useDark && ((style & BS_TYPEMASK) == BS_GROUPBOX || ButtonDarkIsCheckOrRadioStyle(style)))
            SetWindowSubclass(hwnd, PluginButtonSubclassProc, PLUGIN_BUTTON_SUBCLASS_ID, 0);
        else
        {
            RemoveWindowSubclass(hwnd, PluginButtonSubclassProc, PLUGIN_BUTTON_SUBCLASS_ID);
            RemovePropW(hwnd, PLUGIN_BUTTON_HOT_PROP);
        }
        InvalidateRect(hwnd, NULL, TRUE);
        return;
    }

    if (_wcsicmp(className.c_str(), EDIT_CLASS_NAME) == 0)
    {
        ApplyPluginEditLikeTheme(hwnd, useDark); // paints its own frame in dark mode
        return;
    }

    if (_wcsicmp(className.c_str(), COMBOBOX_CLASS_NAME) == 0)
    {
        ApplyPluginEditLikeTheme(hwnd, useDark); // owner-drawn in dark mode
        ApplyComboBoxChildThemes(hwnd, useDark);
        return;
    }
}

BOOL CALLBACK ApplyListTreeThemeEnumProc(HWND hwnd, LPARAM lParam)
{
    ApplyListTreeThemeToControl(hwnd, (BOOL)lParam);
    return TRUE;
}

} // namespace

void PluginDarkMode_SetProfileRoot(const wchar_t* root)
{
    std::lock_guard<std::mutex> lock(ProfileRootMutex);
    ProfileRootOverride = root ? root : L"";
}

COLORREF PluginDarkMode_GetLinkColor()
{
    return PluginDarkMode_ShouldUseDark() ? RGB(124, 188, 255) : GetSysColor(COLOR_HOTLIGHT);
}

LRESULT PluginDarkMode_DrawLink(LPARAM notification)
{
    if (!PluginDarkMode_ShouldUseDark()) return CDRF_DODEFAULT;
    auto draw = reinterpret_cast<NMCUSTOMDRAW*>(notification);
    if (draw->dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
    if (draw->dwDrawStage == CDDS_ITEMPREPAINT) SetTextColor(draw->hdc, PluginDarkMode_GetLinkColor());
    return CDRF_DODEFAULT;
}

void PluginDarkMode_Initialize()
{
    EnsureInitialized();
}

BOOL PluginDarkMode_ShouldUseDark()
{
    EnsureInitialized();

    if (IsHighContrastEnabled())
        return FALSE;

    int themeMode = PLUGIN_THEME_MODE_LIGHT;
    if (!ReadConfiguredThemeMode(&themeMode))
        return FALSE;

    switch (themeMode)
    {
    case PLUGIN_THEME_MODE_DARK:
        return TRUE;

    case PLUGIN_THEME_MODE_SYSTEM:
        return ReadSystemPrefersDarkApps();

    default:
        return FALSE;
    }
}

BOOL PluginDarkMode_GetColors(PluginDarkModeColors* colors)
{
    if (colors == NULL)
        return FALSE;

    BOOL useDark = PluginDarkMode_ShouldUseDark();
    if (useDark)
    {
        colors->DialogBackground = DARK_DIALOG_BG;
        colors->DialogText = DARK_DIALOG_TEXT;
        colors->InputBackground = DARK_INPUT_BG;
        colors->InputText = DARK_INPUT_TEXT;
        colors->DisabledText = DARK_DISABLED_TEXT;
        colors->Border = DARK_BORDER;
        colors->Highlight = DARK_HIGHLIGHT;
        colors->HighlightText = RGB(255, 255, 255);
        colors->InactiveSelection = DARK_INACTIVE_SELECTION;
        colors->ToolTipBackground = DARK_TOOLTIP_BG;
        colors->ToolTipText = DARK_INPUT_TEXT;
        colors->CaptionBackground = DARK_CAPTION_BG;
        colors->CaptionText = RGB(255, 255, 255);
        colors->InactiveCaptionBackground = DARK_INACTIVE_CAPTION_BG;
        colors->InactiveCaptionText = DARK_DIALOG_TEXT;
    }
    else
    {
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
    }

    return useDark;
}

BOOL PluginDarkMode_OnSettingChange(LPARAM lParam)
{
    return IsThemeSettingHint(lParam);
}

void PluginDarkMode_ApplyTitleBar(HWND hwnd)
{
    EnsureInitialized();

    if (!IsTopLevelWindow(hwnd))
        return;

    BOOL useDark = PluginDarkMode_ShouldUseDark();
    HRESULT hrNew = DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE_NEW, &useDark, sizeof(useDark));
    if (FAILED(hrNew))
        DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE_OLD, &useDark, sizeof(useDark));

    COLORREF captionColor = DWMWA_COLOR_DEFAULT;
    COLORREF textColor = DWMWA_COLOR_DEFAULT;
    if (useDark)
    {
        captionColor = DARK_CAPTION_BG;
        textColor = RGB(255, 255, 255);
    }

    if (CaptionColorAttrSupported)
    {
        HRESULT hrCaption = DwmSetWindowAttribute(hwnd, DWMWA_CAPTION_COLOR, &captionColor, sizeof(captionColor));
        if (FAILED(hrCaption))
            CaptionColorAttrSupported = FALSE;
    }
    if (TextColorAttrSupported)
    {
        HRESULT hrText = DwmSetWindowAttribute(hwnd, DWMWA_TEXT_COLOR, &textColor, sizeof(textColor));
        if (FAILED(hrText))
            TextColorAttrSupported = FALSE;
    }
}

void PluginDarkMode_ApplyDialogTheme(HWND hwnd)
{
    if (!hwnd || !IsWindow(hwnd)) return;
    SetWindowSubclass(hwnd, PluginDialogSubclassProc, PLUGIN_DIALOG_SUBCLASS_ID, 0);
    PluginDarkMode_ApplyTitleBar(hwnd);
    PluginDarkMode_ApplyListTreeThemeRecursive(hwnd);
    RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

void PluginDarkMode_ApplyListTreeThemeRecursive(HWND root)
{
    if (root == NULL || !IsWindow(root))
        return;

    if (ListTreeThemeApplyDepth > 0)
        return;

    ListTreeThemeApplyDepth++;
    BOOL useDark = PluginDarkMode_ShouldUseDark();
    ApplyListTreeThemeToControl(root, useDark);
    EnumChildWindows(root, ApplyListTreeThemeEnumProc, (LPARAM)useDark);
    ListTreeThemeApplyDepth--;
}

void PluginDarkMode_ApplyTooltipTheme(HWND hwndTooltip)
{
    if (hwndTooltip == NULL || !IsWindow(hwndTooltip))
        return;

    PluginDarkModeColors colors;
    PluginDarkMode_GetColors(&colors);
    SendMessageW(hwndTooltip, TTM_SETTIPBKCOLOR, colors.ToolTipBackground, 0);
    SendMessageW(hwndTooltip, TTM_SETTIPTEXTCOLOR, colors.ToolTipText, 0);
    InvalidateRect(hwndTooltip, NULL, TRUE);
}

HBRUSH PluginDarkMode_GetDialogCtlColorBrush(UINT msg, HDC hdc, HWND hCtrl)
{
    if (hdc == NULL || !PluginDarkMode_ShouldUseDark())
        return NULL;

    EnsureDialogBrushes();
    if (DialogDarkBrush == NULL || InputDarkBrush == NULL)
        return NULL;

    switch (msg)
    {
    case WM_CTLCOLORDLG:
        SetBkColor(hdc, DARK_DIALOG_BG);
        return DialogDarkBrush;

    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
        SetTextColor(hdc, hCtrl != NULL && !IsWindowEnabled(hCtrl) ? DARK_DISABLED_TEXT : DARK_DIALOG_TEXT);
        SetBkColor(hdc, DARK_DIALOG_BG);
        SetBkMode(hdc, TRANSPARENT);
        return DialogDarkBrush;

    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
        SetTextColor(hdc, DARK_INPUT_TEXT);
        SetBkColor(hdc, DARK_INPUT_BG);
        SetBkMode(hdc, OPAQUE);
        return InputDarkBrush;
    }

    return NULL;
}

BOOL PluginDarkMode_FillRect(HDC hdc, const RECT* rect, COLORREF color)
{
    if (hdc == NULL || rect == NULL)
        return FALSE;

    HBRUSH brush = CreateSolidBrush(color);
    if (brush == NULL)
        return FALSE;

    FillRect(hdc, rect, brush);
    DeleteObject(brush);
    return TRUE;
}

BOOL PluginDarkMode_FillDialogBackground(HDC hdc, const RECT* rect)
{
    PluginDarkModeColors colors;
    PluginDarkMode_GetColors(&colors);
    return PluginDarkMode_FillRect(hdc, rect, colors.DialogBackground);
}

void PluginDarkMode_FillOwnerDrawBackground(HDC hdc, const RECT* rect, BOOL selected, BOOL focused)
{
    PluginDarkModeColors colors;
    BOOL useDark = PluginDarkMode_GetColors(&colors);
    COLORREF color = selected ? (focused || !useDark ? colors.Highlight : colors.InactiveSelection) : colors.InputBackground;
    PluginDarkMode_FillRect(hdc, rect, color);
}

COLORREF PluginDarkMode_GetOwnerDrawTextColor(BOOL selected, BOOL enabled)
{
    PluginDarkModeColors colors;
    PluginDarkMode_GetColors(&colors);
    if (!enabled)
        return colors.DisabledText;
    return selected ? colors.HighlightText : colors.InputText;
}
