// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <windows.h>

class CSalamanderGeneralAbstract;
class CSalamanderGUIAbstract;

#include "engine/image_engine.h"
#include "source_navigation.h"

namespace pictview
{

constexpr std::size_t ViewerCopyToHistoryEntryCount = 5;
constexpr std::size_t ViewerRecentHistoryEntryCount = 10;

struct ViewerCopyToHistory
{
    std::array<std::wstring, ViewerCopyToHistoryEntryCount> Targets;
    int LastIndex = 0;
};

struct ViewerRecentHistory
{
    std::array<std::wstring, ViewerRecentHistoryEntryCount> Files;
    std::array<std::wstring, ViewerRecentHistoryEntryCount> Directories;
};

enum class ViewerDefaultZoomMode
{
    FitWhole = 0,
    FitWidth = 1,
    ActualSize = 2,
    FullScreen = 3,
};

enum class ViewerWindowSizeMode
{
    SameAsSally = 0,
    LargerIfNeeded = 1,
    AsNeeded = 2,
};

enum class ViewerCaptureScope
{
    Desktop = 0,
    Application = 1,
    Window = 2,
    ClientArea = 3,
    VirtualScreen = 4,
};

enum class ViewerCaptureTrigger
{
    HotKey = 0,
    Timer = 1,
};

enum class ViewerJpegSubsampling
{
    OneToOneOne = 0,
    TwoToOneOne = 1,
};

enum class ViewerTiffCompression
{
    Default = 0,
    None = 1,
    Lzw = 2,
    Zip = 3,
};

enum class ViewerHistogramChannel
{
    Luminosity = 0,
    Red = 1,
    Green = 2,
    Blue = 3,
    Rgb = 4,
};

struct ViewerHistogramPreferences
{
    int WindowX = -1;
    int WindowY = -1;
    int ChartWidth = 256;
    int ChartHeight = 119;
    ViewerHistogramChannel Channel = ViewerHistogramChannel::Rgb;
    bool ShowOtherChannels = true;
};

using HistogramLevels = std::array<std::array<double, 256>, 5>;
HistogramLevels ComputeHistogramLevels(const struct ImageHistogram& histogram);

struct ViewerMetadataDetailsPreferences
{
    static constexpr int DefaultWidth = 520;
#ifdef _WIN32
    static constexpr int DefaultHeight = 440;
#else
    static constexpr int DefaultHeight = 406;
#endif
    int WindowWidth = DefaultWidth;
    int WindowHeight = DefaultHeight;
    bool GroupHighlights = false;
    std::vector<uint32_t> HighlightedTags;
};

enum class ViewerHostEvent
{
    ColorsChanged,
    SettingsChanged,
    ConfigurationChanged,
};

struct ViewerPreferences
{
    bool ToolbarVisible = true;
    bool StatusbarVisible = true;
    bool PageUpDownScrolls = true;
    bool PipetteInHex = false;
    bool ShowFullPathInTitle = true;
    bool AutoRotate = true;
    bool IgnoreThumbnails = false;
    bool RememberSavePath = true;
    bool ShowSaveSuccessMessage = true;
    bool ConfirmThumbnailUpdate = true;
    bool ShowAlphaLossWarning = true;
    bool CaptureCursor = false;
    ViewerCaptureScope CaptureScope = ViewerCaptureScope::Desktop;
    ViewerCaptureTrigger CaptureTrigger = ViewerCaptureTrigger::HotKey;
    WORD CaptureHotKey = VK_F10;
    int CaptureTimerSeconds = 5;
    int MaxThumbImgSize = 90;
    int JpegQuality = 75;
    ViewerJpegSubsampling JpegSubsampling = ViewerJpegSubsampling::TwoToOneOne;
    ViewerTiffCompression TiffCompression = ViewerTiffCompression::Default;
    int LastSaveFilterIndex = 1;
    std::wstring SaveInitialDirectory;
    int SelectRatioX = 1;
    int SelectRatioY = 1;
    ViewerDefaultZoomMode DefaultZoomMode = ViewerDefaultZoomMode::FitWhole;
    ViewerWindowSizeMode WindowSizeMode = ViewerWindowSizeMode::SameAsSally;
    COLORREF BackgroundColor = RGB(128, 128, 128);
    COLORREF FullScreenBackgroundColor = RGB(0, 0, 0);
    COLORREF TransparentColor = RGB(255, 255, 255);
    COLORREF FullScreenTransparentColor = RGB(255, 255, 255);
};

struct ViewerCaptureOptions
{
    ViewerCaptureScope Scope = ViewerCaptureScope::Desktop;
    ViewerCaptureTrigger Trigger = ViewerCaptureTrigger::HotKey;
    WORD HotKey = VK_F10;
    int TimerSeconds = 5;
    bool IncludeCursor = false;
};

enum class ViewerWallpaperMode
{
    Center,
    Tile,
    Stretch,
    Restore,
    None,
};

struct ViewerHostActions
{
    void* Context = nullptr;
    bool SelectWholeNameOnRename = true;
    bool (*DeleteFile)(void* context,
                       HWND parent,
                       const wchar_t* path,
                       bool recycle,
                       bool& deleted,
                       bool& canceled) = nullptr;
    bool (*RenameFile)(void* context,
                       HWND parent,
                       const wchar_t* path,
                       const wchar_t* newName,
                       std::wstring& newPath,
                       bool& renamed,
                       DWORD& error) = nullptr;
    bool (*ChooseRenameName)(void* context,
                             HWND parent,
                             const wchar_t* oldName,
                             std::wstring& newName,
                             bool& canceled) = nullptr;
    bool (*CopyFile)(void* context,
                     HWND parent,
                     const wchar_t* sourcePath,
                     const wchar_t* targetPath,
                     bool& copied,
                     bool& canceled) = nullptr;
    bool (*ChooseCopyTargetPath)(void* context,
                                 HWND parent,
                                 const wchar_t* sourcePath,
                                 std::wstring& targetPath,
                                 bool& canceled) = nullptr;
    bool (*ChooseFrameIndex)(void* context,
                             HWND parent,
                             uint32_t frameCount,
                             uint32_t currentFrame,
                             uint32_t& frameIndex,
                             bool& canceled) = nullptr;
    bool (*ChooseZoomPercent)(void* context,
                              HWND parent,
                              int currentPercent,
                              int& zoomPercent,
                              bool& canceled) = nullptr;
    bool (*ChooseOpenPath)(void* context,
                           HWND parent,
                           const wchar_t* currentPath,
                           std::wstring& inputPath,
                           bool& canceled) = nullptr;
    bool (*ChooseSavePath)(void* context,
                           HWND parent,
                           const wchar_t* suggestedName,
                           std::wstring& outputPath,
                           bool& canceled) = nullptr;
    bool (*ConfirmSaveOverwrite)(void* context,
                                 HWND parent,
                                 const wchar_t* outputPath,
                                 bool& overwrite) = nullptr;
    bool (*ConfirmAlphaLoss)(void* context,
                             HWND parent,
                             const wchar_t* outputPath,
                             bool& proceed) = nullptr;
    void (*NotifySaveSuccess)(void* context,
                              HWND parent,
                              const wchar_t* outputPath) = nullptr;
    bool (*ChooseWallpaperPath)(void* context,
                                 HWND parent,
                                 std::wstring& outputPath) = nullptr;
    bool (*ApplyWallpaper)(void* context,
                           HWND parent,
                           ViewerWallpaperMode mode,
                           const wchar_t* wallpaperPath,
                           bool& applied) = nullptr;
    bool (*PrintSurface)(void* context,
                         HWND parent,
                         const wchar_t* documentName,
                         uint32_t width,
                         uint32_t height,
                         uint32_t stride,
                         const uint8_t* bgraPixels,
                         std::size_t pixelBytes,
                         bool& printed) = nullptr;
};

bool InitializeViewer(HINSTANCE instance, CSalamanderGeneralAbstract* general, CSalamanderGUIAbstract* gui);

const wchar_t* ViewerText(UINT id);
std::wstring FormatViewerText(UINT id, ...);
std::wstring ImageErrorMessage(const ImageError& error);
std::wstring FormatPipetteSample(int x, int y, int red, int green, int blue, bool hex, int index = -1);
std::wstring ExpandPluralText(const wchar_t* format, uint64_t value);
double NextZoomLevel(double scale, bool zoomIn);
double PixelAspectRatio(double dpiX, double dpiY, bool quarterTurned);

struct ViewerScrollAxis
{
    bool Visible = false;
    int Maximum = 0;
    int Page = 0;
    int Position = 0;
};
ViewerScrollAxis ScrollAxisFromPan(long long drawSize, int viewSize, int pan);
int PanFromScrollPosition(long long drawSize, int viewSize, int position);
int ScrollPositionForRequest(int request, int position, int trackPosition, long long drawSize, int viewSize);
RECT TransformSelectionRect(const RECT& selection, uint32_t width, uint32_t height, ImageSurfaceTransform transform);
void SetAdditionalOpenMasks(const std::wstring& masks);
std::wstring GetAdditionalOpenMasks();
std::wstring DescribeImageColors(uint32_t bitsPerPixel, ImagePixelFormat pixelFormat);
std::wstring FormatViewerTitle(const std::wstring& name, uint32_t width, uint32_t height, const std::wstring& colors,
                               uint32_t frame, uint32_t frameCount, int zoomPercent);

using ViewerMessageBoxFunction = int (*)(HWND parent, const wchar_t* text, const wchar_t* caption, UINT type);
void SetViewerMessageBox(ViewerMessageBoxFunction messageBox);
int ViewerMessageBox(HWND parent, const wchar_t* text, UINT type);
void ReleaseViewer();
bool CloseAllViewerWindows(bool force);
bool AnyViewerWindowOpen();
void RemoveRecentFile(const std::wstring& path);
void RemoveRecentDirectory(const std::wstring& path);
ViewerCopyToHistory GetCopyToHistory();
void SetCopyToHistory(const ViewerCopyToHistory& history);
ViewerRecentHistory GetRecentHistory();
void SetRecentHistory(const ViewerRecentHistory& history);
void ClearRecentHistory();
ViewerPreferences GetViewerPreferences();
void SetViewerPreferences(const ViewerPreferences& preferences);
ViewerHistogramPreferences GetHistogramPreferences();
void SetHistogramPreferences(const ViewerHistogramPreferences& preferences);
ViewerMetadataDetailsPreferences GetMetadataDetailsPreferences();
void SetMetadataDetailsPreferences(const ViewerMetadataDetailsPreferences& preferences);
void NotifyViewerHostEvent(ViewerHostEvent event);
bool EditViewerPreferences(HWND parent, HINSTANCE instance);
void SetThumbnailSettingsChangedHandler(void (*handler)());
void ShowAboutDialog(HWND parent);

BOOL OpenViewerWindow(const std::wstring& path,
                      int left,
                      int top,
                      int width,
                      int height,
                      UINT showCmd,
                      BOOL alwaysOnTop,
                      BOOL returnLock,
                      HANDLE* lock,
                      BOOL* lockOwner,
                      const ViewerHostActions& hostActions,
                      const ViewerSourceNavigation& sourceNavigation);

BOOL OpenClipboardViewerWindow(int left,
                               int top,
                               int width,
                               int height,
                               UINT showCmd,
                               BOOL alwaysOnTop);

BOOL OpenScreenCaptureViewerWindow(int left,
                                   int top,
                                   int width,
                                   int height,
                                   UINT showCmd,
                                   BOOL alwaysOnTop);

}
