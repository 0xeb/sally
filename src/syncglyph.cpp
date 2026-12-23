// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "syncglyph.h"
#include "common/ui/SynchronizationMarker.h"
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
    auto line = [&](std::initializer_list<sally::ui::MarkerPoint> points, bool closed = false) {
        if (points.size() < 2) return;
        const auto first = *points.begin(); MoveToEx(dc, x(first.x), y(first.y), nullptr);
        for (const auto point : points) LineTo(dc, x(point.x), y(point.y));
        if (closed) LineTo(dc, x(first.x), y(first.y));
    };
    auto circle = [&](int left, int top, int right, int bottom) { Ellipse(dc, x(left), y(top), x(right), y(bottom)); };
    auto rect = [&](int l, int t, int r, int b) { Rectangle(dc, x(l), y(t), x(r), y(b)); };
    auto arc = [&](int l, int t, int r, int b, int sx, int sy, int ex, int ey) {
        Arc(dc, x(l), y(t), x(r), y(b), x(sx), y(sy), x(ex), y(ey));
    };
    sally::ui::DrawMarker(marker, circle, rect, line, arc, [&](unsigned value) {
        LOGFONTW font{}; GetObjectW(EnvFont, sizeof(font), &font);
        font.lfHeight = -(std::max)(9, height * 11 / 20);
        font.lfQuality = NONANTIALIASED_QUALITY;
        HFONT glyphFont = CreateFontIndirectW(&font); SelectObject(dc, glyphFont);
        SetTextColor(dc, ink); SetBkMode(dc, TRANSPARENT);
        const auto text = std::to_wstring(value);
        DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &bounds, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc, EnvFont); DeleteObject(glyphFont);
    });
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
