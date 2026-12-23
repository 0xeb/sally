// SPDX-FileCopyrightText: 2003 Kevin Koltzau
// SPDX-FileCopyrightText: 2021 Zhiyi Zhang for CodeWeavers
// SPDX-FileCopyrightText: Wine Project Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: LGPL-2.1-or-later

// ThemeImage - see ThemeImage.h. Each function names the Wine 11 function it follows.

#include "ThemeImage.h"

#include <algorithm>
#include <cstring>
#include <cwctype>

namespace
{
constexpr std::uint32_t DefaultTransparentColor = 0xFF00FF; // RGB(255, 0, 255)

std::wstring Lower(const std::wstring& s)
{
    std::wstring out(s);
    for (wchar_t& c : out)
        c = static_cast<wchar_t>(std::towlower(c));
    return out;
}

std::wstring Trim(const std::wstring& s)
{
    size_t b = 0, e = s.size();
    while (b < e && std::iswspace(s[b]))
        b++;
    while (e > b && std::iswspace(s[e - 1]))
        e--;
    return s.substr(b, e - b);
}

std::uint32_t Read32(const unsigned char* p)
{
    return static_cast<std::uint32_t>(p[0]) | static_cast<std::uint32_t>(p[1]) << 8 |
           static_cast<std::uint32_t>(p[2]) << 16 | static_cast<std::uint32_t>(p[3]) << 24;
}

std::uint16_t Read16(const unsigned char* p)
{
    return static_cast<std::uint16_t>(p[0] | p[1] << 8);
}

// MulDiv, rounding halves away from zero
int MulDivRound(int number, int numerator, int denominator)
{
    if (denominator == 0)
        return -1;
    const long long product = static_cast<long long>(number) * numerator;
    const long long d = denominator < 0 ? -static_cast<long long>(denominator) : denominator;
    const long long magnitude = ((product < 0 ? -product : product) + d / 2) / d;
    return static_cast<int>(((product < 0) != (denominator < 0)) ? -magnitude : magnitude);
}

enum class Transparency
{
    None,   // ALPHABLEND_NONE: StretchBlt, HALFTONE
    Binary, // ALPHABLEND_BINARY: TransparentBlt
    Full,   // ALPHABLEND_FULL: AlphaBlend
};

// The pixels a blit may touch: the canvas, within the clip
struct Target
{
    ThemeCanvas& canvas;
    ThemeRect clip;

    bool Inside(int x, int y) const
    {
        return x >= clip.left && x < clip.right && y >= clip.top && y < clip.bottom;
    }
    std::uint32_t& At(int x, int y) { return canvas.pixels[static_cast<size_t>(y) * canvas.stride + x]; }
};

std::uint32_t SourceAt(const ThemeBitmap& b, int x, int y)
{
    x = std::clamp(x, 0, b.width - 1);
    y = std::clamp(y, 0, b.height - 1);
    return b.pixels[static_cast<size_t>(y) * b.width + x];
}

// linear_interpolate / bilinear_interpolate (dibdrv/primitives.c): float arithmetic as Wine's
unsigned char LinearInterpolate(unsigned char start, unsigned char end, float delta)
{
    return static_cast<unsigned char>(start + (end - start) * delta + 0.5f);
}

unsigned char BilinearInterpolate(unsigned char c00, unsigned char c01, unsigned char c10, unsigned char c11, float dx,
                                  float dy)
{
    return LinearInterpolate(LinearInterpolate(c00, c01, dx), LinearInterpolate(c10, c11, dx), dy);
}

// halftone_888: the HALFTONE stretch of an opaque source
void Halftone(Target& t, int dx, int dy, int dw, int dh, const ThemeBitmap& src, int sx, int sy, int sw, int sh)
{
    const int srcLeft = std::max(sx, 0), srcTop = std::max(sy, 0);
    const int srcRight = std::min(sx + sw, src.width), srcBottom = std::min(sy + sh, src.height);
    if (srcRight <= srcLeft || srcBottom <= srcTop)
        return;
    const float incX = static_cast<float>(srcRight - srcLeft) / dw;
    const float incY = static_cast<float>(srcBottom - srcTop) / dh;
    float floatY = static_cast<float>(srcTop);
    for (int y = 0; y < dh; y++)
    {
        floatY = std::clamp(floatY, static_cast<float>(srcTop), static_cast<float>(srcBottom - 1));
        const int y0 = static_cast<int>(floatY);
        const int y1 = std::clamp(y0 + 1, srcTop, srcBottom - 1);
        const float fy = floatY - y0;
        float floatX = static_cast<float>(srcLeft);
        for (int x = 0; x < dw; x++)
        {
            floatX = std::clamp(floatX, static_cast<float>(srcLeft), static_cast<float>(srcRight - 1));
            const int x0 = static_cast<int>(floatX);
            const int x1 = std::clamp(x0 + 1, srcLeft, srcRight - 1);
            const float fx = floatX - x0;
            if (t.Inside(dx + x, dy + y))
            {
                const std::uint32_t c00 = SourceAt(src, x0, y0), c01 = SourceAt(src, x1, y0);
                const std::uint32_t c10 = SourceAt(src, x0, y1), c11 = SourceAt(src, x1, y1);
                auto channel = [&](int shift) {
                    return static_cast<std::uint32_t>(BilinearInterpolate(
                        static_cast<unsigned char>(c00 >> shift), static_cast<unsigned char>(c01 >> shift),
                        static_cast<unsigned char>(c10 >> shift), static_cast<unsigned char>(c11 >> shift), fx, fy));
                };
                t.At(dx + x, dy + y) = 0xFF000000u | channel(16) << 16 | channel(8) << 8 | channel(0);
            }
            floatX += incX;
        }
        floatY += incY;
    }
}

// UXTHEME_StretchBlt: AlphaBlend for an image with alpha, TransparentBlt for a colour-keyed one,
// else StretchBlt in HALFTONE mode (a plain copy at the same size)
void StretchBlt(Target& t, int dx, int dy, int dw, int dh, const ThemeBitmap& src, int sx, int sy, int sw, int sh,
                Transparency transparency, std::uint32_t transparentColor)
{
    if (dw <= 0 || dh <= 0 || sw <= 0 || sh <= 0)
        return;
    if (transparency == Transparency::None && (dw != sw || dh != sh))
    {
        Halftone(t, dx, dy, dw, dh, src, sx, sy, sw, sh);
        return;
    }
    // AlphaBlend and TransparentBlt stretch with COLORONCOLOR first
    const std::vector<int> mapX = ThemeStretchMap(dw, sw, false);
    const std::vector<int> mapY = ThemeStretchMap(dh, sh, true);
    for (int y = 0; y < dh; y++)
        for (int x = 0; x < dw; x++)
        {
            if (!t.Inside(dx + x, dy + y))
                continue;
            const int srcX = sx + mapX[static_cast<size_t>(x)], srcY = sy + mapY[static_cast<size_t>(y)];
            if (srcX < 0 || srcY < 0 || srcX >= src.width || srcY >= src.height)
                continue;
            const std::uint32_t s = src.pixels[static_cast<size_t>(srcY) * src.width + srcX];
            std::uint32_t& d = t.At(dx + x, dy + y);
            if (transparency == Transparency::Full)
                d = ThemeBlendArgb(d, s);
            else if (transparency == Transparency::Binary)
            {
                if ((s & 0xFFFFFF) != transparentColor)
                    d = 0xFF000000u | (s & 0xFFFFFF);
            }
            else
                d = 0xFF000000u | (s & 0xFFFFFF);
        }
}

// UXTHEME_SizedBlt: stretched, or tiled from the source's origin
void SizedBlt(Target& t, int dx, int dy, int dw, int dh, const ThemeBitmap& src, int sx, int sy, int sw, int sh,
              bool tile, Transparency transparency, std::uint32_t transparentColor)
{
    if (!tile)
    {
        StretchBlt(t, dx, dy, dw, dh, src, sx, sy, sw, sh, transparency, transparentColor);
        return;
    }
    if (sw <= 0 || sh <= 0)
        return;
    if (sw >= dw && sh >= dh)
    {
        const int w = std::min(dw, sw), h = std::min(dh, sh);
        StretchBlt(t, dx, dy, w, h, src, sx, sy, w, h, transparency, transparentColor);
        return;
    }
    // the tiling built in a bitmap first, then blitted at its size
    ThemeBitmap tiled;
    tiled.width = dw;
    tiled.height = dh;
    tiled.hasAlpha = src.hasAlpha;
    tiled.pixels.resize(static_cast<size_t>(dw) * dh);
    for (int y = 0; y < dh; y++)
        for (int x = 0; x < dw; x++)
            tiled.pixels[static_cast<size_t>(y) * dw + x] = SourceAt(src, sx + x % sw, sy + y % sh);
    StretchBlt(t, dx, dy, dw, dh, tiled, 0, 0, dw, dh, transparency, transparentColor);
}

enum class BgType
{
    None,
    ImageFile,
    BorderFill,
};

BgType BackgroundType(const ThemeData& theme, const ThemePart& p)
{
    const std::wstring* v = theme.Find(p.cls, p.part, p.state, L"BgType");
    if (v == nullptr)
        return BgType::BorderFill;
    const std::wstring s = Lower(*v);
    if (s == L"imagefile")
        return BgType::ImageFile;
    if (s == L"none")
        return BgType::None;
    return BgType::BorderFill;
}

std::wstring Enum(const ThemeData& theme, const ThemePart& p, const wchar_t* property)
{
    const std::wstring* v = theme.Find(p.cls, p.part, p.state, property);
    return v != nullptr ? Lower(*v) : std::wstring();
}

struct Margins
{
    int left = 0, right = 0, top = 0, bottom = 0;
};

bool ThemeMargins(const ThemeData& theme, const ThemePart& p, const wchar_t* property, Margins& m)
{
    std::vector<int> v;
    if (!theme.Ints(p.cls, p.part, p.state, property, v) || v.size() < 4)
        return false;
    m = {v[0], v[1], v[2], v[3]};
    return true;
}

// UXTHEME_LoadImage: the state's cell of the bitmap
ThemeRect ImageCell(const ThemeData& theme, const ThemePart& p, const ThemeBitmap& b);

// UXTHEME_SelectImage: the bitmap a part draws in a 'width' x 'height' rectangle - for a
// background, ImageFile when the part also has glyph images; else ImageFile7..1, the first the
// theme's DPI reaches (ImageSelectType Dpi) or the first whose size (MinSizeN, else its own cell)
// fits the rectangle (Size), ImageFile1 when none; else ImageFile (GlyphImageFile)
const ThemeBitmap* SelectImage(const ThemeData& theme, const ThemePart& p, bool glyph, int width, int height)
{
    auto file = [&](const std::wstring& property) -> const ThemeBitmap* {
        const std::wstring* name = theme.Find(p.cls, p.part, p.state, property);
        return name != nullptr ? theme.Bitmap(Trim(*name)) : nullptr;
    };
    if (!glyph && Enum(theme, p, L"GlyphType") == L"imageglyph" && theme.Find(p.cls, p.part, p.state, L"ImageFile"))
        return file(L"ImageFile");
    const std::wstring select = Enum(theme, p, L"ImageSelectType");
    const ThemeBitmap* chosen = nullptr;
    if (select == L"dpi")
    {
        for (int i = 7; i >= 1; i--)
        {
            int required = 0;
            if (theme.Int(p.cls, p.part, p.state, L"MinDpi" + std::to_wstring(i), required) && required != 0 &&
                theme.Dpi() >= required)
                return file(L"ImageFile" + std::to_wstring(i));
        }
        chosen = file(L"ImageFile1");
    }
    else if (select == L"size")
    {
        for (int i = 7; i >= 1; i--)
        {
            const ThemeBitmap* candidate = file(L"ImageFile" + std::to_wstring(i));
            if (candidate == nullptr)
                continue;
            std::vector<int> required;
            int reqW, reqH;
            if (theme.Ints(p.cls, p.part, p.state, L"MinSize" + std::to_wstring(i), required) && required.size() >= 2)
            {
                reqW = required[0];
                reqH = required[1];
            }
            else // the size of the Nth image
            {
                const ThemeRect cell = ImageCell(theme, p, *candidate);
                reqW = cell.right - cell.left;
                reqH = cell.bottom - cell.top;
            }
            if (reqW <= width && reqH <= height)
                return candidate;
        }
        chosen = file(L"ImageFile1");
    }
    if (chosen == nullptr)
        chosen = file(glyph ? L"GlyphImageFile" : L"ImageFile");
    return chosen;
}

// UXTHEME_LoadImage: the state's cell of the bitmap
ThemeRect ImageCell(const ThemeData& theme, const ThemePart& p, const ThemeBitmap& b)
{
    int count = 1;
    theme.Int(p.cls, p.part, p.state, L"ImageCount", count);
    const int index = std::max(std::min(count, p.stateId), 1) - 1;
    if (count < 1)
        count = 1;
    if (Enum(theme, p, L"ImageLayout") == L"vertical")
    {
        const int h = b.height / count;
        return {0, index * h, b.width, index * h + h};
    }
    const int w = b.width / count;
    return {index * w, 0, index * w + w, b.height};
}

// get_transparency
void TransparencyOf(const ThemeData& theme, const ThemePart& p, const ThemeBitmap& b, bool glyph,
                    Transparency& transparency, std::uint32_t& color)
{
    color = DefaultTransparentColor;
    if (b.hasAlpha)
    {
        transparency = Transparency::Full;
        return;
    }
    bool transparent = false;
    theme.Bool(p.cls, p.part, p.state, glyph ? L"GlyphTransparent" : L"Transparent", transparent);
    if (!transparent)
    {
        transparency = Transparency::None;
        return;
    }
    transparency = Transparency::Binary;
    if (!theme.Color(p.cls, p.part, p.state, glyph ? L"GlyphTransparentColor" : L"TransparentColor", color))
        color = DefaultTransparentColor;
    if (!b.hasDefaultTransparent && color == DefaultTransparentColor)
        transparency = Transparency::None;
}

int Align(const ThemeData& theme, const ThemePart& p, const wchar_t* property)
{
    const std::wstring a = Enum(theme, p, property);
    if (a == L"left" || a == L"top")
        return 0;
    if (a == L"right" || a == L"bottom")
        return 2;
    return 1; // center
}

// UXTHEME_DrawImageBackground
bool DrawImageBackground(Target& t, const ThemeData& theme, const ThemePart& p, ThemeRect& rect)
{
    const ThemeBitmap* b = SelectImage(theme, p, false, rect.right - rect.left, rect.bottom - rect.top);
    if (b == nullptr || b->width <= 0 || b->height <= 0)
        return false;
    const ThemeRect src = ImageCell(theme, p, *b);
    Transparency transparency;
    std::uint32_t color;
    TransparencyOf(theme, p, *b, false, transparency, color);
    int dstW = rect.right - rect.left, dstH = rect.bottom - rect.top;
    const int srcW = src.right - src.left, srcH = src.bottom - src.top;
    const std::wstring sizing = Enum(theme, p, L"SizingType");
    if (sizing == L"truesize")
    {
        int drawW = srcW, drawH = srcH; // get_image_part_size, TS_DRAW, at the image's DPI
        if (dstW < 0 || dstH < 0 || (dstW < srcW && dstH < srcH))
        {
            drawW = dstW;
            drawH = dstH;
        }
        const int halign = Align(theme, p, L"HAlign"), valign = Align(theme, p, L"VAlign");
        int left = rect.left, top = rect.top;
        if (halign == 1)
            left += dstW / 2 - drawW / 2;
        else if (halign == 2)
            left = rect.right - drawW;
        if (valign == 1)
            top += dstH / 2 - drawH / 2;
        else if (valign == 2)
            top = rect.bottom - drawH;
        rect = {left, top, left + drawW, top + drawH};
        StretchBlt(t, left, top, drawW, drawH, *b, src.left, src.top, srcW, srcH, transparency, color);
        return true;
    }
    const bool tile = sizing == L"tile";
    dstW = std::abs(dstW);
    dstH = std::abs(dstH);
    Margins sm;
    ThemeMargins(theme, p, L"SizingMargins", sm);
    if (sm.top + sm.bottom > dstH || sm.left + sm.right > dstW) // a destination smaller than the margins
    {
        if (sm.top + sm.bottom > dstH)
        {
            sm.top = MulDivRound(sm.top, dstH, srcH);
            sm.bottom = dstH - sm.top;
        }
        if (sm.left + sm.right > dstW)
        {
            sm.left = MulDivRound(sm.left, dstW, srcW);
            sm.right = dstW - sm.left;
        }
    }
    const int ox = rect.left, oy = rect.top;
    StretchBlt(t, ox, oy, sm.left, sm.top, *b, src.left, src.top, sm.left, sm.top, transparency, color);
    StretchBlt(t, ox + dstW - sm.right, oy, sm.right, sm.top, *b, src.right - sm.right, src.top, sm.right, sm.top,
               transparency, color);
    StretchBlt(t, ox, oy + dstH - sm.bottom, sm.left, sm.bottom, *b, src.left, src.bottom - sm.bottom, sm.left,
               sm.bottom, transparency, color);
    StretchBlt(t, ox + dstW - sm.right, oy + dstH - sm.bottom, sm.right, sm.bottom, *b, src.right - sm.right,
               src.bottom - sm.bottom, sm.right, sm.bottom, transparency, color);
    const int dstCenterW = dstW - (sm.left + sm.right), srcCenterW = srcW - (sm.left + sm.right);
    const int dstCenterH = dstH - (sm.top + sm.bottom), srcCenterH = srcH - (sm.top + sm.bottom);
    if (dstCenterW > 0)
    {
        SizedBlt(t, ox + sm.left, oy, dstCenterW, sm.top, *b, src.left + sm.left, src.top, srcCenterW, sm.top, tile,
                 transparency, color);
        SizedBlt(t, ox + sm.left, oy + dstH - sm.bottom, dstCenterW, sm.bottom, *b, src.left + sm.left,
                 src.bottom - sm.bottom, srcCenterW, sm.bottom, tile, transparency, color);
    }
    if (dstCenterH > 0)
    {
        SizedBlt(t, ox, oy + sm.top, sm.left, dstCenterH, *b, src.left, src.top + sm.top, sm.left, srcCenterH, tile,
                 transparency, color);
        SizedBlt(t, ox + dstW - sm.right, oy + sm.top, sm.right, dstCenterH, *b, src.right - sm.right,
                 src.top + sm.top, sm.right, srcCenterH, tile, transparency, color);
    }
    if (dstCenterH > 0 && dstCenterW > 0)
    {
        bool borderOnly = false;
        theme.Bool(p.cls, p.part, p.state, L"BorderOnly", borderOnly);
        if (!borderOnly)
            SizedBlt(t, ox + sm.left, oy + sm.top, dstCenterW, dstCenterH, *b, src.left + sm.left, src.top + sm.top,
                     srcCenterW, srcCenterH, tile, transparency, color);
    }
    return true;
}

void FillRect(Target& t, const ThemeRect& r, std::uint32_t color)
{
    for (int y = r.top; y < r.bottom; y++)
        for (int x = r.left; x < r.right; x++)
            if (t.Inside(x, y))
                t.At(x, y) = 0xFF000000u | color;
}

// UXTHEME_DrawBorderBackground: UXTHEME_DrawBorderRectangle (a one-pixel pen's outline; wider
// pens are not used by Sally's parts) and UXTHEME_DrawBackgroundFill (solid fills)
bool DrawBorderBackground(Target& t, const ThemeData& theme, const ThemePart& p, const ThemeRect& rect)
{
    ThemeRect inner = rect;
    int borderSize = 1;
    theme.Int(p.cls, p.part, p.state, L"BorderSize", borderSize);
    if (borderSize > 0)
    {
        std::uint32_t border = 0;
        theme.Color(p.cls, p.part, p.state, L"BorderColor", border);
        for (int i = 0; i < borderSize; i++) // Polyline with a pen 'borderSize' wide, centred on the outline
        {
            const int o = i - borderSize / 2;
            const ThemeRect r{rect.left + o, rect.top + o, rect.right - o, rect.bottom - o};
            FillRect(t, {r.left, r.top, r.right, r.top + 1}, border);
            FillRect(t, {r.left, r.bottom - 1, r.right, r.bottom}, border);
            FillRect(t, {r.left, r.top, r.left + 1, r.bottom}, border);
            FillRect(t, {r.right - 1, r.top, r.right, r.bottom}, border);
        }
        inner = {rect.left + borderSize, rect.top + borderSize, rect.right - borderSize, rect.bottom - borderSize};
    }
    const std::wstring fill = Enum(theme, p, L"FillType");
    if (fill.empty() || fill == L"solid")
    {
        std::uint32_t color = 0xFFFFFF;
        theme.Color(p.cls, p.part, p.state, L"FillColor", color);
        FillRect(t, inner, color);
    }
    return true;
}

// UXTHEME_DrawGlyph / UXTHEME_DrawImageGlyph
void DrawGlyph(Target& t, const ThemeData& theme, const ThemePart& p, const ThemeRect& rect)
{
    if (Enum(theme, p, L"GlyphType") != L"imageglyph")
        return;
    const ThemeBitmap* b = SelectImage(theme, p, true, rect.right - rect.left, rect.bottom - rect.top);
    if (b == nullptr || b->width <= 0 || b->height <= 0)
        return;
    const ThemeRect src = ImageCell(theme, p, *b);
    Transparency transparency;
    std::uint32_t color;
    TransparencyOf(theme, p, *b, true, transparency, color);
    const int dstW = rect.right - rect.left, dstH = rect.bottom - rect.top;
    const int srcW = src.right - src.left, srcH = src.bottom - src.top;
    const int halign = Align(theme, p, L"HAlign"), valign = Align(theme, p, L"VAlign");
    int left = rect.left, top = rect.top;
    if (halign == 1)
        left += dstW / 2 - srcW / 2;
    else if (halign == 2)
        left += dstW - srcW;
    if (valign == 1)
        top += dstH / 2 - srcH / 2;
    else if (valign == 2)
        top += dstH - srcH;
    StretchBlt(t, left, top, srcW, srcH, *b, src.left, src.top, srcW, srcH, transparency, color);
}
} // namespace

std::vector<int> ThemeStretchMap(int dstLength, int srcLength, bool firstWins)
{
    // calc_1d_stretch_params with stretch_row / shrink_row (STRETCH_DELETESCANS)
    std::vector<int> map(static_cast<size_t>(std::max(dstLength, 0)), 0);
    if (dstLength <= 0 || srcLength <= 0)
        return map;
    const int dy = dstLength, dx = srcLength;
    if (dx > dy) // shrinking: each source pixel steps the error; the destination advances on err > 0
    {
        int err = 3 * dy - 2 * dx, d = 0;
        std::vector<bool> written(map.size(), false);
        for (int s = 0; s < dx && d < dy; s++)
        {
            if (!firstWins || !written[static_cast<size_t>(d)])
            {
                map[static_cast<size_t>(d)] = s;
                written[static_cast<size_t>(d)] = true;
            }
            if (err > 0)
            {
                d++;
                err += 2 * dy - 2 * dx;
            }
            else
                err += 2 * dy;
        }
    }
    else // stretching: each destination pixel steps the error; the source advances on err > 0
    {
        int err = 3 * dx - 2 * dy, s = 0;
        for (int d = 0; d < dy; d++)
        {
            map[static_cast<size_t>(d)] = std::min(s, dx - 1);
            if (err > 0)
            {
                s++;
                err += 2 * dx - 2 * dy;
            }
            else
                err += 2 * dx;
        }
    }
    return map;
}

std::uint32_t ThemeBlendArgb(std::uint32_t dst, std::uint32_t src)
{
    const std::uint32_t alpha = src >> 24;
    auto channel = [&](int shift) {
        const std::uint32_t s = (src >> shift) & 0xFF, d = (dst >> shift) & 0xFF;
        return ((s + (d * (255 - alpha) + 127) / 255) & 0xFF) << shift;
    };
    return channel(0) | channel(8) | channel(16) | channel(24);
}

bool ThemeBitmapFromBmp(const unsigned char* data, std::size_t size, ThemeBitmap& out)
{
    out = ThemeBitmap{};
    std::size_t header = 0, bitsOffset = 0;
    if (size >= 14 && data[0] == 'B' && data[1] == 'M') // a file: BITMAPFILEHEADER first
    {
        header = 14;
        bitsOffset = Read32(data + 10);
    }
    if (size < header + 40)
        return false;
    const unsigned char* h = data + header;
    const std::uint32_t headerSize = Read32(h);
    const int width = static_cast<int>(Read32(h + 4));
    const int rawHeight = static_cast<int>(Read32(h + 8));
    const int bpp = Read16(h + 14);
    const std::uint32_t compression = Read32(h + 16);
    if (width <= 0 || rawHeight == 0 || (bpp != 24 && bpp != 32) || (compression != 0 && compression != 3))
        return false;
    if (bitsOffset == 0) // a resource: the bits follow the header (and BI_BITFIELDS' masks after a short one)
        bitsOffset = headerSize + (compression == 3 && headerSize == 40 ? 12 : 0);
    const int height = rawHeight < 0 ? -rawHeight : rawHeight;
    const std::size_t stride = ((static_cast<std::size_t>(width) * bpp + 31) / 32) * 4;
    const std::size_t base = bitsOffset; // from the file's start, or from the resource's header
    if (base + stride * height > size)
        return false;
    out.width = width;
    out.height = height;
    out.pixels.resize(static_cast<size_t>(width) * height);
    for (int y = 0; y < height; y++)
    {
        const int row = rawHeight > 0 ? height - 1 - y : y; // bottom-up unless the height is negative
        const unsigned char* p = data + base + stride * row;
        for (int x = 0; x < width; x++)
        {
            const unsigned char* q = p + static_cast<size_t>(x) * (bpp / 8);
            const std::uint32_t a = bpp == 32 ? q[3] : 0xFF;
            out.pixels[static_cast<size_t>(y) * width + x] = a << 24 | static_cast<std::uint32_t>(q[2]) << 16 |
                                                             static_cast<std::uint32_t>(q[1]) << 8 | q[0];
        }
    }
    // prepare_alpha: the default transparent colour; for 32 bits, alpha when any pixel's is not 0xFF
    // (searched in the bitmap's own row order), premultiplied as AlphaBlend wants it. Wine's
    // LoadImage hands uxtheme a BI_RGB section for the styles' standard-mask bitfield bitmaps.
    const auto isDefault = [](std::uint32_t px) { return (px & 0xFFFFFF) == DefaultTransparentColor; };
    if (bpp == 24)
    {
        out.hasDefaultTransparent = std::any_of(out.pixels.begin(), out.pixels.end(), isDefault);
        return true;
    }
    for (int i = 0; i < height && !out.hasAlpha; i++)
    {
        const int y = rawHeight > 0 ? height - 1 - i : i;
        for (int x = 0; x < width; x++)
        {
            const std::uint32_t px = out.pixels[static_cast<size_t>(y) * width + x];
            if ((px >> 24) != 0xFF)
            {
                out.hasAlpha = true;
                break;
            }
            if (isDefault(px))
                out.hasDefaultTransparent = true;
        }
    }
    if (out.hasAlpha)
        for (std::uint32_t& px : out.pixels)
        {
            const std::uint32_t a = (px >> 24) + 1;
            const std::uint32_t r = (((px >> 16) & 0xFF) * a) >> 8, g = (((px >> 8) & 0xFF) * a) >> 8,
                                b = ((px & 0xFF) * a) >> 8;
            px = (px & 0xFF000000u) | r << 16 | g << 8 | b;
        }
    return true;
}

void ThemeData::LoadIni(const std::wstring& text)
{
    // MSSTYLES_ParseThemeIni's shape: [Section] lines, then Name = Value; ';' starts a comment
    std::map<std::wstring, std::wstring>* section = nullptr;
    size_t pos = 0;
    while (pos < text.size())
    {
        size_t end = text.find_first_of(L"\r\n", pos);
        if (end == std::wstring::npos)
            end = text.size();
        std::wstring line = Trim(text.substr(pos, end - pos));
        pos = end + 1;
        if (line.empty() || line[0] == L';')
            continue;
        if (line[0] == L'[')
        {
            const size_t close = line.find(L']');
            section = &sections_[Lower(Trim(line.substr(1, close == std::wstring::npos ? std::wstring::npos : close - 1)))];
            continue;
        }
        const size_t eq = line.find(L'=');
        if (section == nullptr || eq == std::wstring::npos)
            continue;
        std::wstring value = line.substr(eq + 1);
        const size_t comment = value.find(L';');
        if (comment != std::wstring::npos)
            value.erase(comment);
        (*section)[Lower(Trim(line.substr(0, eq)))] = Trim(value);
    }
}

void ThemeData::AddBitmap(const std::wstring& name, ThemeBitmap bitmap)
{
    bitmaps_[Lower(name)] = std::make_shared<ThemeBitmap>(std::move(bitmap));
}

const std::wstring* ThemeData::Find(const std::wstring& cls, const std::wstring& part, const std::wstring& state,
                                    const std::wstring& property) const
{
    const std::wstring key = Lower(property);
    auto lookup = [&](const std::wstring& name) -> const std::wstring* {
        const auto s = sections_.find(Lower(name));
        if (s == sections_.end())
            return nullptr;
        const auto v = s->second.find(key);
        return v != s->second.end() ? &v->second : nullptr;
    };
    if (!part.empty() && !state.empty())
        if (const std::wstring* v = lookup(cls + L"." + part + L"(" + state + L")"))
            return v;
    if (!part.empty())
        if (const std::wstring* v = lookup(cls + L"." + part))
            return v;
    return lookup(cls);
}

bool ThemeData::Ints(const std::wstring& cls, const std::wstring& part, const std::wstring& state,
                     const std::wstring& property, std::vector<int>& values) const
{
    const std::wstring* v = Find(cls, part, state, property);
    if (v == nullptr)
        return false;
    values.clear();
    // MSSTYLES_GetNextInteger: any run of digits, a '-' before it negates
    size_t i = 0;
    while (i < v->size())
    {
        while (i < v->size() && !((*v)[i] >= L'0' && (*v)[i] <= L'9') && (*v)[i] != L'-')
            i++;
        if (i >= v->size())
            break;
        bool negative = false;
        if ((*v)[i] == L'-')
        {
            negative = true;
            i++;
        }
        long total = 0;
        while (i < v->size() && (*v)[i] >= L'0' && (*v)[i] <= L'9')
            total = total * 10 + ((*v)[i++] - L'0');
        values.push_back(static_cast<int>(negative ? -total : total));
    }
    return !values.empty();
}

bool ThemeData::Int(const std::wstring& cls, const std::wstring& part, const std::wstring& state,
                    const std::wstring& property, int& value) const
{
    std::vector<int> v;
    if (!Ints(cls, part, state, property, v))
        return false;
    value = v[0];
    return true;
}

bool ThemeData::Bool(const std::wstring& cls, const std::wstring& part, const std::wstring& state,
                     const std::wstring& property, bool& value) const
{
    const std::wstring* v = Find(cls, part, state, property);
    if (v == nullptr)
        return false;
    value = Lower(*v) == L"true";
    return true;
}

bool ThemeData::Color(const std::wstring& cls, const std::wstring& part, const std::wstring& state,
                      const std::wstring& property, std::uint32_t& value) const
{
    std::vector<int> v;
    if (!Ints(cls, part, state, property, v) || v.size() < 3)
        return false;
    value = static_cast<std::uint32_t>(v[0] & 0xFF) << 16 | static_cast<std::uint32_t>(v[1] & 0xFF) << 8 |
            static_cast<std::uint32_t>(v[2] & 0xFF);
    return true;
}

const ThemeBitmap* ThemeData::Bitmap(const std::wstring& name) const
{
    const auto b = bitmaps_.find(Lower(name));
    return b != bitmaps_.end() ? b->second.get() : nullptr;
}

bool ThemeDrawBackground(ThemeCanvas& canvas, const ThemeData& theme, const ThemePart& part, const ThemeRect& rect,
                         const ThemeRect* clip)
{
    Target t{canvas, {0, 0, canvas.width, canvas.height}};
    if (clip != nullptr)
        t.clip = {std::max(t.clip.left, clip->left), std::max(t.clip.top, clip->top),
                  std::min(t.clip.right, clip->right), std::min(t.clip.bottom, clip->bottom)};
    ThemeRect drawn = rect;
    bool done;
    switch (BackgroundType(theme, part))
    {
    case BgType::None:
        return true;
    case BgType::ImageFile:
        done = DrawImageBackground(t, theme, part, drawn);
        break;
    default:
        done = DrawBorderBackground(t, theme, part, rect);
        break;
    }
    if (done)
        DrawGlyph(t, theme, part, drawn);
    return done;
}

bool ThemePartSize(const ThemeData& theme, const ThemePart& part, int& width, int& height)
{
    // get_image_part_size, TS_DRAW, no rectangle: the selected image's cell (no DPI scaling at the
    // image's own DPI)
    if (BackgroundType(theme, part) != BgType::ImageFile)
        return false;
    const ThemeBitmap* b = SelectImage(theme, part, false, 0, 0);
    if (b == nullptr)
        return false;
    const ThemeRect cell = ImageCell(theme, part, *b);
    width = cell.right - cell.left;
    height = cell.bottom - cell.top;
    return true;
}

bool ThemePartMargins(const ThemeData& theme, const ThemePart& part, const wchar_t* property, int& left, int& right,
                      int& top, int& bottom)
{
    Margins m;
    if (!ThemeMargins(theme, part, property, m))
        return false;
    left = m.left;
    right = m.right;
    top = m.top;
    bottom = m.bottom;
    return true;
}

ThemeRect ThemeContentRect(const ThemeData& theme, const ThemePart& part, const ThemeRect& rect)
{
    Margins m;
    if (ThemeMargins(theme, part, L"ContentMargins", m))
        return {rect.left + m.left, rect.top + m.top, rect.right - m.right, rect.bottom - m.bottom};
    const BgType type = BackgroundType(theme, part);
    if (type == BgType::BorderFill)
    {
        int borderSize = 1;
        theme.Int(part.cls, part.part, part.state, L"BorderSize", borderSize);
        return {rect.left + borderSize, rect.top + borderSize, rect.right - borderSize, rect.bottom - borderSize};
    }
    if (type == BgType::ImageFile && ThemeMargins(theme, part, L"SizingMargins", m))
        return {rect.left + m.left, rect.top + m.top, rect.right - m.right, rect.bottom - m.bottom};
    return rect;
}
