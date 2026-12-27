// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "../viewer_desktop.h"
#include "../lang/lang.rh"
#include "../pictview.rh2"

namespace pictview
{

BOOL CreateGrayscaleAndMaskBitmaps(CSalamanderGUIAbstract*, HBITMAP source, COLORREF transparent, HBITMAP& gray, HBITMAP& mask)
{
    return SalPosixGrayscaleAndMaskBitmaps(source, transparent, gray, mask);
}

bool ClipboardContainsImage()
{
    int cx = 0, cy = 0;
    return SalPosixClipboardPictureSize(cx, cy);
}

ClipboardImageResult ReadImageFromClipboard(HWND)
{
    ClipboardImageResult result;
    int cx = 0, cy = 0;
    if (!SalPosixClipboardPictureSize(cx, cy))
    {
        result.ErrorText = ViewerText(IDS_PV_CLIPBOARD_IMAGE_DATA_IS_UNAVAILABLE);
        return result;
    }
    if (!AllocateBgraSurface(static_cast<uint32_t>(cx), static_cast<uint32_t>(cy), result.Surface, result.ErrorText))
        return result;
    if (!SalPosixReadClipboardPicture(result.Surface.Pixels.data(), static_cast<int>(result.Surface.Stride), cx, cy))
    {
        result.Surface = ImageSurface();
        result.ErrorText = ViewerText(IDS_PV_CLIPBOARD_IMAGE_DATA_IS_INCOMPLETE);
        return result;
    }
    result.Success = true;
    return result;
}

bool WriteImageToClipboard(HWND, const ImageSurface& surface, std::wstring& errorText)
{
    if (SalPosixWriteClipboardPicture(surface.Pixels.data(), static_cast<int>(surface.Stride), static_cast<int>(surface.Width),
                                      static_cast<int>(surface.Height)))
        return true;
    errorText = ViewerText(IDS_PV_UNABLE_TO_COPY_IMAGE_DATA);
    return false;
}

namespace
{
CaptureImageResult Captured(HWND owner, int area, bool cursor, UINT failure)
{
    CaptureImageResult result;
    const COLORREF outside = GetViewerPreferences().TransparentColor;
    const bool taken = SalPosixCaptureScreen(owner, area, cursor, [&](const void* pixels, int stride, int cx, int cy) {
        if (!AllocateBgraSurface(static_cast<uint32_t>(cx), static_cast<uint32_t>(cy), result.Surface, result.ErrorText,
                                 ViewerText(IDS_PV_SCREEN_CAPTURE)))
            return;
        for (int y = 0; y < cy; ++y)
        {
            const uint8_t* from = static_cast<const uint8_t*>(pixels) + static_cast<size_t>(y) * static_cast<size_t>(stride);
            uint8_t* to = result.Surface.Pixels.data() + static_cast<size_t>(y) * result.Surface.Stride;
            for (int x = 0; x < cx; ++x, from += 4, to += 4)
            {
                const bool inside = area == 5 || from[3] != 0;
                to[0] = inside ? from[0] : GetBValue(outside);
                to[1] = inside ? from[1] : GetGValue(outside);
                to[2] = inside ? from[2] : GetRValue(outside);
                to[3] = 255;
            }
        }
        result.Success = true;
    });
    if (!taken || !result.Success)
    {
        result.Success = false;
        if (result.ErrorText.empty())
            result.ErrorText = ViewerText(failure);
    }
    return result;
}
}

CaptureImageResult CaptureScreenScopeSurface(ViewerCaptureScope scope, bool includeCursor)
{
    int area = 0;
    switch (scope)
    {
    case ViewerCaptureScope::Application: area = 1; break;
    case ViewerCaptureScope::Window: area = 2; break;
    case ViewerCaptureScope::ClientArea: area = 3; break;
    case ViewerCaptureScope::VirtualScreen: area = 4; break;
    case ViewerCaptureScope::Desktop: break;
    }
    return Captured(nullptr, area, includeCursor, IDS_PV_UNABLE_TO_CAPTURE_THE_SCREEN);
}

CaptureImageResult CaptureWindowSurface(HWND hwnd) { return Captured(hwnd, 5, false, IDS_PV_UNABLE_TO_CAPTURE_THE_FALLBACK); }

HRESULT ChooseImageFromRecentDirectory(HWND owner, const std::wstring& directory, std::wstring& selectedPath)
{
    std::wstring filter = ViewerText(IDS_PV_IMAGE_FILES);
    filter.push_back(L'\0');
    filter += OpenImagePatterns;
    if (const std::wstring extra = GetAdditionalOpenMasks(); !extra.empty())
        filter += L";" + extra;
    filter.push_back(L'\0');
    filter += ViewerText(IDS_PV_ALL_FILES);
    filter.push_back(L'\0');
    filter += L"*.*";
    filter.push_back(L'\0');

    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter.c_str();
    ofn.nFilterIndex = 1;
    ofn.lpstrInitialDir = directory.c_str();
    ofn.lpstrTitle = ViewerText(IDS_PV_OPEN_IMAGE);
    ofn.Flags = OFN_EXPLORER | OFN_HIDEREADONLY | OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    std::wstring chosen;
    if (!RunFileNameDialog(ofn, false, chosen))
        return HRESULT_FROM_WIN32(ERROR_CANCELLED);
    selectedPath = std::move(chosen);
    return S_OK;
}

std::wstring DesktopWallpaperFile()
{
    const std::wstring folder = SalPosixWallpaperFolder();
    return folder.empty() ? folder : folder + L"/PictView_Wallpaper.bmp";
}

WallpaperOutcome SetDesktopWallpaper(ViewerWallpaperMode mode, const std::function<bool(const std::wstring&)>& save)
{
    int operation = 0;
    switch (mode)
    {
    case ViewerWallpaperMode::Center: break;
    case ViewerWallpaperMode::Tile: operation = 1; break;
    case ViewerWallpaperMode::Stretch: operation = 2; break;
    case ViewerWallpaperMode::Restore: operation = 3; break;
    case ViewerWallpaperMode::None: operation = 4; break;
    }
    const std::wstring file = DesktopWallpaperFile();
    if (file.empty())
        return WallpaperOutcome::NoFile;
    if (operation < 3 && !save(file))
        return WallpaperOutcome::NotSaved;
    return SalPosixWallpaper(operation, file.c_str()) ? WallpaperOutcome::Applied : WallpaperOutcome::NotApplied;
}

ViewerThreadApartment::ViewerThreadApartment() = default;
ViewerThreadApartment::~ViewerThreadApartment() = default;

}
