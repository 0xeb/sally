// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"

#include "plugins.h"
#include "fileswnd.h"
#include "thumbnl.h"
#include "cfgdlg.h"

//******************************************************************************
//
// CSalamanderThumbnailMaker
//

// convert our held thumbnail to DDB and save its data to CThumbnailData
BOOL CSalamanderThumbnailMaker::RenderToThumbnailData(CThumbnailData* data)
{
    // create DDB and have it initialized with thumbnail RGB data
    HDC hDC = HANDLES(GetDC(NULL));
    BITMAPINFO srcBI;
    memset(&srcBI, 0, sizeof(BITMAPINFO));
    srcBI.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    srcBI.bmiHeader.biWidth = Core.Width();
    srcBI.bmiHeader.biHeight = -Core.Height(); // we have top-down representation
    srcBI.bmiHeader.biPlanes = 1;
    srcBI.bmiHeader.biBitCount = 32;
    srcBI.bmiHeader.biCompression = BI_RGB;
    HBITMAP hBmp = HANDLES(CreateDIBitmap(hDC, &srcBI.bmiHeader, CBM_INIT,
                                          Core.Pixels(), &srcBI, DIB_RGB_COLORS));
    HANDLES(ReleaseDC(NULL, hDC));

    if (hBmp == NULL)
    {
        TRACE_E("Error creating bitmap!");
        return FALSE;
    }

    // get "geometry" of just created bitmap
    BITMAP bitmap;
    if (GetObject(hBmp, sizeof(BITMAP), &bitmap) == NULL)
    {
        TRACE_E("GetObject failed!");
        HANDLES(DeleteObject(hBmp));
        return FALSE;
    }

    // allocate buffer for raw bitmap data
    // destruction will occur in CIconCache::Destroy() or a few lines below
    // in case of refresh

    DWORD rawSize = bitmap.bmWidthBytes * bitmap.bmPlanes * bitmap.bmHeight;

    DWORD* bits = (DWORD*)malloc(rawSize);
    if (bits == NULL)
    {
        TRACE_E(LOW_MEMORY);
        HANDLES(DeleteObject(hBmp));
        return FALSE;
    }

    // extract raw data to allocated array
    if (GetBitmapBits(hBmp, rawSize, bits) == NULL)
    {
        TRACE_E("GetBitmapBits failed!");
        free(bits);
        HANDLES(DeleteObject(hBmp));
        return FALSE;
    }

    // discard bitmap
    HANDLES(DeleteObject(hBmp));

    // if we already hold some data, we must free it for new data
    if (data->Bits != NULL)
        free(data->Bits);

    // save result
    data->Width = (WORD)bitmap.bmWidth;
    data->Height = (WORD)bitmap.bmHeight;
    data->Planes = bitmap.bmPlanes;
    data->BitsPerPixel = bitmap.bmBitsPixel;
    data->Bits = bits;

    return TRUE;
}

void CSalamanderThumbnailMaker::HandleIncompleteImages()
{
    Core.HandleIncompleteImages(Window->ICStopWork != FALSE);
}

BOOL CSalamanderThumbnailMaker::GetCancelProcessing()
{
    return Core.GetCancelProcessing(Window->ICStopWork != FALSE);
}

BOOL CSalamanderThumbnailMaker::ProcessBuffer(void* buffer, int rowsCount)
{
    return Core.ProcessBuffer(buffer, rowsCount, Window->ICStopWork != FALSE);
}
