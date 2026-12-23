// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <atomic>
#include <cstdint>
#include <memory>

namespace sally::plugin_actions { class MainTargetOrigin; }

namespace pictview
{

struct ViewerSourceFile
{
    std::wstring Path;
    int SourceIndex = -1;
};

enum class ViewerSourceNavigationMode
{
    Previous,
    Next,
    PreviousSelected,
    NextSelected,
    First,
    Last,
};

struct ViewerFocusSource
{
    std::atomic<bool> Alive{true};
    std::atomic<std::uint64_t> Generation{1};
};
struct ViewerSourceNavigation
{
    void* Context = nullptr;
    int SourceUID = -1;
    int CurrentIndex = -1;
    std::wstring CurrentPath;
    bool (*FindFile)(void* context,
                     int sourceUID,
                     int currentIndex,
                     const wchar_t* currentPath,
                     ViewerSourceNavigationMode mode,
                     ViewerSourceFile& file,
                     bool& noMoreFiles,
                     bool& sourceBusy) = nullptr;
    bool (*QuerySelection)(void* context,
                           int sourceUID,
                           int currentIndex,
                           const wchar_t* currentPath,
                           bool& selected,
                           bool& sourceBusy) = nullptr;
    bool (*ToggleSelection)(void* context,
                            int sourceUID,
                            int currentIndex,
                            const wchar_t* currentPath,
                            bool& selected,
                            bool& sourceBusy) = nullptr;
    bool (*FocusCurrentFile)(void* context,
                             const wchar_t* currentPath,
                             bool& sourceBusy) = nullptr;
    bool (*FocusCurrentFileAtOrigin)(void* context, const wchar_t* currentPath,
        sally::plugin_actions::MainTargetOrigin* destination,
        const std::shared_ptr<ViewerFocusSource>& source, bool& sourceBusy) = nullptr;
};

}
