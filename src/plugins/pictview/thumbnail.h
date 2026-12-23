// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cstdint>

#include "spl_thum.h"

namespace pictview
{

struct ThumbnailLoadOptions
{
    bool IgnoreEmbeddedThumbnails = false;
    bool ApplyExifOrientation = true;
    uint32_t MaxSourceMegapixels = 90;
    COLORREF Background = RGB(255, 255, 255);
};

DWORD BlendThumbnailPixel(const unsigned char* bgra, COLORREF background);
bool ThumbnailIsOnlyPreview(bool fromFullFrame, uint32_t thumbWidth, uint32_t thumbHeight, uint32_t boxWidth,
                            uint32_t boxHeight, uint32_t imageWidth, uint32_t imageHeight);

BOOL LoadThumbnailFromPath(const wchar_t* path, int thumbWidth, int thumbHeight,
                           CSalamanderThumbnailMakerAbstract* thumbMaker,
                           BOOL fastThumbnail);
BOOL LoadThumbnailFromPath(const wchar_t* path, int thumbWidth, int thumbHeight,
                           CSalamanderThumbnailMakerAbstract* thumbMaker,
                           BOOL fastThumbnail,
                           const ThumbnailLoadOptions& options);

}
