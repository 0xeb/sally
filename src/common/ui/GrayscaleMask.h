// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// A toolbar bitmap's grey and mask versions (the plugin SDK's CSalamanderGUI::CreateGrayscaleAndMaskBitmaps), shared by
// native Sally (toolbar_mainbar_assets.cpp, iconlist) and the Qt frontend's plugin host on Windows: moved here from
// toolbar_mainbar_assets.cpp and iconlist.h as they were (native's handle and trace macros left out), so both builds
// compile the one copy.

#ifdef _WIN32

#include <windows.h>

#include <cstdlib>
#include <cstring>

inline BYTE GetGrayscaleFromRGB(int red, int green, int blue)
{
    //  int brightness = (76*(int)red + 150*(int)green + 29*(int)blue) / 255;
    int brightness = (55 * (int)red + 183 * (int)green + 19 * (int)blue) / 255;
    //  int brightness = (40*(int)red + 175*(int)green + 60*(int)blue) / 255;
    if (brightness > 255)
        brightness = 255;
    return (BYTE)brightness;
}

namespace sally::ui
{

// Creates a new bitmap with 24-bit depth, copies the source bitmap into it and converts it to grayscale. Also prepares
// a second bitmap with a mask according to the transparent color.
inline BOOL CreateGrayscaleAndMaskBitmaps(HBITMAP hSource, COLORREF transparent, HBITMAP& hGrayscale, HBITMAP& hMask)
{
    BOOL ret = FALSE;
    VOID* lpvBits = NULL;
    VOID* lpvBitsMask = NULL;
    hGrayscale = NULL;
    hMask = NULL;
    HDC hDC = GetDC(NULL);

    // get bitmap dimensions
    BITMAPINFO bi;
    memset(&bi, 0, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biBitCount = 0; // we don't want a palette

    if (!GetDIBits(hDC, hSource, 0, 0, NULL, &bi, DIB_RGB_COLORS))
        goto exitus;

    if (bi.bmiHeader.biSizeImage == 0)
        goto exitus;

    // requested color depth is 24 bits
    bi.bmiHeader.biSizeImage = ((((bi.bmiHeader.biWidth * 24) + 31) & ~31) >> 3) * bi.bmiHeader.biHeight;
    // allocate required space
    lpvBits = malloc(bi.bmiHeader.biSizeImage);
    if (lpvBits == NULL)
        goto exitus;
    lpvBitsMask = malloc(bi.bmiHeader.biSizeImage);
    if (lpvBitsMask == NULL)
        goto exitus;

    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 24;
    bi.bmiHeader.biCompression = BI_RGB;

    // get actual data
    if (!GetDIBits(hDC, hSource, 0, bi.bmiHeader.biHeight, lpvBits, &bi, DIB_RGB_COLORS))
        goto exitus;

    // get actual data for mask
    if (!GetDIBits(hDC, hSource, 0, bi.bmiHeader.biHeight, lpvBitsMask, &bi, DIB_RGB_COLORS))
        goto exitus;

    {
        // convert to grayscale
        BYTE* rgb = (BYTE*)lpvBits;
        BYTE* rgbMask = (BYTE*)lpvBitsMask;
        for (int i = 0; i < bi.bmiHeader.biWidth * bi.bmiHeader.biHeight; i++)
        {
            BYTE r = rgb[2];
            BYTE g = rgb[1];
            BYTE b = rgb[0];
            if (transparent != RGB(r, g, b))
            {
                BYTE brightness = GetGrayscaleFromRGB(r, g, b);
                rgb[0] = rgb[1] = rgb[2] = brightness;
                rgbMask[0] = rgbMask[1] = rgbMask[2] = (BYTE)0;
            }
            else
                rgbMask[0] = rgbMask[1] = rgbMask[2] = (BYTE)255;
            rgb += 3;
            rgbMask += 3;
        }
    }

    // create new bitmap from grayscale data
    hGrayscale = CreateDIBitmap(hDC, &bi.bmiHeader, (LONG)CBM_INIT, lpvBits, &bi, DIB_RGB_COLORS);
    if (hGrayscale == NULL)
        goto exitus;

    // create new bitmap from mask data
    hMask = CreateDIBitmap(hDC, &bi.bmiHeader, (LONG)CBM_INIT, lpvBitsMask, &bi, DIB_RGB_COLORS);
    if (hMask == NULL)
    {
        DeleteObject(hGrayscale);
        hGrayscale = NULL;
        goto exitus;
    }

    ret = TRUE;
exitus:
    if (lpvBits != NULL)
        free(lpvBits);
    if (lpvBitsMask != NULL)
        free(lpvBitsMask);
    if (hDC != NULL)
        ReleaseDC(NULL, hDC);
    return ret;
}

} // namespace sally::ui

#endif
