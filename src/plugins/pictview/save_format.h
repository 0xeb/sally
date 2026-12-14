// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "engine/wic_engine.h"
#include <string_view>

namespace pictview
{
    inline ImageSaveFormat ResolveImageSaveFormat(std::wstring_view path, ImageSaveFormat fallback)
    {
        if (path.size() >= 2 && path.front() == L'"' && path.back() == L'"')
            path = path.substr(1, path.size() - 2);
        const auto dot = path.find_last_of(L'.'), slash = path.find_last_of(L"\\/");
        if (dot == std::wstring_view::npos || (slash != std::wstring_view::npos && dot <= slash))
            return fallback;
        const auto extension = path.substr(dot);
        const auto equals = [&](std::wstring_view expected)
        {
            if (extension.size() != expected.size())
                return false;
            for (size_t i = 0; i < extension.size(); ++i)
            {
                auto letter = extension[i];
                if (letter >= L'A' && letter <= L'Z')
                    letter += L'a' - L'A';
                if (letter != expected[i])
                    return false;
            }
            return true;
        };
        if (equals(L".jpg") || equals(L".jpeg"))
            return ImageSaveFormat::Jpeg;
        if (equals(L".bmp") || equals(L".dib"))
            return ImageSaveFormat::Bmp;
        if (equals(L".tif") || equals(L".tiff"))
            return ImageSaveFormat::Tiff;
        if (equals(L".gif"))
            return ImageSaveFormat::Gif;
        if (equals(L".png"))
            return ImageSaveFormat::Png;
        return fallback;
    }
} // namespace pictview
