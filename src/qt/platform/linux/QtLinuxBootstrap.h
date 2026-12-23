// SPDX-FileCopyrightText: 2026 Elias Bachaalany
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

class QtLinuxBootstrap
{
public:
    explicit QtLinuxBootstrap(QtLifecycleTrace& trace);
    ~QtLinuxBootstrap();

    QtLinuxBootstrap(const QtLinuxBootstrap&) = delete;
    QtLinuxBootstrap& operator=(const QtLinuxBootstrap&) = delete;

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
    void NotifyCrashReporterLanguage(const std::wstring&, const std::wstring&, const std::wstring&) {}
    void CheckCrashReports(const std::wstring&, const std::wstring&) {}

private:
    QtLifecycleTrace& trace_;
    bool runningAsAdministrator_ = false;
};
}
