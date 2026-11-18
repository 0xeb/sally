// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#include "precomp.h"
#include "syncglyph.h"
#include <algorithm>
#include <initializer_list>

void DrawSynchronizationGlyph(HDC dc, RECT bounds, unsigned marker, COLORREF ink,
    sally::tabs::SynchronizationState state)
{
    if (marker < 1 || marker > 32) return;
    const int saved = SaveDC(dc);
    const int width = bounds.right - bounds.left, height = bounds.bottom - bounds.top;
    const auto x = [&](int value) { return bounds.left + value * width / 20; };
    const auto y = [&](int value) { return bounds.top + value * height / 20; };
    HPEN pen = CreatePen(PS_SOLID, (std::max)(1, width / 12), ink);
    SelectObject(dc, pen); SelectObject(dc, GetStockObject(NULL_BRUSH));
    auto line = [&](std::initializer_list<POINT> points, bool closed = false) {
        if (points.size() < 2) return;
        const auto first = *points.begin(); MoveToEx(dc, x(first.x), y(first.y), nullptr);
        for (const auto point : points) LineTo(dc, x(point.x), y(point.y));
        if (closed) LineTo(dc, x(first.x), y(first.y));
    };
    auto circle = [&](int left, int top, int right, int bottom) { Ellipse(dc, x(left), y(top), x(right), y(bottom)); };
    switch (marker)
    {
    case 1: circle(3, 3, 17, 17); break;
    case 2: Rectangle(dc, x(4), y(4), x(16), y(16)); break;
    case 3: line({{10, 3}, {18, 17}, {2, 17}}, true); break;
    case 4: line({{10, 2}, {18, 10}, {10, 18}, {2, 10}}, true); break;
    case 5: line({{6, 3}, {14, 3}, {18, 10}, {14, 17}, {6, 17}, {2, 10}}, true); break;
    case 6: line({{10, 2}, {18, 8}, {15, 18}, {5, 18}, {2, 8}}, true); break;
    case 7: line({{6, 2}, {14, 2}, {18, 6}, {18, 14}, {14, 18}, {6, 18}, {2, 14}, {2, 6}}, true); break;
    case 8: line({{4, 4}, {16, 16}}); line({{16, 4}, {4, 16}}); break;
    case 9: line({{10, 2}, {10, 18}}); line({{2, 10}, {18, 10}}); break;
    case 10: line({{10, 2}, {12, 7}, {18, 8}, {14, 12}, {15, 18}, {10, 15}, {5, 18}, {6, 12}, {2, 8}, {8, 7}}, true); break;
    case 11: circle(3, 3, 17, 17); circle(7, 7, 13, 13); break;
    case 12: circle(4, 4, 16, 16); line({{10, 1}, {10, 6}}); line({{10, 14}, {10, 19}}); line({{1, 10}, {6, 10}}); line({{14, 10}, {19, 10}}); break;
    case 13: for (int at : {4, 10, 16}) line({{at, 4}, {at, 16}}); break;
    case 14: line({{4, 17}, {16, 3}}); break;
    case 15: line({{3, 4}, {10, 16}, {17, 4}}); break;
    case 16: Arc(dc, x(3), y(3), x(17), y(17), x(10), y(17), x(10), y(3)); line({{10, 3}, {10, 17}}); break;
    case 17: Rectangle(dc, x(3), y(3), x(17), y(17)); line({{10, 3}, {10, 17}}); line({{3, 10}, {17, 10}}); break;
    case 18: Arc(dc, x(4), y(3), x(16), y(15), x(16), y(9), x(4), y(9)); line({{4, 9}, {4, 16}}); line({{16, 9}, {16, 16}}); break;
    case 19: line({{4, 3}, {16, 3}, {4, 17}, {16, 17}}, true); break;
    case 20: line({{2, 10}, {18, 10}}); line({{11, 3}, {18, 10}, {11, 17}}); break;
    case 21: line({{7, 3}, {3, 3}, {3, 17}, {7, 17}}); line({{13, 3}, {17, 3}, {17, 17}, {13, 17}}); break;
    case 22: line({{10, 2}, {17, 8}, {10, 18}, {3, 8}}, true); break;
    case 23: line({{6, 4}, {11, 10}, {6, 16}, {1, 10}}, true); line({{14, 4}, {19, 10}, {14, 16}, {9, 10}}, true); break;
    case 24: circle(2, 6, 10, 14); circle(10, 6, 18, 14); break;
    default:
    {
        circle(1, 1, 19, 19);
        LOGFONTW font{}; GetObjectW(EnvFont, sizeof(font), &font);
        font.lfHeight = -(std::max)(9, height * 11 / 20);
        font.lfQuality = NONANTIALIASED_QUALITY; // icon color-key pixels must not blend with the transparent background
        HFONT glyphFont = CreateFontIndirectW(&font); SelectObject(dc, glyphFont);
        SetTextColor(dc, ink); SetBkMode(dc, TRANSPARENT);
        const auto text = std::to_wstring(marker);
        DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &bounds, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc, EnvFont); DeleteObject(glyphFont); break;
    }
    }
    if (state == sally::tabs::SynchronizationState::Following)
        for (int at : {11, 14, 17}) circle(at, 16, at + 1, 18);
    else if (state == sally::tabs::SynchronizationState::Unavailable)
    { line({{13, 13}, {19, 19}}); line({{19, 13}, {13, 19}}); }
    else if (state == sally::tabs::SynchronizationState::Paused)
    { line({{14, 13}, {14, 19}}); line({{18, 13}, {18, 19}}); }
    RestoreDC(dc, saved); DeleteObject(pen);
}

HICON CreateSynchronizationGlyphIcon(unsigned marker, COLORREF ink, int size)
{
    BITMAPINFO info{}; info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = size; info.bmiHeader.biHeight = -size;
    info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32; info.bmiHeader.biCompression = BI_RGB;
    void* memory = nullptr;
    HBITMAP color = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &memory, nullptr, 0);
    if (!color) return nullptr;
    HDC dc = CreateCompatibleDC(nullptr); const auto old = SelectObject(dc, color);
    auto* pixels = static_cast<DWORD*>(memory);
    std::fill(pixels, pixels + size * size, 0x00ff00ff);
    DrawSynchronizationGlyph(dc, {0, 0, size, size}, marker, ink);
    GdiFlush();
    for (int i = 0; i < size * size; ++i) pixels[i] = (pixels[i] & 0x00ffffff) == 0x00ff00ff ? 0 : pixels[i] | 0xff000000;
    SelectObject(dc, old);
    HBITMAP mask = CreateBitmap(size, size, 1, 1, nullptr);
    const auto previous = SelectObject(dc, mask); PatBlt(dc, 0, 0, size, size, BLACKNESS); SelectObject(dc, previous);
    ICONINFO icon{}; icon.fIcon = TRUE; icon.hbmColor = color; icon.hbmMask = mask;
    HICON result = CreateIconIndirect(&icon);
    DeleteObject(mask); DeleteObject(color); DeleteDC(dc); return result;
}
