// SPDX-FileCopyrightText: 2003 Kevin Koltzau
// SPDX-FileCopyrightText: 2021 Zhiyi Zhang for CodeWeavers
// SPDX-FileCopyrightText: Wine Project Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: LGPL-2.1-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

struct ThemeBitmap
{
    int width = 0;
    int height = 0;
    std::vector<std::uint32_t> pixels;
    bool hasAlpha = false;
    bool hasDefaultTransparent = false;
};

bool ThemeBitmapFromBmp(const unsigned char* data, std::size_t size, ThemeBitmap& out);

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

class ThemeData
{
public:
    void LoadIni(const std::wstring& text);
    void AddBitmap(const std::wstring& name, ThemeBitmap bitmap);

    const std::wstring* Find(const std::wstring& cls, const std::wstring& part, const std::wstring& state,
                             const std::wstring& property) const;
    bool Int(const std::wstring& cls, const std::wstring& part, const std::wstring& state, const std::wstring& property,
             int& value) const;
    bool Ints(const std::wstring& cls, const std::wstring& part, const std::wstring& state,
              const std::wstring& property, std::vector<int>& values) const;
    bool Bool(const std::wstring& cls, const std::wstring& part, const std::wstring& state,
              const std::wstring& property, bool& value) const;
    bool Color(const std::wstring& cls, const std::wstring& part, const std::wstring& state,
               const std::wstring& property, std::uint32_t& value) const;
    const ThemeBitmap* Bitmap(const std::wstring& name) const;

    int Dpi() const { return dpi_; }
    void SetDpi(int dpi) { dpi_ = dpi; }

private:
    std::map<std::wstring, std::map<std::wstring, std::wstring>> sections_;
    std::map<std::wstring, std::shared_ptr<ThemeBitmap>> bitmaps_;
    int dpi_ = 96;
};

struct ThemePart
{
    std::wstring cls;
    std::wstring part;
    std::wstring state;
    int stateId = 1;
};

bool ThemeDrawBackground(ThemeCanvas& canvas, const ThemeData& theme, const ThemePart& part, const ThemeRect& rect,
                         const ThemeRect* clip = nullptr);

bool ThemePartSize(const ThemeData& theme, const ThemePart& part, int& width, int& height);

bool ThemePartMargins(const ThemeData& theme, const ThemePart& part, const wchar_t* property, int& left, int& right,
                      int& top, int& bottom);

ThemeRect ThemeContentRect(const ThemeData& theme, const ThemePart& part, const ThemeRect& rect);

std::vector<int> ThemeStretchMap(int dstLength, int srcLength, bool firstWins);

std::uint32_t ThemeBlendArgb(std::uint32_t dst, std::uint32_t src);
