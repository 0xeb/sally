// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "viewer.h"

#include <commdlg.h>

#include <functional>
#include <memory>
#include <string>

namespace pictview
{

inline constexpr wchar_t OpenImagePatterns[] = L"*.bmp;*.dib;*.gif;*.ico;*.jpg;*.jpeg;*.jpe;*.jfif;*.png;*.tif;*.tiff;*.wdp;*.jxr;*.dds";

struct ClipboardImageResult
{
    ImageSurface Surface;
    std::wstring ErrorText;
    bool Success = false;
};

struct CaptureImageResult
{
    ImageSurface Surface;
    std::wstring ErrorText;
    bool Success = false;
};

bool RunFileNameDialog(OPENFILENAMEW& ofn, bool save, std::wstring& fileName);
std::wstring LastWin32ErrorText(const wchar_t* action, DWORD error);
void ForceOpaqueAlpha(ImageSurface& surface);
bool AllocateBgraSurface(uint32_t width,
                         uint32_t height,
                         ImageSurface& surface,
                         std::wstring& errorText,
                         const wchar_t* imageKind = nullptr);

BOOL CreateGrayscaleAndMaskBitmaps(CSalamanderGUIAbstract* gui, HBITMAP source, COLORREF transparent, HBITMAP& gray, HBITMAP& mask);

bool ClipboardContainsImage();
ClipboardImageResult ReadImageFromClipboard(HWND owner);
bool WriteImageToClipboard(HWND owner, const ImageSurface& surface, std::wstring& errorText);

CaptureImageResult CaptureScreenScopeSurface(ViewerCaptureScope scope, bool includeCursor);
CaptureImageResult CaptureWindowSurface(HWND hwnd);

HRESULT ChooseImageFromRecentDirectory(HWND owner, const std::wstring& directory, std::wstring& selectedPath);

enum class WallpaperOutcome
{
    Applied,
    SettingsUnavailable,
    NoFile,
    NotSaved,
    NotApplied,
};
std::wstring DesktopWallpaperFile();
WallpaperOutcome SetDesktopWallpaper(ViewerWallpaperMode mode, const std::function<bool(const std::wstring&)>& save);

class ViewerThreadApartment
{
public:
    ViewerThreadApartment();
    ~ViewerThreadApartment();

    ViewerThreadApartment(const ViewerThreadApartment&) = delete;
    ViewerThreadApartment& operator=(const ViewerThreadApartment&) = delete;

private:
    bool m_initialized = false;
};

}
