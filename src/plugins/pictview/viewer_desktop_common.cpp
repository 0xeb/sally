// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "viewer_desktop.h"
#include "lang/lang.rh"
#include "pictview.rh2"

#include <algorithm>
#include <cderr.h>
#include <commdlg.h>
#include <limits>
#include <new>
#include <sstream>
#include <vector>

namespace pictview
{

std::wstring LastWin32ErrorText(const wchar_t* action, DWORD error)
{
    std::wostringstream text;
    text << action << L" (Win32 error " << error << L")";
    return text.str();
}

void ForceOpaqueAlpha(ImageSurface& surface)
{
    for (uint32_t y = 0; y < surface.Height; ++y)
    {
        uint8_t* row = surface.Pixels.data() + static_cast<size_t>(y) * surface.Stride;
        for (uint32_t x = 0; x < surface.Width; ++x)
            row[static_cast<size_t>(x) * 4u + 3] = 255;
    }
}

bool AllocateBgraSurface(uint32_t width,
                         uint32_t height,
                         ImageSurface& surface,
                         std::wstring& errorText,
                         const wchar_t* imageKind)
{
    if (imageKind == nullptr)
        imageKind = ViewerText(IDS_PV_CLIPBOARD_IMAGE);
    if (width == 0 || height == 0)
    {
        errorText = std::wstring(imageKind) + L" dimensions are invalid.";
        return false;
    }

    const uint64_t stride = static_cast<uint64_t>(width) * 4ull;
    const uint64_t bytes = stride * height;
    if (stride > (std::numeric_limits<uint32_t>::max)() ||
        bytes > (std::numeric_limits<size_t>::max)())
    {
        errorText = std::wstring(imageKind) + L" is too large.";
        return false;
    }

    ImageSurface next;
    next.Width = width;
    next.Height = height;
    next.Stride = static_cast<uint32_t>(stride);
    next.Format = ImageSurfaceFormat::Bgra32;
    try
    {
        next.Pixels.resize(static_cast<size_t>(bytes));
    }
    catch (const std::bad_alloc&)
    {
        errorText = FormatViewerText(IDS_PV_ALLOCATE_PIXELS_FAILED, imageKind);
        return false;
    }

    surface = std::move(next);
    return true;
}

bool RunFileNameDialog(OPENFILENAMEW& ofn, bool save, std::wstring& fileName)
{
    constexpr size_t initialCapacity = 1024;
    size_t capacity = (std::max)(fileName.size() + 1, initialCapacity);
    for (;;)
    {
        std::vector<wchar_t> buffer(capacity, L'\0');
        std::copy(fileName.begin(), fileName.end(), buffer.begin());
        ofn.lpstrFile = buffer.data();
        ofn.nMaxFile = static_cast<DWORD>(capacity);
        const BOOL chosen = save ? GetSaveFileNameW(&ofn) : GetOpenFileNameW(&ofn);
        ofn.lpstrFile = nullptr;
        ofn.nMaxFile = 0;
        if (chosen)
        {
            fileName.assign(buffer.data());
            return true;
        }
        if (CommDlgExtendedError() != FNERR_BUFFERTOOSMALL)
            return false;

        const size_t required = *reinterpret_cast<const WORD*>(buffer.data());
        const size_t next = (std::max)(capacity * 2, required + 1);
        if (next > (std::numeric_limits<DWORD>::max)())
            return false;
        capacity = next;
    }
}

}
