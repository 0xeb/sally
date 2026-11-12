// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/PanelTextPainter.h"

inline BOOL FileCompFillRect(HDC hdc, const RECT* rect)
{
    // FileComp uses empty ExtTextOut calls as background fills. Keep that
    // behavior, but route through the shared clipped text policy.
    return sally::ui::DrawPanelTextW(hdc, 0, 0, ETO_OPAQUE, rect, L"", 0, NULL);
}

class FileCompPaintBuffer
{
    HDC Destination;
    HDC Memory = nullptr;
    HBITMAP Bitmap = nullptr;
    HGDIOBJ Previous = nullptr;
    int Width;
    int Height;

public:
    FileCompPaintBuffer(HDC destination, int width, int height) : Destination(destination), Width(width), Height(height)
    {
        if (width <= 0 || height <= 0) return;
        Memory = CreateCompatibleDC(destination);
        if (!Memory) return;
        Bitmap = CreateCompatibleBitmap(destination, width, height);
        if (Bitmap) Previous = SelectObject(Memory, Bitmap);
        if (!Previous || Previous == HGDI_ERROR)
        {
            if (Bitmap) DeleteObject(Bitmap);
            DeleteDC(Memory);
            Bitmap = nullptr;
            Memory = nullptr;
        }
    }

    ~FileCompPaintBuffer()
    {
        if (!Memory) return;
        SelectObject(Memory, Previous);
        DeleteObject(Bitmap);
        DeleteDC(Memory);
    }

    FileCompPaintBuffer(const FileCompPaintBuffer&) = delete;
    FileCompPaintBuffer& operator=(const FileCompPaintBuffer&) = delete;

    HDC Get() const { return Memory ? Memory : Destination; }
    BOOL Present() const
    {
        return !Memory || BitBlt(Destination, 0, 0, Width, Height, Memory, 0, 0, SRCCOPY);
    }
};
