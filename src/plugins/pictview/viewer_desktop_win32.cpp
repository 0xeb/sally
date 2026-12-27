// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <commctrl.h>

#include "viewer_desktop.h"
#include "clipboard_image_policy.h"
#include "lang/lang.rh"
#include "pictview.rh2"
#include "spl_com.h"
#include "spl_base.h"
#include "spl_gen.h"
#include "spl_gui.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <sstream>
#include <vector>

#include <d3d11.h>
#include <dxgi1_2.h>
#include <objidl.h>
#include <shobjidl.h>
#include <shlobj.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

#ifndef PW_RENDERFULLCONTENT
#define PW_RENDERFULLCONTENT 0x00000002
#endif

namespace pictview
{

BOOL CreateGrayscaleAndMaskBitmaps(CSalamanderGUIAbstract* gui, HBITMAP source, COLORREF transparent, HBITMAP& gray, HBITMAP& mask)
{
    return gui->CreateGrayscaleAndMaskBitmaps(source, transparent, gray, mask);
}

namespace
{

std::wstring HResultErrorText(const wchar_t* action, HRESULT hr)
{
    std::wostringstream text;
    text << action << L" (HRESULT 0x" << std::hex << static_cast<unsigned long>(hr) << L")";
    return text.str();
}

std::wstring JoinPathComponent(const std::wstring& directory, const wchar_t* name)
{
    if (directory.empty())
        return name != nullptr ? std::wstring(name) : std::wstring();

    std::wstring path = directory;
    const wchar_t last = path.back();
    if (last != L'\\' && last != L'/')
        path += L'\\';
    if (name != nullptr)
        path += name;
    return path;
}

bool WideEqualsIgnoreCase(const std::wstring& left, const std::wstring& right)
{
    return CompareStringOrdinal(left.c_str(),
                                static_cast<int>(left.size()),
                                right.c_str(),
                                static_cast<int>(right.size()),
                                TRUE) == CSTR_EQUAL;
}

constexpr wchar_t WallpaperRegistryKey[] = L"Control Panel\\Desktop";
constexpr wchar_t WallpaperValueName[] = L"Wallpaper";
constexpr wchar_t WallpaperStyleValueName[] = L"WallpaperStyle";
constexpr wchar_t TileWallpaperValueName[] = L"TileWallpaper";
constexpr wchar_t PrevWallpaperValueName[] = L"PictViewPrevWallpaper";
constexpr wchar_t PrevWallpaperStyleValueName[] = L"PictViewPrevWallpaperStyle";
constexpr wchar_t PrevTileWallpaperValueName[] = L"PictViewPrevTileWallpaper";
constexpr wchar_t WallpaperFileName[] = L"PictView_Wallpaper.bmp";

std::wstring ReadEnvironmentString(const wchar_t* name)
{
    if (name == nullptr || name[0] == L'\0')
        return std::wstring();

    DWORD needed = GetEnvironmentVariableW(name, nullptr, 0);
    if (needed == 0)
        return std::wstring();

    std::vector<wchar_t> buffer(needed);
    DWORD copied = GetEnvironmentVariableW(name, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (copied == 0 || copied >= buffer.size())
        return std::wstring();
    return std::wstring(buffer.data(), copied);
}

bool EnsureDirectoryExists(const std::wstring& path)
{
    if (path.empty())
        return false;

    if (CreateDirectoryW(path.c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS)
    {
        const DWORD attributes = GetFileAttributesW(path.c_str());
        return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    }
    return false;
}

struct WallpaperState
{
    std::wstring Wallpaper;
    std::wstring WallpaperStyle;
    std::wstring TileWallpaper;
};

std::wstring ReadRegistryStringValue(HKEY key, const wchar_t* name)
{
    if (key == nullptr || name == nullptr)
        return std::wstring();

    DWORD type = 0;
    DWORD bytes = 0;
    if (RegQueryValueExW(key, name, nullptr, &type, nullptr, &bytes) != ERROR_SUCCESS ||
        (type != REG_SZ && type != REG_EXPAND_SZ) || bytes == 0)
    {
        return std::wstring();
    }

    std::vector<wchar_t> buffer(bytes / sizeof(wchar_t) + 2, L'\0');
    if (RegQueryValueExW(key,
                         name,
                         nullptr,
                         &type,
                         reinterpret_cast<BYTE*>(buffer.data()),
                         &bytes) != ERROR_SUCCESS)
    {
        return std::wstring();
    }

    return std::wstring(buffer.data());
}

bool WriteRegistryStringValue(HKEY key, const wchar_t* name, const std::wstring& value)
{
    if (key == nullptr || name == nullptr)
        return false;

    const DWORD bytes = static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
    return RegSetValueExW(key,
                          name,
                          0,
                          REG_SZ,
                          reinterpret_cast<const BYTE*>(value.c_str()),
                          bytes) == ERROR_SUCCESS;
}

WallpaperState ReadWallpaperState(HKEY key, bool previous)
{
    WallpaperState state;
    state.Wallpaper = ReadRegistryStringValue(key, previous ? PrevWallpaperValueName : WallpaperValueName);
    state.WallpaperStyle = ReadRegistryStringValue(key, previous ? PrevWallpaperStyleValueName : WallpaperStyleValueName);
    state.TileWallpaper = ReadRegistryStringValue(key, previous ? PrevTileWallpaperValueName : TileWallpaperValueName);
    return state;
}

bool WriteWallpaperState(HKEY key, bool previous, const WallpaperState& state)
{
    const bool wallpaper = WriteRegistryStringValue(key, previous ? PrevWallpaperValueName : WallpaperValueName, state.Wallpaper);
    const bool style = WriteRegistryStringValue(key, previous ? PrevWallpaperStyleValueName : WallpaperStyleValueName, state.WallpaperStyle);
    const bool tile = WriteRegistryStringValue(key, previous ? PrevTileWallpaperValueName : TileWallpaperValueName, state.TileWallpaper);
    return wallpaper && style && tile;
}

bool NotifyWallpaperChanged(const std::wstring& wallpaper)
{
    std::wstring mutableWallpaper = wallpaper;
    return SystemParametersInfoW(SPI_SETDESKWALLPAPER,
                                 0,
                                 mutableWallpaper.empty() ? const_cast<wchar_t*>(L"") : mutableWallpaper.data(),
                                 SPIF_UPDATEINIFILE | SPIF_SENDCHANGE) != FALSE;
}

}

HRESULT ChooseImageFromRecentDirectory(HWND owner, const std::wstring& directory, std::wstring& selectedPath)
{
    ComPtr<IFileOpenDialog> dialog;
    HRESULT result = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog));
    if (FAILED(result)) return result;
    DWORD options = 0;
    if (FAILED(result = dialog->GetOptions(&options)) ||
        FAILED(result = dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_FILEMUSTEXIST | FOS_NOCHANGEDIR)))
        return result;
    ComPtr<IShellItem> folder;
    if (FAILED(result = SHCreateItemFromParsingName(directory.c_str(), nullptr, IID_PPV_ARGS(&folder))) ||
        FAILED(result = dialog->SetFolder(folder.Get()))) return result;
    std::wstring patterns = OpenImagePatterns;
    if (const std::wstring extra = GetAdditionalOpenMasks(); !extra.empty()) patterns += L";" + extra;
    const COMDLG_FILTERSPEC filters[] = {
        {ViewerText(IDS_PV_IMAGE_FILES), patterns.c_str()}, {ViewerText(IDS_PV_ALL_FILES), L"*.*"}};
    if (FAILED(result = dialog->SetFileTypes(static_cast<UINT>(std::size(filters)), filters)) ||
        FAILED(result = dialog->SetFileTypeIndex(1)) ||
        FAILED(result = dialog->SetTitle(ViewerText(IDS_PV_OPEN_IMAGE))) ||
        FAILED(result = dialog->Show(owner))) return result;
    ComPtr<IShellItem> chosen;
    if (FAILED(result = dialog->GetResult(&chosen))) return result;
    PWSTR path = nullptr;
    result = chosen->GetDisplayName(SIGDN_FILESYSPATH, &path);
    const std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> owned(path, CoTaskMemFree);
    if (FAILED(result)) return result;
    if (!path || !*path) return E_FAIL;
    selectedPath = path;
    return S_OK;
}

bool ClipboardContainsImage()
{
    return IsClipboardFormatAvailable(CF_DIBV5) ||
           IsClipboardFormatAvailable(CF_DIB) ||
           IsClipboardFormatAvailable(CF_BITMAP);
}

namespace
{

void DrawCurrentCursorOnCapture(HDC dc, int virtualLeft, int virtualTop)
{
    CURSORINFO cursorInfo = {};
    cursorInfo.cbSize = sizeof(cursorInfo);
    if (!GetCursorInfo(&cursorInfo) ||
        (cursorInfo.flags & CURSOR_SHOWING) == 0 ||
        cursorInfo.hCursor == nullptr)
        return;

    ICONINFO iconInfo = {};
    if (!GetIconInfo(cursorInfo.hCursor, &iconInfo))
        return;

    const int x = cursorInfo.ptScreenPos.x - virtualLeft - static_cast<int>(iconInfo.xHotspot);
    const int y = cursorInfo.ptScreenPos.y - virtualTop - static_cast<int>(iconInfo.yHotspot);
    DrawIconEx(dc, x, y, cursorInfo.hCursor, 0, 0, 0, nullptr, DI_NORMAL);

    if (iconInfo.hbmMask != nullptr)
        DeleteObject(iconInfo.hbmMask);
    if (iconInfo.hbmColor != nullptr)
        DeleteObject(iconInfo.hbmColor);
}

bool CaptureScreenToDc(HDC targetDc,
                       HDC screenDc,
                       int virtualLeft,
                       int virtualTop,
                       int virtualWidth,
                       int virtualHeight,
                       DWORD& lastError)
{
    SetLastError(ERROR_SUCCESS);
    BOOL copied = BitBlt(targetDc,
                         0,
                         0,
                         virtualWidth,
                         virtualHeight,
                         screenDc,
                         virtualLeft,
                         virtualTop,
                         SRCCOPY | CAPTUREBLT);
    if (!copied)
    {
        lastError = GetLastError();
        SetLastError(ERROR_SUCCESS);
        copied = BitBlt(targetDc,
                        0,
                        0,
                        virtualWidth,
                        virtualHeight,
                        screenDc,
                        virtualLeft,
                        virtualTop,
                        SRCCOPY);
        if (!copied)
            lastError = GetLastError();
    }

    return copied != FALSE;
}

bool CaptureVirtualScreenViaCompatibleBitmap(HDC screen,
                                             HDC memoryDc,
                                             int virtualLeft,
                                             int virtualTop,
                                             int virtualWidth,
                                             int virtualHeight,
                                             bool includeCursor,
                                             ImageSurface& surface,
                                             std::wstring& errorText)
{
    HBITMAP bitmap = CreateCompatibleBitmap(screen, virtualWidth, virtualHeight);
    if (bitmap == nullptr)
    {
        errorText = ViewerText(IDS_PV_UNABLE_TO_CREATE_A_COMPATIBLE);
        return false;
    }

    HGDIOBJ oldBitmap = SelectObject(memoryDc, bitmap);
    if (oldBitmap == nullptr || oldBitmap == HGDI_ERROR)
    {
        DeleteObject(bitmap);
        errorText = ViewerText(IDS_PV_UNABLE_TO_SELECT_THE_COMPATIBLE);
        return false;
    }

    DWORD captureError = ERROR_SUCCESS;
    if (!CaptureScreenToDc(memoryDc,
                           screen,
                           virtualLeft,
                           virtualTop,
                           virtualWidth,
                           virtualHeight,
                           captureError))
    {
        SelectObject(memoryDc, oldBitmap);
        DeleteObject(bitmap);
        errorText = LastWin32ErrorText(ViewerText(IDS_PV_UNABLE_TO_CAPTURE_THE_SCREEN), captureError);
        return false;
    }

    if (includeCursor)
        DrawCurrentCursorOnCapture(memoryDc, virtualLeft, virtualTop);
    SelectObject(memoryDc, oldBitmap);

    BITMAPINFO bitmapInfo = {};
    bitmapInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bitmapInfo.bmiHeader.biWidth = virtualWidth;
    bitmapInfo.bmiHeader.biHeight = -virtualHeight;
    bitmapInfo.bmiHeader.biPlanes = 1;
    bitmapInfo.bmiHeader.biBitCount = 32;
    bitmapInfo.bmiHeader.biCompression = BI_RGB;

    const int rows = GetDIBits(screen,
                               bitmap,
                               0,
                               static_cast<UINT>(virtualHeight),
                               surface.Pixels.data(),
                               &bitmapInfo,
                               DIB_RGB_COLORS);
    DeleteObject(bitmap);
    if (rows != virtualHeight)
    {
        errorText = ViewerText(IDS_PV_UNABLE_TO_READ_PIXELS_FROM);
        return false;
    }

    ForceOpaqueAlpha(surface);
    return true;
}

bool CaptureVirtualScreenWithDc(HDC screen,
                                int virtualLeft,
                                int virtualTop,
                                int virtualWidth,
                                int virtualHeight,
                                bool includeCursor,
                                CaptureImageResult& result)
{
    HDC memoryDc = screen != nullptr ? CreateCompatibleDC(screen) : nullptr;
    if (memoryDc == nullptr)
    {
        result.ErrorText = ViewerText(IDS_PV_UNABLE_TO_CREATE_A_DRAWING);
        return false;
    }

    BITMAPINFO bitmapInfo = {};
    bitmapInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bitmapInfo.bmiHeader.biWidth = virtualWidth;
    bitmapInfo.bmiHeader.biHeight = -virtualHeight;
    bitmapInfo.bmiHeader.biPlanes = 1;
    bitmapInfo.bmiHeader.biBitCount = 32;
    bitmapInfo.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(screen, &bitmapInfo, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (dib != nullptr && bits != nullptr)
    {
        HGDIOBJ oldBitmap = SelectObject(memoryDc, dib);
        DWORD captureError = ERROR_SUCCESS;
        if ((oldBitmap != nullptr && oldBitmap != HGDI_ERROR) &&
            CaptureScreenToDc(memoryDc,
                              screen,
                              virtualLeft,
                              virtualTop,
                              virtualWidth,
                              virtualHeight,
                              captureError))
        {
            if (includeCursor)
                DrawCurrentCursorOnCapture(memoryDc, virtualLeft, virtualTop);
            memcpy(result.Surface.Pixels.data(), bits, result.Surface.Pixels.size());
            ForceOpaqueAlpha(result.Surface);

            SelectObject(memoryDc, oldBitmap);
            DeleteObject(dib);
            DeleteDC(memoryDc);

            result.Success = true;
            return true;
        }

        if (oldBitmap != nullptr && oldBitmap != HGDI_ERROR)
            SelectObject(memoryDc, oldBitmap);
        DeleteObject(dib);
    }
    else if (dib != nullptr)
    {
        DeleteObject(dib);
    }

    DeleteDC(memoryDc);

    HDC fallbackDc = screen != nullptr ? CreateCompatibleDC(screen) : nullptr;
    if (fallbackDc == nullptr)
    {
        result.ErrorText = ViewerText(IDS_PV_UNABLE_TO_CREATE_A_FALLBACK);
        return false;
    }

    result.Success = CaptureVirtualScreenViaCompatibleBitmap(screen,
                                                             fallbackDc,
                                                             virtualLeft,
                                                             virtualTop,
                                                             virtualWidth,
                                                             virtualHeight,
                                                             includeCursor,
                                                             result.Surface,
                                                             result.ErrorText);
    DeleteDC(fallbackDc);
    return result.Success;
}

RECT IntersectRects(RECT left, RECT right)
{
    RECT intersection = {};
    IntersectRect(&intersection, &left, &right);
    return intersection;
}

bool IsRectEmptyOrInvalid(const RECT& rect)
{
    return rect.right <= rect.left || rect.bottom <= rect.top;
}

struct CaptureScopeTarget
{
    RECT Bounds = {};
    HRGN ClipRegion = nullptr;
    int ClipOriginX = 0;
    int ClipOriginY = 0;
};

void DestroyCaptureScopeTarget(CaptureScopeTarget& target)
{
    if (target.ClipRegion != nullptr)
    {
        DeleteObject(target.ClipRegion);
        target.ClipRegion = nullptr;
    }
}

void AttachComplexWindowRegion(HWND hwnd, CaptureScopeTarget& target)
{
    HRGN region = CreateRectRgn(0, 0, 0, 0);
    if (region == nullptr)
        return;

    const int regionType = GetWindowRgn(hwnd, region);
    if (regionType == COMPLEXREGION)
    {
        target.ClipRegion = region;
        target.ClipOriginX = target.Bounds.left;
        target.ClipOriginY = target.Bounds.top;
        return;
    }

    DeleteObject(region);
}

bool ApplyCaptureRegionMask(ImageSurface& surface, HRGN region, COLORREF fillColor)
{
    const uint64_t minimumStride = static_cast<uint64_t>(surface.Width) * 4ull;
    const uint64_t minimumSize = surface.Height == 0
                                     ? 0
                                     : (static_cast<uint64_t>(surface.Height) - 1ull) * surface.Stride + minimumStride;
    if (region == nullptr ||
        surface.Format != ImageSurfaceFormat::Bgra32 ||
        surface.Width == 0 ||
        surface.Height == 0 ||
        minimumStride > (std::numeric_limits<uint32_t>::max)() ||
        surface.Stride < minimumStride ||
        minimumSize > surface.Pixels.size())
    {
        return false;
    }

    const uint8_t fillBlue = static_cast<uint8_t>(GetBValue(fillColor));
    const uint8_t fillGreen = static_cast<uint8_t>(GetGValue(fillColor));
    const uint8_t fillRed = static_cast<uint8_t>(GetRValue(fillColor));

    for (uint32_t y = 0; y < surface.Height; ++y)
    {
        uint8_t* row = surface.Pixels.data() + static_cast<size_t>(y) * surface.Stride;
        for (uint32_t x = 0; x < surface.Width; ++x)
        {
            if (PtInRegion(region, static_cast<int>(x), static_cast<int>(y)))
                continue;

            uint8_t* pixel = row + static_cast<size_t>(x) * 4u;
            pixel[0] = fillBlue;
            pixel[1] = fillGreen;
            pixel[2] = fillRed;
            pixel[3] = 255;
        }
    }

    return true;
}

RECT PrimaryDesktopBounds()
{
    const int width = GetSystemMetrics(SM_CXSCREEN);
    const int height = GetSystemMetrics(SM_CYSCREEN);
    if (width <= 0 || height <= 0)
        return {};
    return {0, 0, width, height};
}

RECT VirtualScreenBounds()
{
    const int left = GetSystemMetrics(SM_XVIRTUALSCREEN);
    const int top = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const int width = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    const int height = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (width <= 0 || height <= 0)
        return PrimaryDesktopBounds();
    return {left, top, left + width, top + height};
}

HWND ForegroundApplicationWindow(HWND hwnd)
{
    HWND current = hwnd;
    HWND parent = nullptr;
    while (current != nullptr &&
           (parent = GetParent(current)) != nullptr &&
           IsWindowVisible(parent))
    {
        current = parent;
    }
    return current;
}

bool TryForegroundCaptureTarget(ViewerCaptureScope scope, CaptureScopeTarget& target)
{
    HWND foreground = GetForegroundWindow();
    if (foreground == nullptr || !IsWindow(foreground))
        return false;

    switch (scope)
    {
    case ViewerCaptureScope::Application:
        foreground = ForegroundApplicationWindow(foreground);
        if (foreground == nullptr ||
            GetWindowRect(foreground, &target.Bounds) == FALSE ||
            IsRectEmptyOrInvalid(target.Bounds))
        {
            return false;
        }
        AttachComplexWindowRegion(foreground, target);
        return true;
    case ViewerCaptureScope::Window:
        if (GetWindowRect(foreground, &target.Bounds) == FALSE ||
            IsRectEmptyOrInvalid(target.Bounds))
        {
            return false;
        }
        AttachComplexWindowRegion(foreground, target);
        return true;
    case ViewerCaptureScope::ClientArea:
        if (!GetClientRect(foreground, &target.Bounds))
            return false;
        MapWindowPoints(foreground, nullptr, reinterpret_cast<POINT*>(&target.Bounds), 2);
        return !IsRectEmptyOrInvalid(target.Bounds);
    case ViewerCaptureScope::Desktop:
    case ViewerCaptureScope::VirtualScreen:
    default:
        return false;
    }
}

CaptureScopeTarget CaptureTargetForScope(ViewerCaptureScope scope)
{
    const RECT virtualBounds = VirtualScreenBounds();
    CaptureScopeTarget target;

    switch (scope)
    {
    case ViewerCaptureScope::Desktop:
        target.Bounds = PrimaryDesktopBounds();
        break;
    case ViewerCaptureScope::Application:
    case ViewerCaptureScope::Window:
    case ViewerCaptureScope::ClientArea:
        if (!TryForegroundCaptureTarget(scope, target))
            target.Bounds = virtualBounds;
        break;
    case ViewerCaptureScope::VirtualScreen:
    default:
        target.Bounds = virtualBounds;
        break;
    }

    RECT bounded = IsRectEmptyOrInvalid(virtualBounds) ? target.Bounds : IntersectRects(target.Bounds, virtualBounds);
    if (IsRectEmptyOrInvalid(bounded))
    {
        DestroyCaptureScopeTarget(target);
        bounded = virtualBounds;
    }
    if (IsRectEmptyOrInvalid(bounded))
    {
        DestroyCaptureScopeTarget(target);
        bounded = PrimaryDesktopBounds();
    }

    if (target.ClipRegion != nullptr)
        OffsetRgn(target.ClipRegion, target.ClipOriginX - bounded.left, target.ClipOriginY - bounded.top);

    target.Bounds = bounded;
    return target;
}

void CopyDxgiMappedRowsToSurface(const D3D11_TEXTURE2D_DESC& textureDesc,
                                 const D3D11_MAPPED_SUBRESOURCE& mapped,
                                 DXGI_FORMAT format,
                                 const RECT& outputRect,
                                 const RECT& copyRect,
                                 int virtualLeft,
                                 int virtualTop,
                                 ImageSurface& surface)
{
    const uint32_t copyWidth = static_cast<uint32_t>(copyRect.right - copyRect.left);
    const uint32_t copyHeight = static_cast<uint32_t>(copyRect.bottom - copyRect.top);
    const uint32_t sourceX = static_cast<uint32_t>(copyRect.left - outputRect.left);
    const uint32_t sourceY = static_cast<uint32_t>(copyRect.top - outputRect.top);
    const uint32_t destX = static_cast<uint32_t>(copyRect.left - virtualLeft);
    const uint32_t destY = static_cast<uint32_t>(copyRect.top - virtualTop);
    const uint32_t boundedWidth = std::min<uint32_t>(copyWidth, textureDesc.Width > sourceX ? textureDesc.Width - sourceX : 0);
    const uint32_t boundedHeight = std::min<uint32_t>(copyHeight, textureDesc.Height > sourceY ? textureDesc.Height - sourceY : 0);

    for (uint32_t y = 0; y < boundedHeight; ++y)
    {
        const uint8_t* source = static_cast<const uint8_t*>(mapped.pData) +
                                static_cast<size_t>(sourceY + y) * mapped.RowPitch +
                                static_cast<size_t>(sourceX) * 4u;
        uint8_t* dest = surface.Pixels.data() +
                        static_cast<size_t>(destY + y) * surface.Stride +
                        static_cast<size_t>(destX) * 4u;

        if (format == DXGI_FORMAT_B8G8R8A8_UNORM ||
            format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB ||
            format == DXGI_FORMAT_B8G8R8X8_UNORM ||
            format == DXGI_FORMAT_B8G8R8X8_UNORM_SRGB)
        {
            memcpy(dest, source, static_cast<size_t>(boundedWidth) * 4u);
        }
        else
        {
            for (uint32_t x = 0; x < boundedWidth; ++x)
            {
                const uint8_t* srcPixel = source + static_cast<size_t>(x) * 4u;
                uint8_t* dstPixel = dest + static_cast<size_t>(x) * 4u;
                dstPixel[0] = srcPixel[2];
                dstPixel[1] = srcPixel[1];
                dstPixel[2] = srcPixel[0];
                dstPixel[3] = srcPixel[3];
            }
        }
    }
}

bool CaptureDxgiOutput(IDXGIAdapter1* adapter,
                       IDXGIOutput* output,
                       const RECT& virtualRect,
                       int virtualLeft,
                       int virtualTop,
                       ImageSurface& surface,
                       HRESULT& lastHr)
{
    if (adapter == nullptr || output == nullptr)
        return false;

    DXGI_OUTPUT_DESC outputDesc = {};
    HRESULT hr = output->GetDesc(&outputDesc);
    if (FAILED(hr))
    {
        lastHr = hr;
        return false;
    }

    const RECT copyRect = IntersectRects(outputDesc.DesktopCoordinates, virtualRect);
    if (IsRectEmptyOrInvalid(copyRect))
        return false;

    static const D3D_FEATURE_LEVEL FeatureLevels[] = {
        D3D_FEATURE_LEVEL_11_1,
        D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_1,
        D3D_FEATURE_LEVEL_10_0,
    };

    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    D3D_FEATURE_LEVEL featureLevel = D3D_FEATURE_LEVEL_11_0;
    hr = D3D11CreateDevice(adapter,
                           D3D_DRIVER_TYPE_UNKNOWN,
                           nullptr,
                           D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                           FeatureLevels,
                           static_cast<UINT>(sizeof(FeatureLevels) / sizeof(FeatureLevels[0])),
                           D3D11_SDK_VERSION,
                           &device,
                           &featureLevel,
                           &context);
    if (FAILED(hr))
    {
        lastHr = hr;
        return false;
    }

    ComPtr<IDXGIOutput1> output1;
    hr = output->QueryInterface(IID_PPV_ARGS(&output1));
    if (FAILED(hr))
    {
        lastHr = hr;
        return false;
    }

    ComPtr<IDXGIOutputDuplication> duplication;
    hr = output1->DuplicateOutput(device.Get(), &duplication);
    if (FAILED(hr))
    {
        lastHr = hr;
        return false;
    }

    DXGI_OUTDUPL_FRAME_INFO frameInfo = {};
    ComPtr<IDXGIResource> frameResource;
    hr = duplication->AcquireNextFrame(1000, &frameInfo, &frameResource);
    if (FAILED(hr))
    {
        lastHr = hr;
        return false;
    }

    bool frameAcquired = true;
    bool copied = false;
    ComPtr<ID3D11Texture2D> frameTexture;
    hr = frameResource->QueryInterface(IID_PPV_ARGS(&frameTexture));
    if (SUCCEEDED(hr))
    {
        D3D11_TEXTURE2D_DESC textureDesc = {};
        frameTexture->GetDesc(&textureDesc);

        if (textureDesc.Format == DXGI_FORMAT_B8G8R8A8_UNORM ||
            textureDesc.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB ||
            textureDesc.Format == DXGI_FORMAT_B8G8R8X8_UNORM ||
            textureDesc.Format == DXGI_FORMAT_B8G8R8X8_UNORM_SRGB ||
            textureDesc.Format == DXGI_FORMAT_R8G8B8A8_UNORM ||
            textureDesc.Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB)
        {
            D3D11_TEXTURE2D_DESC stagingDesc = textureDesc;
            stagingDesc.Usage = D3D11_USAGE_STAGING;
            stagingDesc.BindFlags = 0;
            stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            stagingDesc.MiscFlags = 0;

            ComPtr<ID3D11Texture2D> staging;
            hr = device->CreateTexture2D(&stagingDesc, nullptr, &staging);
            if (SUCCEEDED(hr))
            {
                context->CopyResource(staging.Get(), frameTexture.Get());
                D3D11_MAPPED_SUBRESOURCE mapped = {};
                hr = context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped);
                if (SUCCEEDED(hr))
                {
                    CopyDxgiMappedRowsToSurface(textureDesc,
                                                mapped,
                                                textureDesc.Format,
                                                outputDesc.DesktopCoordinates,
                                                copyRect,
                                                virtualLeft,
                                                virtualTop,
                                                surface);
                    context->Unmap(staging.Get(), 0);
                    copied = true;
                }
            }
        }
        else
        {
            hr = DXGI_ERROR_UNSUPPORTED;
        }
    }

    if (FAILED(hr))
        lastHr = hr;

    if (frameAcquired)
        duplication->ReleaseFrame();

    return copied;
}

bool CaptureVirtualScreenViaDxgi(int virtualLeft,
                                 int virtualTop,
                                 int virtualWidth,
                                 int virtualHeight,
                                 CaptureImageResult& result)
{
    ComPtr<IDXGIFactory1> factory;
    HRESULT hr = CreateDXGIFactory1(IID_PPV_ARGS(&factory));
    if (FAILED(hr))
    {
        result.ErrorText = HResultErrorText(ViewerText(IDS_PV_UNABLE_TO_INITIALIZE_DXGI_SCREEN), hr);
        return false;
    }

    const RECT virtualRect = {virtualLeft, virtualTop, virtualLeft + virtualWidth, virtualTop + virtualHeight};
    HRESULT lastHr = S_OK;
    bool capturedAny = false;

    for (UINT adapterIndex = 0;; ++adapterIndex)
    {
        ComPtr<IDXGIAdapter1> adapter;
        hr = factory->EnumAdapters1(adapterIndex, &adapter);
        if (hr == DXGI_ERROR_NOT_FOUND)
            break;
        if (FAILED(hr))
        {
            lastHr = hr;
            continue;
        }

        for (UINT outputIndex = 0;; ++outputIndex)
        {
            ComPtr<IDXGIOutput> output;
            hr = adapter->EnumOutputs(outputIndex, &output);
            if (hr == DXGI_ERROR_NOT_FOUND)
                break;
            if (FAILED(hr))
            {
                lastHr = hr;
                continue;
            }

            if (CaptureDxgiOutput(adapter.Get(),
                                  output.Get(),
                                  virtualRect,
                                  virtualLeft,
                                  virtualTop,
                                  result.Surface,
                                  lastHr))
            {
                capturedAny = true;
            }
        }
    }

    if (!capturedAny)
    {
        result.ErrorText = FAILED(lastHr)
                               ? HResultErrorText(ViewerText(IDS_PV_UNABLE_TO_CAPTURE_THE_SCREEN_2), lastHr)
                               : ViewerText(IDS_PV_UNABLE_TO_CAPTURE_THE_SCREEN_3);
        return false;
    }

    ForceOpaqueAlpha(result.Surface);
    result.Success = true;
    return true;
}

}

CaptureImageResult CaptureScreenScopeSurface(ViewerCaptureScope scope, bool includeCursor)
{
    CaptureImageResult result;

    CaptureScopeTarget target = CaptureTargetForScope(scope);
    auto finishCapture = [&]() {
        if (result.Success && target.ClipRegion != nullptr)
            ApplyCaptureRegionMask(result.Surface, target.ClipRegion, GetViewerPreferences().TransparentColor);
        DestroyCaptureScopeTarget(target);
        return result;
    };

    const RECT bounds = target.Bounds;
    int virtualLeft = bounds.left;
    int virtualTop = bounds.top;
    int virtualWidth = bounds.right - bounds.left;
    int virtualHeight = bounds.bottom - bounds.top;
    if (virtualWidth <= 0 || virtualHeight <= 0)
    {
        result.ErrorText = ViewerText(IDS_PV_SCREEN_CAPTURE_BOUNDS_ARE_INVALID);
        return finishCapture();
    }

    if (virtualWidth <= 0 || virtualHeight <= 0 ||
        !AllocateBgraSurface(static_cast<uint32_t>(virtualWidth),
                             static_cast<uint32_t>(virtualHeight),
                             result.Surface,
                             result.ErrorText,
                             ViewerText(IDS_PV_SCREEN_CAPTURE)))
    {
        return finishCapture();
    }

    std::wstring lastError;

    HDC screen = GetDC(nullptr);
    if (screen != nullptr)
    {
        if (CaptureVirtualScreenWithDc(screen, virtualLeft, virtualTop, virtualWidth, virtualHeight, includeCursor, result))
        {
            ReleaseDC(nullptr, screen);
            return finishCapture();
        }
        lastError = result.ErrorText;
        ReleaseDC(nullptr, screen);
    }

    HWND desktop = GetDesktopWindow();
    HDC desktopDc = desktop != nullptr ? GetDC(desktop) : nullptr;
    if (desktopDc != nullptr)
    {
        if (CaptureVirtualScreenWithDc(desktopDc, virtualLeft, virtualTop, virtualWidth, virtualHeight, includeCursor, result))
        {
            ReleaseDC(desktop, desktopDc);
            return finishCapture();
        }
        lastError = result.ErrorText;
        ReleaseDC(desktop, desktopDc);
    }

    HDC displayDc = CreateDCW(L"DISPLAY", nullptr, nullptr, nullptr);
    if (displayDc != nullptr)
    {
        if (CaptureVirtualScreenWithDc(displayDc, virtualLeft, virtualTop, virtualWidth, virtualHeight, includeCursor, result))
        {
            DeleteDC(displayDc);
            return finishCapture();
        }
        lastError = result.ErrorText;
        DeleteDC(displayDc);
    }

    result.ErrorText = lastError.empty() ? ViewerText(IDS_PV_UNABLE_TO_CREATE_A_DRAWING) : lastError;
    const std::wstring gdiError = result.ErrorText;
    if (CaptureVirtualScreenViaDxgi(virtualLeft, virtualTop, virtualWidth, virtualHeight, result))
        return finishCapture();

    if (!gdiError.empty() && !result.ErrorText.empty())
        result.ErrorText = gdiError + L"\n" + result.ErrorText;
    return finishCapture();
}

namespace
{

size_t DibColorTableEntries(const BITMAPINFOHEADER& header)
{
    if (header.biClrUsed != 0)
        return header.biClrUsed;

    if (header.biBitCount <= 8)
        return static_cast<size_t>(1u) << header.biBitCount;

    return 0;
}

bool DibBitsOffset(const BITMAPINFOHEADER& header, size_t dataSize, size_t& offset)
{
    if (header.biSize < sizeof(BITMAPINFOHEADER) || header.biSize > dataSize)
        return false;

    offset = header.biSize;
    if (header.biSize == sizeof(BITMAPINFOHEADER) && header.biCompression == BI_BITFIELDS)
        offset += 3u * sizeof(DWORD);

    offset += DibColorTableEntries(header) * sizeof(RGBQUAD);
    return offset <= dataSize;
}

ClipboardImageResult SurfaceFromDibMemory(HGLOBAL memory)
{
    ClipboardImageResult result;
    if (memory == nullptr)
    {
        result.ErrorText = ViewerText(IDS_PV_CLIPBOARD_IMAGE_DATA_IS_UNAVAILABLE);
        return result;
    }

    const SIZE_T dataSize = GlobalSize(memory);
    if (dataSize < sizeof(BITMAPINFOHEADER))
    {
        result.ErrorText = ViewerText(IDS_PV_CLIPBOARD_IMAGE_DATA_IS_INCOMPLETE);
        return result;
    }

    uint8_t* data = static_cast<uint8_t*>(GlobalLock(memory));
    if (data == nullptr)
    {
        result.ErrorText = LastWin32ErrorText(ViewerText(IDS_PV_UNABLE_TO_LOCK_CLIPBOARD_IMAGE), GetLastError());
        return result;
    }

    const BITMAPINFOHEADER* header = reinterpret_cast<const BITMAPINFOHEADER*>(data);
    if (header->biSize < sizeof(BITMAPINFOHEADER) ||
        header->biPlanes != 1 ||
        header->biWidth <= 0 ||
        header->biHeight == 0 ||
        header->biCompression == BI_JPEG ||
        header->biCompression == BI_PNG)
    {
        GlobalUnlock(memory);
        result.ErrorText = ViewerText(IDS_PV_CLIPBOARD_IMAGE_FORMAT_IS_UNSUPPORTED);
        return result;
    }

    size_t bitsOffset = 0;
    if (!DibBitsOffset(*header, static_cast<size_t>(dataSize), bitsOffset))
    {
        GlobalUnlock(memory);
        result.ErrorText = ViewerText(IDS_PV_CLIPBOARD_IMAGE_DATA_IS_INCOMPLETE);
        return result;
    }

    const uint32_t width = static_cast<uint32_t>(header->biWidth);
    const uint32_t height = static_cast<uint32_t>(header->biHeight < 0 ? -static_cast<long long>(header->biHeight) : header->biHeight);
    if (!AllocateBgraSurface(width, height, result.Surface, result.ErrorText))
    {
        GlobalUnlock(memory);
        return result;
    }

    HDC screen = GetDC(nullptr);
    HDC memoryDc = screen != nullptr ? CreateCompatibleDC(screen) : nullptr;
    if (screen == nullptr || memoryDc == nullptr)
    {
        if (memoryDc != nullptr)
            DeleteDC(memoryDc);
        if (screen != nullptr)
            ReleaseDC(nullptr, screen);
        GlobalUnlock(memory);
        result.ErrorText = ViewerText(IDS_PV_UNABLE_TO_CREATE_A_DRAWING_2);
        return result;
    }

    BITMAPINFO dstInfo = {};
    dstInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    dstInfo.bmiHeader.biWidth = static_cast<LONG>(width);
    dstInfo.bmiHeader.biHeight = -static_cast<LONG>(height);
    dstInfo.bmiHeader.biPlanes = 1;
    dstInfo.bmiHeader.biBitCount = 32;
    dstInfo.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(memoryDc, &dstInfo, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (dib == nullptr || bits == nullptr)
    {
        if (dib != nullptr)
            DeleteObject(dib);
        DeleteDC(memoryDc);
        ReleaseDC(nullptr, screen);
        GlobalUnlock(memory);
        result.ErrorText = ViewerText(IDS_PV_UNABLE_TO_CREATE_CLIPBOARD_IMAGE);
        return result;
    }

    HGDIOBJ oldBitmap = SelectObject(memoryDc, dib);
    SetStretchBltMode(memoryDc, COLORONCOLOR);
    const int copied = StretchDIBits(memoryDc,
                                     0,
                                     0,
                                     static_cast<int>(width),
                                     static_cast<int>(height),
                                     0,
                                     0,
                                     static_cast<int>(width),
                                     static_cast<int>(height),
                                     data + bitsOffset,
                                     reinterpret_cast<const BITMAPINFO*>(data),
                                     DIB_RGB_COLORS,
                                     SRCCOPY);
    if (copied == GDI_ERROR || copied == 0)
    {
        SelectObject(memoryDc, oldBitmap);
        DeleteObject(dib);
        DeleteDC(memoryDc);
        ReleaseDC(nullptr, screen);
        GlobalUnlock(memory);
        result.ErrorText = ViewerText(IDS_PV_UNABLE_TO_CONVERT_CLIPBOARD_IMAGE);
        return result;
    }

    memcpy(result.Surface.Pixels.data(), bits, result.Surface.Pixels.size());
    ForceOpaqueAlpha(result.Surface);

    SelectObject(memoryDc, oldBitmap);
    DeleteObject(dib);
    DeleteDC(memoryDc);
    ReleaseDC(nullptr, screen);
    GlobalUnlock(memory);

    result.Success = true;
    return result;
}

ClipboardImageResult SurfaceFromBitmapHandle(HBITMAP bitmap, const wchar_t* bitmapKind = ViewerText(IDS_PV_CLIPBOARD_BITMAP))
{
    ClipboardImageResult result;
    if (bitmap == nullptr)
    {
        result.ErrorText = std::wstring(bitmapKind) + L" is unavailable.";
        return result;
    }

    BITMAP info = {};
    if (GetObjectW(bitmap, sizeof(info), &info) != sizeof(info) ||
        info.bmWidth <= 0 || info.bmHeight <= 0)
    {
        result.ErrorText = std::wstring(bitmapKind) + L" dimensions are invalid.";
        return result;
    }

    const uint32_t width = static_cast<uint32_t>(info.bmWidth);
    const uint32_t height = static_cast<uint32_t>(info.bmHeight);
    if (!AllocateBgraSurface(width, height, result.Surface, result.ErrorText))
        return result;

    HDC screen = GetDC(nullptr);
    if (screen == nullptr)
    {
        result.ErrorText = FormatViewerText(IDS_PV_CONVERSION_CONTEXT_FAILED, bitmapKind);
        return result;
    }

    BITMAPINFO bitmapInfo = {};
    bitmapInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bitmapInfo.bmiHeader.biWidth = static_cast<LONG>(width);
    bitmapInfo.bmiHeader.biHeight = -static_cast<LONG>(height);
    bitmapInfo.bmiHeader.biPlanes = 1;
    bitmapInfo.bmiHeader.biBitCount = 32;
    bitmapInfo.bmiHeader.biCompression = BI_RGB;

    const int rows = GetDIBits(screen,
                               bitmap,
                               0,
                               height,
                               result.Surface.Pixels.data(),
                               &bitmapInfo,
                               DIB_RGB_COLORS);
    ReleaseDC(nullptr, screen);
    if (rows == 0)
    {
        result.ErrorText = FormatViewerText(IDS_PV_READ_PIXELS_FAILED, bitmapKind);
        return result;
    }

    ForceOpaqueAlpha(result.Surface);
    result.Success = true;
    return result;
}

}

CaptureImageResult CaptureWindowSurface(HWND hwnd)
{
    CaptureImageResult result;
    if (hwnd == nullptr || !IsWindow(hwnd))
    {
        result.ErrorText = ViewerText(IDS_PV_UNABLE_TO_CAPTURE_THE_FALLBACK);
        return result;
    }

    RECT rect = {};
    if (!GetWindowRect(hwnd, &rect) || rect.right <= rect.left || rect.bottom <= rect.top)
    {
        result.ErrorText = ViewerText(IDS_PV_FALLBACK_WINDOW_DIMENSIONS_ARE_INVALID);
        return result;
    }

    const int width = rect.right - rect.left;
    const int height = rect.bottom - rect.top;
    HDC screen = GetDC(nullptr);
    if (screen == nullptr)
    {
        result.ErrorText = ViewerText(IDS_PV_UNABLE_TO_CREATE_A_DRAWING_3);
        return result;
    }

    HDC memoryDc = CreateCompatibleDC(screen);
    HBITMAP bitmap = memoryDc != nullptr ? CreateCompatibleBitmap(screen, width, height) : nullptr;
    HGDIOBJ oldBitmap = bitmap != nullptr ? SelectObject(memoryDc, bitmap) : nullptr;
    bool printed = false;
    if (oldBitmap != nullptr && oldBitmap != HGDI_ERROR)
    {
        printed = PrintWindow(hwnd, memoryDc, PW_RENDERFULLCONTENT) != FALSE;
        if (!printed)
            printed = PrintWindow(hwnd, memoryDc, 0) != FALSE;
    }

    ClipboardImageResult converted;
    if (printed)
        converted = SurfaceFromBitmapHandle(bitmap, L"fallback window bitmap");

    if (oldBitmap != nullptr && oldBitmap != HGDI_ERROR)
        SelectObject(memoryDc, oldBitmap);
    if (bitmap != nullptr)
        DeleteObject(bitmap);
    if (memoryDc != nullptr)
        DeleteDC(memoryDc);
    ReleaseDC(nullptr, screen);

    if (!printed)
    {
        result.ErrorText = ViewerText(IDS_PV_UNABLE_TO_PRINT_THE_FALLBACK);
        return result;
    }
    if (!converted.Success)
    {
        result.ErrorText = converted.ErrorText;
        return result;
    }

    result.Surface = std::move(converted.Surface);
    result.Success = true;
    return result;
}

ClipboardImageResult ReadImageFromClipboard(HWND owner)
{
    if (!OpenClipboard(owner))
    {
        ClipboardImageResult result;
        result.ErrorText = ViewerText(IDS_PV_UNABLE_TO_OPEN_THE_CLIPBOARD);
        return result;
    }

    const auto nativeFormat = [](ClipboardImageFormat format) -> UINT {
        switch (format)
        {
        case ClipboardImageFormat::DibV5: return CF_DIBV5;
        case ClipboardImageFormat::Dib: return CF_DIB;
        case ClipboardImageFormat::Bitmap: return CF_BITMAP;
        }
        return 0;
    };
    ClipboardImageResult pasted = ReadClipboardImageFormats(
        [&](ClipboardImageFormat format) { return IsClipboardFormatAvailable(nativeFormat(format)) != FALSE; },
        [&](ClipboardImageFormat format) {
            const HANDLE data = GetClipboardData(nativeFormat(format));
            auto result = format == ClipboardImageFormat::Bitmap
                ? SurfaceFromBitmapHandle(static_cast<HBITMAP>(data))
                : SurfaceFromDibMemory(static_cast<HGLOBAL>(data));
            return result;
        });
    CloseClipboard();
    return pasted;
}

bool WriteImageToClipboard(HWND owner, const ImageSurface& surface, std::wstring& errorText)
{
    const size_t headerSize = sizeof(BITMAPINFOHEADER);
    const size_t pixelBytes = surface.Pixels.size();
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, headerSize + pixelBytes);
    if (memory == nullptr)
    {
        errorText = ViewerText(IDS_PV_UNABLE_TO_ALLOCATE_CLIPBOARD_IMAGE);
        return false;
    }

    uint8_t* data = static_cast<uint8_t*>(GlobalLock(memory));
    if (data == nullptr)
    {
        GlobalFree(memory);
        errorText = ViewerText(IDS_PV_UNABLE_TO_LOCK_CLIPBOARD_IMAGE_2);
        return false;
    }

    BITMAPINFOHEADER* header = reinterpret_cast<BITMAPINFOHEADER*>(data);
    *header = {};
    header->biSize = sizeof(BITMAPINFOHEADER);
    header->biWidth = static_cast<LONG>(surface.Width);
    header->biHeight = static_cast<LONG>(surface.Height);
    header->biPlanes = 1;
    header->biBitCount = 32;
    header->biCompression = BI_RGB;
    header->biSizeImage = static_cast<DWORD>(pixelBytes);

    uint8_t* dstPixels = data + headerSize;
    for (uint32_t y = 0; y < surface.Height; ++y)
    {
        const uint8_t* src = surface.Pixels.data() + static_cast<size_t>(y) * surface.Stride;
        uint8_t* dst = dstPixels + static_cast<size_t>(surface.Height - 1 - y) * surface.Stride;
        memcpy(dst, src, surface.Stride);
    }
    GlobalUnlock(memory);

    if (!OpenClipboard(owner))
    {
        GlobalFree(memory);
        errorText = ViewerText(IDS_PV_UNABLE_TO_OPEN_THE_CLIPBOARD);
        return false;
    }

    bool success = EmptyClipboard() && SetClipboardData(CF_DIB, memory) != nullptr;
    CloseClipboard();
    if (!success)
    {
        GlobalFree(memory);
        errorText = ViewerText(IDS_PV_UNABLE_TO_COPY_IMAGE_DATA);
    }
    return success;
}

std::wstring DesktopWallpaperFile()
{
    const std::wstring localAppData = ReadEnvironmentString(L"LOCALAPPDATA");
    if (localAppData.empty())
        return std::wstring();

    const std::wstring sallyDirectory = JoinPathComponent(localAppData, L"Sally");
    if (!EnsureDirectoryExists(sallyDirectory))
        return std::wstring();

    const std::wstring pictviewDirectory = JoinPathComponent(sallyDirectory, L"PictView");
    if (!EnsureDirectoryExists(pictviewDirectory))
        return std::wstring();

    return JoinPathComponent(pictviewDirectory, WallpaperFileName);
}

WallpaperOutcome SetDesktopWallpaper(ViewerWallpaperMode mode, const std::function<bool(const std::wstring&)>& save)
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, WallpaperRegistryKey, 0, KEY_READ | KEY_WRITE, &key) != ERROR_SUCCESS)
        return WallpaperOutcome::SettingsUnavailable;

    WallpaperOutcome outcome = WallpaperOutcome::NotApplied;
    const auto applied = [&outcome](bool ok) {
        outcome = ok ? WallpaperOutcome::Applied : WallpaperOutcome::NotApplied;
    };
    switch (mode)
    {
    case ViewerWallpaperMode::Center:
    case ViewerWallpaperMode::Tile:
    case ViewerWallpaperMode::Stretch:
    {
        const std::wstring wallpaperPath = DesktopWallpaperFile();
        if (wallpaperPath.empty())
        {
            outcome = WallpaperOutcome::NoFile;
            break;
        }

        if (!save(wallpaperPath))
        {
            outcome = WallpaperOutcome::NotSaved;
            break;
        }

        WallpaperState current = ReadWallpaperState(key, false);
        if (!WideEqualsIgnoreCase(current.Wallpaper, wallpaperPath))
            WriteWallpaperState(key, true, current);

        current.Wallpaper = wallpaperPath;
        current.WallpaperStyle = mode == ViewerWallpaperMode::Stretch ? L"2" : L"0";
        current.TileWallpaper = mode == ViewerWallpaperMode::Tile ? L"1" : L"0";

        applied(WriteWallpaperState(key, false, current) && NotifyWallpaperChanged(wallpaperPath));
        break;
    }

    case ViewerWallpaperMode::Restore:
    {
        WallpaperState current = ReadWallpaperState(key, false);
        WallpaperState previous = ReadWallpaperState(key, true);
        applied(WriteWallpaperState(key, true, current) &&
                WriteWallpaperState(key, false, previous) &&
                NotifyWallpaperChanged(previous.Wallpaper));
        break;
    }

    case ViewerWallpaperMode::None:
    {
        WallpaperState current = ReadWallpaperState(key, false);
        WallpaperState empty;
        applied(WriteWallpaperState(key, true, current) &&
                WriteWallpaperState(key, false, empty) &&
                NotifyWallpaperChanged(std::wstring()));
        break;
    }
    }

    RegCloseKey(key);
    return outcome;
}

ViewerThreadApartment::ViewerThreadApartment()
{
    const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    m_initialized = hr == S_OK || hr == S_FALSE;
}

ViewerThreadApartment::~ViewerThreadApartment()
{
    if (m_initialized)
        CoUninitialize();
}

}
