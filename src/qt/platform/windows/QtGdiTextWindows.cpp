// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "../QtGdiText.h"
#include <mutex>

#include "../../mainwindow/QtMainFrameSpec.h"
#include "../../../common/PathDisplayUtils.h"

#include <vector>
#include <QImage>

#include <windows.h>
#include <shlwapi.h>
#include <usp10.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>

namespace sally::qt
{
namespace
{
struct DrawSurface
{
    HDC dc = nullptr;
    HBITMAP dib = nullptr;
    HGDIOBJ oldBitmap = nullptr;
    HGDIOBJ oldFont = nullptr;
    void* bits = nullptr;
    int width = 0, height = 0;

    bool Fit(int w, int h, HFONT font)
    {
        if (dc != nullptr && w <= width && h <= height)
            return true;
        Release();
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = w;
        bi.bmiHeader.biHeight = -h;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        dc = CreateCompatibleDC(nullptr);
        if (dc == nullptr)
            return false;
        dib = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (dib == nullptr)
        {
            Release();
            return false;
        }
        oldBitmap = SelectObject(dc, dib);
        oldFont = SelectObject(dc, font);
        width = w;
        height = h;
        return true;
    }

    void Release()
    {
        if (dc != nullptr && oldFont != nullptr)
            SelectObject(dc, oldFont);
        if (dc != nullptr && oldBitmap != nullptr)
            SelectObject(dc, oldBitmap);
        if (dib != nullptr)
            DeleteObject(dib);
        if (dc != nullptr)
            DeleteDC(dc);
        dc = nullptr;
        dib = nullptr;
        oldBitmap = nullptr;
        oldFont = nullptr;
        bits = nullptr;
        width = height = 0;
    }
};

void DrawInto(HFONT font, DrawSurface& surface, QImage& target, const std::function<void(HDC)>& draw,
              const QColor& color, const QRect& region = QRect())
{
    if (font == nullptr || target.isNull())
    {
        return;
    }
    const QRect box = region.isNull() ? target.rect() : region.intersected(target.rect());
    if (box.isEmpty() || !surface.Fit(box.width(), box.height(), font))
    {
        return;
    }
    HDC dc = surface.dc;
    void* bits = surface.bits;
    const int stride = surface.width * 4;
    const int copied = box.width() * 4;
    for (int row = 0; row < box.height(); row++)
    {
        std::memcpy(static_cast<unsigned char*>(bits) + row * stride,
                    reinterpret_cast<const QRgb*>(target.constScanLine(box.top() + row)) + box.left(), copied);
    }
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(color.red(), color.green(), color.blue()));
    SetViewportOrgEx(dc, -box.left(), -box.top(), nullptr);
    draw(dc);
    GdiFlush();
    for (int row = 0; row < box.height(); row++)
    {
        auto* line = reinterpret_cast<QRgb*>(target.scanLine(box.top() + row)) + box.left();
        std::memcpy(line, static_cast<const unsigned char*>(bits) + row * stride, copied);
        for (int col = 0; col < box.width(); col++)
        {
            line[col] |= 0xFF000000u;
        }
    }
}
}

struct QtGdiText::Impl
{
    HFONT font = nullptr;
    LOGFONTW baseLogFont = {};
    int basePixelSize = 0;
    QtGdiTextMetrics metrics;
    HDC measureDc = nullptr;
    HGDIOBJ measureOld = nullptr;
    std::mutex measureLock;

    HDC MeasureDc()
    {
        if (measureDc == nullptr && font != nullptr)
        {
            measureDc = CreateCompatibleDC(nullptr);
            if (measureDc != nullptr)
                measureOld = SelectObject(measureDc, font);
        }
        return measureDc;
    }

    DrawSurface surface;
    double scaledDpr = 1.0;
    HFONT scaledFont = nullptr;
    DrawSurface scaledSurface;
    std::mutex drawLock;

    HFONT DrawFontAndSurface(double dpr, DrawSurface*& outSurface)
    {
        if (dpr <= 1.0)
        {
            outSurface = &surface;
            return font;
        }
        if (scaledFont == nullptr || scaledDpr != dpr)
        {
            scaledSurface.Release();
            if (scaledFont != nullptr)
            {
                DeleteObject(scaledFont);
                scaledFont = nullptr;
            }
            LOGFONTW lf = baseLogFont;
            lf.lfHeight = -std::max(1, static_cast<int>(std::lround(basePixelSize * dpr)));
            scaledFont = CreateFontIndirectW(&lf);
            scaledDpr = dpr;
        }
        if (scaledFont != nullptr)
        {
            outSurface = &scaledSurface;
            return scaledFont;
        }
        outSurface = &surface;
        return font;
    }

    ~Impl()
    {
        scaledSurface.Release();
        if (scaledFont != nullptr)
        {
            DeleteObject(scaledFont);
        }
        surface.Release();
        if (measureDc != nullptr)
        {
            SelectObject(measureDc, measureOld);
            DeleteDC(measureDc);
        }
        if (font != nullptr)
        {
            DeleteObject(font);
        }
    }
};

QtGdiText::QtGdiText(const QtMenuFontSpec& spec)
    : impl_(std::make_unique<Impl>())
{
    LOGFONTW lf = {};
    lf.lfHeight = -spec.pixelSize;
    lf.lfWeight = spec.weight;
    lf.lfItalic = spec.italic ? TRUE : FALSE;
    lf.lfCharSet = DEFAULT_CHARSET;
    if (spec.grayscale)
        lf.lfQuality = ANTIALIASED_QUALITY;
    wcsncpy_s(lf.lfFaceName, spec.face.c_str(), _TRUNCATE);
    if (spec.fixedPitch)
        lf.lfPitchAndFamily = FIXED_PITCH | FF_DONTCARE;
    impl_->baseLogFont = lf;
    impl_->basePixelSize = spec.pixelSize;
    impl_->font = CreateFontIndirectW(&lf);
    if (impl_->font == nullptr)
    {
        return;
    }
    HDC dc = CreateCompatibleDC(nullptr);
    HGDIOBJ old = SelectObject(dc, impl_->font);
    TEXTMETRICW tm = {};
    GetTextMetricsW(dc, &tm);
    impl_->metrics = {tm.tmAscent, tm.tmDescent, tm.tmHeight, tm.tmAveCharWidth, tm.tmInternalLeading};
    SelectObject(dc, old);
    DeleteDC(dc);
}

QtGdiText::~QtGdiText() = default;

bool QtGdiText::IsValid() const
{
    return impl_->font != nullptr;
}

QtGdiTextMetrics QtGdiText::Metrics() const
{
    return impl_->metrics;
}

int QtGdiText::TextWidth(const std::wstring& text) const
{
    if (!IsValid())
    {
        return 0;
    }
    std::lock_guard<std::mutex> guard(impl_->measureLock);
    HDC dc = impl_->MeasureDc();
    if (dc == nullptr)
        return 0;
    RECT r = {0, 0, 0, 0};
    DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &r, DT_NOCLIP | DT_LEFT | DT_SINGLELINE | DT_CALCRECT);
    return r.right;
}

namespace
{
bool IsSimpleLtr(const std::wstring& text)
{
    for (wchar_t ch : text)
    {
        if (ch < 0x20 || ch >= 0x0590)
            return false;
    }
    return true;
}

int StripMnemonic(const std::wstring& text, bool hidePrefix, std::wstring& out)
{
    out.clear();
    out.reserve(text.size());
    int underline = -1;
    for (size_t i = 0; i < text.size(); i++)
    {
        if (text[i] == L'&' && i + 1 < text.size())
        {
            if (text[i + 1] != L'&' && !hidePrefix && underline < 0)
                underline = static_cast<int>(out.size());
            i++;
        }
        out.push_back(text[i]);
    }
    return underline;
}

bool ScaledAdvances(HDC measureDc, const std::wstring& text, double dpr, std::vector<int>& dx,
                    std::vector<int>& scaledCum)
{
    const int count = static_cast<int>(text.size());
    dx.clear();
    scaledCum.clear();
    if (measureDc == nullptr || count <= 0)
        return false;
    std::vector<int> cum(static_cast<size_t>(count), 0);
    SIZE size{};
    if (!GetTextExtentExPointW(measureDc, text.c_str(), count, 0, nullptr, cum.data(), &size))
        return false;
    dx.resize(static_cast<size_t>(count), 0);
    scaledCum.resize(static_cast<size_t>(count), 0);
    int prev = 0;
    for (int i = 0; i < count; i++)
    {
        const int cur = static_cast<int>(std::lround(cum[static_cast<size_t>(i)] * dpr));
        scaledCum[static_cast<size_t>(i)] = cur;
        dx[static_cast<size_t>(i)] = cur - prev;
        prev = cur;
    }
    return true;
}
}

void QtGdiText::Draw(QImage& target, int x, int y, const std::wstring& text, const QColor& color,
                     bool hidePrefix) const
{
    const double dpr = target.devicePixelRatio();
    const int sx = dpr > 1.0 ? static_cast<int>(std::lround(x * dpr)) : x;
    const int sy = dpr > 1.0 ? static_cast<int>(std::lround(y * dpr)) : y;
    const int h = dpr > 1.0 ? static_cast<int>(std::lround(impl_->metrics.height * dpr)) : impl_->metrics.height;
    const int w = dpr > 1.0 ? static_cast<int>(std::lround(TextWidth(text) * dpr)) : TextWidth(text);
    const QRect box(sx - h, sy - h, w + 2 * h, 3 * h);
    if (dpr > 1.0 && IsSimpleLtr(text))
    {
        std::wstring shown;
        const int underline = StripMnemonic(text, hidePrefix, shown);
        std::vector<int> dx, scaledCum;
        bool hasDx = false;
        if (!shown.empty())
        {
            std::lock_guard<std::mutex> mguard(impl_->measureLock);
            hasDx = ScaledAdvances(impl_->MeasureDc(), shown, dpr, dx, scaledCum);
        }
        if (hasDx)
        {
            std::lock_guard<std::mutex> guard(impl_->drawLock);
            DrawSurface* surface = nullptr;
            HFONT drawFont = impl_->DrawFontAndSurface(dpr, surface);
            DrawInto(drawFont, *surface, target, [&](HDC dc) {
                ExtTextOutW(dc, sx, sy, 0, nullptr, shown.c_str(), static_cast<UINT>(shown.size()), dx.data());
                if (underline >= 0 && static_cast<size_t>(underline) < scaledCum.size())
                {
                    const int ux0 = sx + (underline > 0 ? scaledCum[static_cast<size_t>(underline - 1)] : 0);
                    const int ux1 = sx + scaledCum[static_cast<size_t>(underline)];
                    const int uy = sy + static_cast<int>(std::lround((impl_->metrics.ascent + 1) * dpr));
                    const int uh = std::max(1, static_cast<int>(std::lround(dpr)));
                    RECT ur = {ux0, uy, ux1, uy + uh};
                    HBRUSH brush = CreateSolidBrush(RGB(color.red(), color.green(), color.blue()));
                    FillRect(dc, &ur, brush);
                    DeleteObject(brush);
                }
            }, color, box);
            return;
        }
    }
    std::wstring shown;
    if (hidePrefix)
        StripMnemonic(text, true, shown);
    std::lock_guard<std::mutex> guard(impl_->drawLock);
    DrawSurface* surface = nullptr;
    HFONT drawFont = impl_->DrawFontAndSurface(dpr, surface);
    DrawInto(drawFont, *surface, target, [&](HDC dc) {
        RECT r = {sx, sy, sx, sy};
        if (hidePrefix)
            DrawTextW(dc, shown.c_str(), static_cast<int>(shown.size()), &r, DT_LEFT | DT_SINGLELINE | DT_NOCLIP | DT_NOPREFIX);
        else
            DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &r, DT_LEFT | DT_SINGLELINE | DT_NOCLIP);
    }, color, box);
}

int QtGdiText::MissingGlyphs(const std::wstring& text) const
{
    if (!IsValid() || text.empty())
    {
        return 0;
    }
    std::lock_guard<std::mutex> guard(impl_->measureLock);
    HDC dc = impl_->MeasureDc();
    if (dc == nullptr)
        return 0;
    std::vector<WORD> glyphs(text.size());
    int missing = 0;
    if (GetGlyphIndicesW(dc, text.c_str(), static_cast<int>(text.size()), glyphs.data(),
                         GGI_MARK_NONEXISTING_GLYPHS) != GDI_ERROR)
    {
        for (WORD g : glyphs)
        {
            missing += g == 0xFFFF ? 1 : 0;
        }
    }
    return missing;
}

int QtGdiText::PlainWidth(const std::wstring& text) const
{
    if (!IsValid())
    {
        return 0;
    }
    std::lock_guard<std::mutex> guard(impl_->measureLock);
    HDC dc = impl_->MeasureDc();
    if (dc == nullptr)
        return 0;
    SIZE s = {0, 0};
    GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &s);
    return s.cx;
}

std::wstring QtGdiText::CompactPath(const std::wstring& path, int width) const
{
    if (!IsValid())
    {
        return path;
    }
    HDC dc = CreateCompatibleDC(nullptr);
    HGDIOBJ old = SelectObject(dc, impl_->font);
    std::vector<wchar_t> buff = MakeCompactPathBuffer(path);
    PathCompactPathW(dc, buff.data(), static_cast<UINT>(std::max(0, width)));
    SelectObject(dc, old);
    DeleteDC(dc);
    return buff.data();
}

std::vector<int> QtGdiText::CumulativeWidths(const std::wstring& text, bool completeExtents) const
{
    std::vector<int> widths(text.size(), 0);
    if (!IsValid() || text.empty())
    {
        return widths;
    }
    HDC dc = CreateCompatibleDC(nullptr);
    HGDIOBJ old = SelectObject(dc, impl_->font);
    SIZE s = {0, 0};
    if (completeExtents)
        GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &s);
    GetTextExtentExPointW(dc, text.c_str(), static_cast<int>(text.size()), completeExtents ? s.cx : 0,
                         nullptr, widths.data(), &s);
    SelectObject(dc, old);
    DeleteDC(dc);
    return widths;
}

void QtGdiText::DrawPlain(QImage& target, int x, int y, const std::wstring& text, const QColor& color) const
{
    const double dpr = target.devicePixelRatio();
    const int sx = dpr > 1.0 ? static_cast<int>(std::lround(x * dpr)) : x;
    const int sy = dpr > 1.0 ? static_cast<int>(std::lround(y * dpr)) : y;
    const int h = dpr > 1.0 ? static_cast<int>(std::lround(impl_->metrics.height * dpr)) : impl_->metrics.height;
    const int w = dpr > 1.0 ? static_cast<int>(std::lround(PlainWidth(text) * dpr)) : PlainWidth(text);
    const QRect box(sx - h, sy - h, w + 2 * h, 3 * h);
    std::vector<int> dx, scaledCum;
    bool hasDx = false;
    if (dpr > 1.0 && !text.empty() && IsSimpleLtr(text))
    {
        std::lock_guard<std::mutex> mguard(impl_->measureLock);
        hasDx = ScaledAdvances(impl_->MeasureDc(), text, dpr, dx, scaledCum);
    }
    std::lock_guard<std::mutex> guard(impl_->drawLock);
    DrawSurface* surface = nullptr;
    HFONT drawFont = impl_->DrawFontAndSurface(dpr, surface);
    DrawInto(drawFont, *surface, target,
             [&](HDC dc) {
                 ExtTextOutW(dc, sx, sy, 0, nullptr, text.c_str(), static_cast<UINT>(text.size()),
                             hasDx ? dx.data() : nullptr);
             },
             color, box);
}

void QtGdiText::DrawScript(QImage& target, int x, int y, const std::wstring& text, const QColor& color,
                           const QColor& background) const
{
    const double dpr = target.devicePixelRatio();
    const int sx = dpr > 1.0 ? static_cast<int>(std::lround(x * dpr)) : x;
    const int sy = dpr > 1.0 ? static_cast<int>(std::lround(y * dpr)) : y;
    const int count = static_cast<int>(text.size());
    if (dpr > 1.0 && count > 0 && IsSimpleLtr(text))
    {
        std::vector<int> dx, scaledCum;
        bool hasDx = false;
        {
            std::lock_guard<std::mutex> mguard(impl_->measureLock);
            hasDx = ScaledAdvances(impl_->MeasureDc(), text, dpr, dx, scaledCum);
        }
        if (hasDx)
        {
            std::lock_guard<std::mutex> guard(impl_->drawLock);
            DrawSurface* surface = nullptr;
            HFONT drawFont = impl_->DrawFontAndSurface(dpr, surface);
            DrawInto(drawFont, *surface, target, [&](HDC dc) {
                if (background.isValid())
                {
                    SetBkMode(dc, OPAQUE);
                    SetBkColor(dc, RGB(background.red(), background.green(), background.blue()));
                }
                const RECT clip = {0, 0, target.width(), target.height()};
                ExtTextOutW(dc, sx, sy, ETO_CLIPPED, &clip, text.c_str(), static_cast<UINT>(count), dx.data());
            }, color);
            return;
        }
    }
    std::lock_guard<std::mutex> guard(impl_->drawLock);
    DrawSurface* surface = nullptr;
    HFONT drawFont = impl_->DrawFontAndSurface(dpr, surface);
    if (count > 0)
    {
        bool drawn = false;
        DrawInto(drawFont, *surface, target, [&](HDC dc) {
            if (background.isValid())
            {
                SetBkMode(dc, OPAQUE);
                SetBkColor(dc, RGB(background.red(), background.green(), background.blue()));
            }
            SCRIPT_STRING_ANALYSIS ssa = nullptr;
            if (ScriptStringAnalyse(dc, text.c_str(), count, static_cast<int>(1.5 * count + 16), -1,
                                    SSA_LINK | SSA_FALLBACK | SSA_GLYPHS, -1, nullptr, nullptr, nullptr, nullptr, nullptr,
                                    &ssa) == S_OK)
            {
                const RECT clip = {0, 0, target.width(), target.height()};
                drawn = ScriptStringOut(ssa, sx, sy, 0, &clip, 0, 0, FALSE) == S_OK;
                ScriptStringFree(&ssa);
            }
        }, color);
        if (drawn)
            return;
    }
    std::vector<int> cumulative(static_cast<size_t>(count), 0), dx(static_cast<size_t>(count), 0);
    DrawInto(drawFont, *surface, target, [&](HDC dc) {
        SIZE size;
        int fit = 0;
        if (count > 0 && GetTextExtentExPointW(dc, text.c_str(), count, 0, &fit, cumulative.data(), &size))
            for (int i = 0; i < count; i++)
                dx[static_cast<size_t>(i)] = cumulative[static_cast<size_t>(i)] - (i > 0 ? cumulative[static_cast<size_t>(i - 1)] : 0);
        ExtTextOutW(dc, sx, sy, 0, nullptr, text.c_str(), static_cast<UINT>(count), count > 0 ? dx.data() : nullptr);
    }, color);
}

}
