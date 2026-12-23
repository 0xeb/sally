// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <functional>
#include <string>
#include <vector>

#include "thumbnail_update.h"
#include "viewer.h"

namespace pictview
{

struct PluginServices
{
    std::function<std::vector<std::wstring>()> DecoderFileExtensions;
    std::function<bool()> ClipboardHasImage;
    std::function<void(const std::wstring& directory)> PathChanged;
    std::function<void(int panel, BOOL forceRefresh, BOOL focusFirstNewItem)> RefreshPanelPath;
    std::function<std::vector<std::wstring>()> SourcePanelFiles;
    std::function<bool(HWND parent, bool& dontAskAgain)> ConfirmThumbnailUpdate;
    std::function<ThumbnailUpdateAnswer(ThumbnailUpdateQuestion question, const std::wstring& path, const std::wstring& detail,
                                        size_t fileCount)>
        AskThumbnailUpdate;
    std::function<void(const std::wstring& text)> ShowMessage;
    std::function<bool()> SelectWholeNameOnRename;
    std::function<bool()> AlwaysOnTopForViewer;
    std::function<bool()> SaveHistory;
    std::function<BOOL(const std::wstring& path, int left, int top, int width, int height, UINT showCmd, BOOL alwaysOnTop,
                       BOOL returnLock, HANDLE* lock, BOOL* lockOwner, const ViewerHostActions& hostActions,
                       const ViewerSourceNavigation& sourceNavigation)>
        OpenViewer;
    std::function<BOOL(int commandId, int left, int top, int width, int height, UINT showCmd, BOOL alwaysOnTop)> LaunchMenuViewer;
    std::function<bool(HWND parent, HINSTANCE instance, ViewerPreferences& preferences)> PromptConfiguration;
    std::function<void(HWND parent)> AboutDialog;
    std::function<void(ViewerHostEvent event)> HostEvent;
    std::function<bool(bool force, bool& result)> CloseAllViewers;
    std::function<void()> ReleaseViewers;
};

PluginServices& Services();

}
