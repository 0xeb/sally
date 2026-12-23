// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "../QtThemeParts.h"

#include <windows.h>
#include <uxtheme.h>
#include <commctrl.h>

#include "QtWindowsDpi96.h"
#include "../../dialogs/QtConfigurationFont.h"
#include "common/DialogFont.h"

#include <cmath>
#include <cstdint>
#include <vector>

namespace sally::qt
{
    SalLangFont QtSystemDialogFont(unsigned language, int dpi)
    {
        const auto font = Sally::Appearance::LocalizedDialogFont(Sally::Appearance::SystemDialogFont(dpi), static_cast<LANGID>(language));
        return {font.lfFaceName, configuration::FontPoints(font.lfHeight, dpi), static_cast<int>(font.lfWeight),
                font.lfItalic != 0, font.lfCharSet};
    }

    int QtMessageBoxFrameWidth()
    {
        RECT frame = {};
        sally::qt::AdjustWindowRectEx96(&frame, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE, WS_EX_DLGMODALFRAME);
        return frame.right - frame.left;
    }

    bool QtDialogFrameMargins(std::uint32_t style, std::uint32_t exStyle, int& left, int& top, int& right, int& bottom)
    {
        RECT frame = {};
        const DWORD ex = exStyle | ((style & DS_MODALFRAME) != 0 ? WS_EX_DLGMODALFRAME : 0);
        if (!sally::qt::AdjustWindowRectEx96(&frame, style & 0xFFFF0000u, FALSE, ex))
            return false;
        left = -frame.left;
        top = -frame.top;
        right = frame.right;
        bottom = frame.bottom;
        return true;
    }

    void QtApplyFramelessBorder(std::uintptr_t nativeWindow)
    {
        HWND hwnd = reinterpret_cast<HWND>(nativeWindow);
        if (hwnd == nullptr)
            return;
        const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
        if ((style & WS_BORDER) != 0)
            return;
        RECT client{};
        POINT origin{0, 0};
        if (!GetClientRect(hwnd, &client) || !ClientToScreen(hwnd, &origin))
            return;
        OffsetRect(&client, origin.x, origin.y);
        const LONG_PTR bordered = (style & ~WS_CAPTION) | WS_BORDER;
        SetWindowLongPtrW(hwnd, GWL_STYLE, bordered);
        const LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        using AdjustForDpi = BOOL(WINAPI*)(LPRECT, DWORD, BOOL, DWORD, UINT);
        using DpiForWin = UINT(WINAPI*)(HWND);
        HMODULE user32 = GetModuleHandleW(L"user32.dll");
        auto adjustForDpi =
            user32 != nullptr ? reinterpret_cast<AdjustForDpi>(GetProcAddress(user32, "AdjustWindowRectExForDpi")) : nullptr;
        auto dpiForWin =
            user32 != nullptr ? reinterpret_cast<DpiForWin>(GetProcAddress(user32, "GetDpiForWindow")) : nullptr;
        const UINT dpi = dpiForWin != nullptr ? dpiForWin(hwnd) : 96u;
        if (adjustForDpi != nullptr)
            adjustForDpi(&client, static_cast<DWORD>(bordered), FALSE, static_cast<DWORD>(exStyle), dpi);
        else
            AdjustWindowRectEx(&client, static_cast<DWORD>(bordered), FALSE, static_cast<DWORD>(exStyle));
        SetWindowPos(hwnd, nullptr, client.left, client.top, client.right - client.left, client.bottom - client.top,
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }

    bool QtMoveBorderedClientWindow(std::uintptr_t nativeWindow, int physX, int physY)
    {
        HWND hwnd = reinterpret_cast<HWND>(nativeWindow);
        if (hwnd == nullptr || (GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_BORDER) == 0)
            return false;
        RECT wr{}, cr{};
        POINT origin{0, 0};
        if (!GetWindowRect(hwnd, &wr) || !GetClientRect(hwnd, &cr) || !ClientToScreen(hwnd, &origin))
            return false;
        const int borderLeft = origin.x - wr.left;
        const int borderTop = origin.y - wr.top;
        SetWindowPos(hwnd, nullptr, physX - borderLeft, physY - borderTop, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        return true;
    }

    bool QtBorderedClientOrigin(std::uintptr_t nativeWindow, int& physX, int& physY)
    {
        HWND hwnd = reinterpret_cast<HWND>(nativeWindow);
        POINT origin{0, 0};
        if (hwnd == nullptr || (GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_BORDER) == 0 || !ClientToScreen(hwnd, &origin))
            return false;
        physX = origin.x;
        physY = origin.y;
        return true;
    }

    bool QtDrawThemePart(QImage& image, const QRect& rect, const QtThemePart& part)
    {
        if (image.isNull() || rect.isEmpty())
            return false;
        const double dpr = image.devicePixelRatio();
        const UINT dpi = dpr > 1.0 ? static_cast<UINT>(std::lround(96.0 * dpr)) : 96u;
        HTHEME theme = sally::qt::OpenThemeDataAtDpi(part.cls, dpi);
        if (theme == nullptr)
            return false;
        if (image.format() != QImage::Format_RGB32 && image.format() != QImage::Format_ARGB32)
            image = image.convertToFormat(QImage::Format_RGB32);
        const QRect physRect = dpr > 1.0 ? QRect(static_cast<int>(std::lround(rect.left() * dpr)),
                                                 static_cast<int>(std::lround(rect.top() * dpr)),
                                                 static_cast<int>(std::lround(rect.width() * dpr)),
                                                 static_cast<int>(std::lround(rect.height() * dpr)))
                                         : rect;
        const QRect region = dpr > 1.0 ? physRect.intersected(image.rect()) : image.rect();
        if (region.isEmpty())
        {
            CloseThemeData(theme);
            return false;
        }
        const int width = region.width(), height = region.height();
        HDC screen = GetDC(nullptr);
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = width;
        bi.bmiHeader.biHeight = -height;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        HBITMAP target = CreateCompatibleBitmap(screen, width, height);
        HDC dc = CreateCompatibleDC(screen);
        std::vector<std::uint32_t> px(static_cast<size_t>(width) * height);
        for (int y = 0; y < height; y++)
            memcpy(&px[static_cast<size_t>(y) * width],
                   reinterpret_cast<const std::uint32_t*>(image.constScanLine(region.top() + y)) + region.left(),
                   static_cast<size_t>(width) * 4);
        SetDIBits(screen, target, 0, height, px.data(), &bi, DIB_RGB_COLORS);
        HGDIOBJ old = SelectObject(dc, target);
        RECT r = {physRect.left() - region.left(), physRect.top() - region.top(),
                  physRect.left() - region.left() + physRect.width(), physRect.top() - region.top() + physRect.height()};
        bool done = SUCCEEDED(DrawThemeBackground(theme, dc, part.partId, part.stateId, &r, nullptr));
        SelectObject(dc, old);
        if (done && GetDIBits(screen, target, 0, height, px.data(), &bi, DIB_RGB_COLORS) == height)
            for (int y = 0; y < height; y++)
            {
                auto* line = reinterpret_cast<std::uint32_t*>(image.scanLine(region.top() + y)) + region.left();
                for (int x = 0; x < width; x++)
                    line[x] = 0xFF000000u | (px[static_cast<size_t>(y) * width + x] & 0xFFFFFF);
            }
        else
            done = false;
        DeleteDC(dc);
        DeleteObject(target);
        ReleaseDC(nullptr, screen);
        CloseThemeData(theme);
        return done;
    }

    QRect QtThemeContentRect(const QRect& rect, const QtThemePart& part)
    {
        HTHEME theme = sally::qt::OpenThemeData96(part.cls);
        if (theme == nullptr)
            return rect;
        RECT bounds = {rect.left(), rect.top(), rect.left() + rect.width(), rect.top() + rect.height()}, content;
        QRect out = rect;
        if (SUCCEEDED(GetThemeBackgroundContentRect(theme, nullptr, part.partId, part.stateId, &bounds, &content)))
            out = QRect(content.left, content.top, content.right - content.left, content.bottom - content.top);
        CloseThemeData(theme);
        return out;
    }

    bool QtThemeTextColor(const QtThemePart& part, SalRgb& color)
    {
        HTHEME theme = sally::qt::OpenThemeData96(part.cls);
        if (theme == nullptr)
            return false;
        COLORREF value = 0;
        const bool found = SUCCEEDED(GetThemeColor(theme, part.partId, part.stateId, 3803  , &value));
        CloseThemeData(theme);
        if (found)
            color = {GetRValue(value), GetGValue(value), GetBValue(value)};
        return found;
    }

    QtMenuFontSpec QtDialogFont(const std::wstring& face, int points, int weight, bool italic)
    {
        QtMenuFontSpec font;
        font.face = face;
        font.pixelSize = MulDiv(points, 96, 72);
        font.weight = weight;
        font.italic = italic;
        return font;
    }

    bool QtDrawSystemIcon(QtSystemIcon icon, int size, SalRgb face, QImage& out)
    {
        static const LPCWSTR ids[] = {IDI_HAND, IDI_QUESTION, IDI_EXCLAMATION, IDI_ASTERISK};
        HICON handle = static_cast<HICON>(LoadImageW(nullptr, ids[static_cast<int>(icon)], IMAGE_ICON, size, size, LR_SHARED));
        if (handle == nullptr)
            return false;
        HDC screen = GetDC(nullptr);
        HDC dc = CreateCompatibleDC(screen);
        HBITMAP target = CreateCompatibleBitmap(screen, size, size);
        HGDIOBJ old = SelectObject(dc, target);
        HBRUSH brush = CreateSolidBrush(RGB(face.R, face.G, face.B));
        RECT r = {0, 0, size, size};
        FillRect(dc, &r, brush);
        DeleteObject(brush);
        const bool drawn = DrawIconEx(dc, 0, 0, handle, size, size, 0, nullptr, DI_NORMAL) != FALSE;
        SelectObject(dc, old);
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = size;
        bi.bmiHeader.biHeight = -size;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        out = QImage(size, size, QImage::Format_RGB32);
        const bool read = drawn && GetDIBits(screen, target, 0, size, out.bits(), &bi, DIB_RGB_COLORS) == size;
        DeleteObject(target);
        DeleteDC(dc);
        ReleaseDC(nullptr, screen);
        return read;
    }

    bool QtDrawImageListSystemIcon(QtSystemIcon icon, int size, SalRgb background, QImage& out)
    {
        static const LPCWSTR ids[] = {IDI_HAND, IDI_QUESTION, IDI_EXCLAMATION, IDI_ASTERISK};
        HICON handle = static_cast<HICON>(LoadImageW(nullptr, ids[static_cast<int>(icon)], IMAGE_ICON, size, size, 0));
        if (handle == nullptr)
            return false;
        HIMAGELIST list = ImageList_Create(size, size, ILC_COLOR32 | ILC_MASK, 1, 1);
        ImageList_AddIcon(list, handle);
        DestroyIcon(handle);
        HDC screen = GetDC(nullptr);
        HDC dc = CreateCompatibleDC(screen);
        HBITMAP target = CreateCompatibleBitmap(screen, size, size);
        HGDIOBJ old = SelectObject(dc, target);
        const COLORREF back = RGB(background.R, background.G, background.B);
        HBRUSH brush = CreateSolidBrush(back);
        RECT r = {0, 0, size, size};
        FillRect(dc, &r, brush);
        DeleteObject(brush);
        const bool drawn = ImageList_DrawEx(list, 0, dc, 0, 0, 0, 0, back, CLR_DEFAULT, ILD_NORMAL) != FALSE;
        SelectObject(dc, old);
        ImageList_Destroy(list);
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = size;
        bi.bmiHeader.biHeight = -size;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        out = QImage(size, size, QImage::Format_RGB32);
        const bool read = drawn && GetDIBits(screen, target, 0, size, out.bits(), &bi, DIB_RGB_COLORS) == size;
        DeleteObject(target);
        DeleteDC(dc);
        ReleaseDC(nullptr, screen);
        return read;
    }

    SalRgb QtSystemGrayText()
    {
        const COLORREF c = GetSysColor(COLOR_GRAYTEXT);
        return {GetRValue(c), GetGValue(c), GetBValue(c)};
    }

    bool QtThemePartSize(const QtThemePart& part, QSize& size)
    {
        HTHEME theme = sally::qt::OpenThemeData96(part.cls);
        if (theme == nullptr)
            return false;
        SIZE s;
        const bool found = SUCCEEDED(GetThemePartSize(theme, nullptr, part.partId, part.stateId, nullptr, TS_DRAW, &s));
        CloseThemeData(theme);
        if (found)
            size = QSize(s.cx, s.cy);
        return found;
    }

    bool QtThemeContentMargins(const QtThemePart& part, QMargins& margins)
    {
        HTHEME theme = sally::qt::OpenThemeData96(part.cls);
        if (theme == nullptr)
            return false;
        MARGINS m;
        const bool found = SUCCEEDED(GetThemeMargins(theme, nullptr, part.partId, part.stateId, 3602  ,
                                                     nullptr, &m));
        CloseThemeData(theme);
        if (found)
            margins = QMargins(m.cxLeftWidth, m.cyTopHeight, m.cxRightWidth, m.cyBottomHeight);
        return found;
    }
}
