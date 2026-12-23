// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <vector>

#include "common/ui/MainFramePalette.h"
#include "common/ui/StatusLinePalette.h"
#include "common/ui/FileListPalette.h"
#include "common/ui/MenuBarSpec.h"

#include <cstdint>

namespace sally::qt
{
struct QtToolTipLook;
class QtLifecycleTrace;
struct QtMainFrameSpec;
struct QtMenuFontSpec;
enum class QtMainFrameTheme;

class QtWindowsBootstrap
{
public:
    explicit QtWindowsBootstrap(QtLifecycleTrace& trace);
    ~QtWindowsBootstrap();

    QtWindowsBootstrap(const QtWindowsBootstrap&) = delete;
    QtWindowsBootstrap& operator=(const QtWindowsBootstrap&) = delete;

    bool IsReady() const;
    std::int32_t ErrorCode() const;
    bool IsRunningAsAdministrator() const;
    MainFramePaletteColors MainFramePalette(QtMainFrameTheme theme) const;
    MenuBarPaletteColors MenuBarPalette(QtMainFrameTheme theme) const;
    StatusLineCaptionColors CaptionPalette(QtMainFrameTheme theme) const;
    FileListColors FileListPalette(QtMainFrameTheme theme) const;
    QtMenuFontSpec MenuFont() const;
    static std::vector<std::string> Utf8Arguments(int argc, char* argv[]);
    QtMenuFontSpec EnvFont() const;
    QtToolTipLook ToolTipLook(QtMainFrameTheme theme) const;
    int VerticalScrollBarWidth() const;
    int HorizontalScrollBarHeight() const;
    bool KeyboardCuesAlwaysVisible() const;
    unsigned WheelScrollChars() const;
    SalRgb HotLight() const;
    bool FinalizeMainFrame(std::uintptr_t nativeWindow, const QtMainFrameSpec& spec);
    bool ApplyMainFramePlacement(std::uintptr_t nativeWindow, const QtMainFrameSpec& spec);
    void NotifyCrashReporterLanguage(const std::wstring& slgName, const std::wstring& title,
                                     const std::wstring& missingText);
    void CheckCrashReports(const std::wstring& title, const std::wstring& missingText);

private:
    QtLifecycleTrace& trace_;
    std::int32_t errorCode_ = 0;
    bool oleInitialized_ = false;
    bool runningAsAdministrator_ = false;
};
}
