// SPDX-FileCopyrightText: 2003 Kevin Koltzau
// SPDX-FileCopyrightText: 2021 Zhiyi Zhang for CodeWeavers
// SPDX-FileCopyrightText: Wine Project Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once

// A visual style's images drawn as Wine's uxtheme draws them, toolkit-neutral: the theme's
// properties (the .ini of an msstyles file: [Class.Part(State)] sections, looked up state, then
// part, then class), its bitmaps (premultiplied when they carry alpha), and DrawThemeBackground for
// image and border-fill backgrounds with their glyphs - the nine-grid of the sizing margins,
// stretched or tiled, blended (AlphaBlend), colour-keyed (TransparentBlt) or copied (StretchBlt in
// HALFTONE mode), with the DIB engine's own stretching and rounding. Ported from Wine 11
// (dlls/uxtheme/draw.c and msstyles.c, dlls/win32u/dibdrv), whose light theme Sally draws its
// controls with where the platform has no visual style of its own.

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

// A theme bitmap: top-down 0xAARRGGBB pixels, premultiplied when 'hasAlpha'
struct ThemeBitmap
{
    int width = 0;
    int height = 0;
    std::vector<std::uint32_t> pixels;
    bool hasAlpha = false;              // some alpha is not 0xFF (prepare_alpha)
    bool hasDefaultTransparent = false; // holds the default transparent colour, magenta
};

// A bitmap from a .bmp file or a bitmap resource (BITMAPINFOHEADER and on); 24 and 32 bits per pixel
bool ThemeBitmapFromBmp(const unsigned char* data, std::size_t size, ThemeBitmap& out);

// The pixels drawn on: top-down 0xAARRGGBB, 'stride' pixels per row
struct ThemeCanvas
{
    std::uint32_t* pixels = nullptr;
    int width = 0;
    int height = 0;
    int stride = 0;
};

struct ThemeRect
{
    int left = 0, top = 0, right = 0, bottom = 0;
};

// A visual style: its properties and the bitmaps they name
class ThemeData
{
public:
    // The style's .ini text (the msstyles' TEXTFILE resource, as UTF-16 or UTF-8)
    void LoadIni(const std::wstring& text);
    // A bitmap the properties name ("blue_button.bmp"); names compare without case
    void AddBitmap(const std::wstring& name, ThemeBitmap bitmap);

    // A property of a part in a state (MSSTYLES_FindProperty): [Class.Part(State)], then
    // [Class.Part], then [Class]; 'part' and 'state' empty for less. nullptr when none.
    const std::wstring* Find(const std::wstring& cls, const std::wstring& part, const std::wstring& state,
                             const std::wstring& property) const;
    bool Int(const std::wstring& cls, const std::wstring& part, const std::wstring& state, const std::wstring& property,
             int& value) const;
    bool Ints(const std::wstring& cls, const std::wstring& part, const std::wstring& state,
              const std::wstring& property, std::vector<int>& values) const;
    bool Bool(const std::wstring& cls, const std::wstring& part, const std::wstring& state,
              const std::wstring& property, bool& value) const;
    // a colour "R G B" as 0x00RRGGBB
    bool Color(const std::wstring& cls, const std::wstring& part, const std::wstring& state,
               const std::wstring& property, std::uint32_t& value) const;
    const ThemeBitmap* Bitmap(const std::wstring& name) const;

    int Dpi() const { return dpi_; }
    void SetDpi(int dpi) { dpi_ = dpi; }

private:
    std::map<std::wstring, std::map<std::wstring, std::wstring>> sections_; // lower-cased names
    std::map<std::wstring, std::shared_ptr<ThemeBitmap>> bitmaps_;          // lower-cased names
    int dpi_ = 96;
};

// Which part is drawn: the class, the part and state names of the .ini, and the state's number
// (the image a multi-image bitmap shows: imagenum = clamp(state, 1, ImageCount) - 1)
struct ThemePart
{
    std::wstring cls;
    std::wstring part;
    std::wstring state; // empty: the part's own section
    int stateId = 1;
};

// DrawThemeBackground: the part's background in 'rect' (an image file or a border and fill), then
// its glyph; 'clip' limits what is touched (DTBG_CLIPRECT; the canvas bounds always do). False
// when the part has nothing to draw with.
bool ThemeDrawBackground(ThemeCanvas& canvas, const ThemeData& theme, const ThemePart& part, const ThemeRect& rect,
                         const ThemeRect* clip = nullptr);

// GetThemePartSize(TS_DRAW) without a rectangle: the image's cell at the theme's DPI (an image
// background), false otherwise
bool ThemePartSize(const ThemeData& theme, const ThemePart& part, int& width, int& height);

// GetThemeMargins: a margins property ("SizingMargins", "ContentMargins") as left, right, top,
// bottom; false when the part has none
bool ThemePartMargins(const ThemeData& theme, const ThemePart& part, const wchar_t* property, int& left, int& right,
                      int& top, int& bottom);

// GetThemeBackgroundContentRect: 'rect' less the part's content margins (image backgrounds) or its
// border (border-fill backgrounds)
ThemeRect ThemeContentRect(const ThemeData& theme, const ThemePart& part, const ThemeRect& rect);

// The DIB engine's pieces, for painters that compose with them

// COLORONCOLOR stretching (STRETCH_DELETESCANS) along one axis: the source index each of
// 'dstLength' destination pixels takes from 'srcLength' source pixels. 'firstWins': where several
// source pixels fall on one destination pixel, the first one stays (rows) rather than the last
// (columns).
std::vector<int> ThemeStretchMap(int dstLength, int srcLength, bool firstWins);

// blend_argb: a premultiplied source over the destination
std::uint32_t ThemeBlendArgb(std::uint32_t dst, std::uint32_t src);
