// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

#include "viewer.h"
#include "engine/image_engine.h"
#include "print_layout.h"

class CSalamanderGeneralAbstract;
class CSalamanderGUIAbstract;

namespace pictview
{

void InitializeDialogs(HINSTANCE instance, CSalamanderGeneralAbstract* general, CSalamanderGUIAbstract* gui);
CSalamanderGeneralAbstract* DialogsGeneral();
CSalamanderGUIAbstract* DialogsGui();

bool PromptForZoomPercent(HWND owner, int currentPercent, int& selectedPercent);

bool PromptForFrameNumber(HWND owner, uint32_t frameCount, uint32_t currentFrame, uint32_t& selectedFrame);

bool PromptForRenameFileName(HWND owner, const std::wstring& initialName, bool selectWholeName, std::wstring& selectedName);

bool PromptForCaptureOptions(HWND owner, ViewerCaptureOptions& options);

bool PromptForCopyToTargetPath(HWND owner, const std::wstring& sourcePath, std::wstring& targetPath);

void ShowAboutPictViewDialog(HWND parent);

struct ImagePropertiesInfo
{
    uint32_t Page = 0;
    uint32_t PageCount = 1;
    bool Animation = false;
    uint32_t Width = 0;
    uint32_t Height = 0;
    ImagePixelFormat PixelFormat = ImagePixelFormat::Unknown;
    uint32_t BitsPerPixel = 0;
    uint32_t ChannelCount = 0;
    uint64_t MemoryBytes = 0;
    uint64_t FileBytes = 0;
    double DpiX = 0.0;
    double DpiY = 0.0;
    std::wstring Format;
    std::wstring Compression;
    std::wstring Comment;
};
void ShowImagePropertiesDialog(HWND owner, const ImagePropertiesInfo& info);

void ShowExifDialog(HWND owner, const std::vector<ImageExifEntry>& entries);

enum class SaveAsRotation
{
    None,
    Clockwise90,
    Rotate180,
    Clockwise270,
};

enum class SaveAsFlip
{
    None,
    Vertical,
    Horizontal,
};

struct SaveAsCompressionChoice
{
    UINT TextId = 0;
    const wchar_t* Text = nullptr;
    ViewerTiffCompression Value = ViewerTiffCompression::Default;
};

std::vector<SaveAsCompressionChoice> SaveAsCompressionChoices(ImageSaveFormat format);

struct SaveAsRequest
{
    std::wstring Filter;
    std::vector<ImageSaveFormat> FilterFormats;
    DWORD FilterIndex = 1;
    std::wstring InitialDirectory;
    std::wstring FileName;
    ViewerTiffCompression TiffCompression = ViewerTiffCompression::Default;
    int JpegQuality = 75;
    ViewerJpegSubsampling JpegSubsampling = ViewerJpegSubsampling::TwoToOneOne;
    SaveAsRotation Rotation = SaveAsRotation::None;
    SaveAsFlip Flip = SaveAsFlip::None;
};
bool PromptForSaveAs(HWND owner, SaveAsRequest& request);

struct PrintRequest
{
    const ImageSurface* Image = nullptr;
    const ImageSurface* SelectionImage = nullptr;
    double ImageDpiX = 0;
    double ImageDpiY = 0;
    PrintSettings Settings;
    HDC Printer = nullptr;
};
bool PromptForPrint(HWND owner, PrintRequest& request);

}
