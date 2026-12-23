// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtWindowsBootstrap.h"
#include "common/ui/ToolTipSpec.h"

#include "../../app/QtLifecycleTrace.h"
#include "../../app/QtWin32TaskListHub.h"
#include "../../mainwindow/QtMainFrameSpec.h"
#include "../../../resource.rh2"
#include "common/Win32SalmonClient.h"

#include <QAbstractNativeEventFilter>
#include <QByteArray>
#include <QCoreApplication>

#include <dwmapi.h>
#include <objbase.h>
#include <windows.h>
#include <shellapi.h>

#include <string>

namespace sally::qt
{
namespace
{
class WheelPositionFilter final : public QAbstractNativeEventFilter
{
public:
    bool nativeEventFilter(const QByteArray& type, void* message, qintptr*) override
    {
        if (type != "windows_generic_MSG")
            return false;
        MSG* msg = static_cast<MSG*>(message);
        if (msg->message == WM_MOUSEHWHEEL)
            msg->lParam = MAKELPARAM(static_cast<WORD>(msg->pt.x), static_cast<WORD>(msg->pt.y));
        return false;
    }
};

bool IsProcessRunningElevated()
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
    {
        return false;
    }

    DWORD required = 0;
    GetTokenInformation(token, TokenIntegrityLevel, nullptr, 0, &required);
    std::string storage(required, '\0');
    const bool queried =
        required != 0 &&
        GetTokenInformation(token, TokenIntegrityLevel, storage.data(), required, &required) != FALSE;
    CloseHandle(token);
    if (!queried)
    {
        return false;
    }

    const auto* mandatoryLabel =
        reinterpret_cast<const TOKEN_MANDATORY_LABEL*>(storage.data());
    const DWORD subAuthorityCount =
        *GetSidSubAuthorityCount(mandatoryLabel->Label.Sid);
    const DWORD integrityLevel =
        *GetSidSubAuthority(mandatoryLabel->Label.Sid, subAuthorityCount - 1);
    return integrityLevel >= SECURITY_MANDATORY_HIGH_RID;
}

BOOL SystemParametersInfo96(UINT action, UINT param, void* data)
{
    using ForDpi = BOOL(WINAPI*)(UINT, UINT, PVOID, UINT, UINT);
    static const auto forDpi = reinterpret_cast<ForDpi>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "SystemParametersInfoForDpi"));
    return forDpi != nullptr ? forDpi(action, param, data, 0, 96) : SystemParametersInfoW(action, param, data, 0);
}

int GetSystemMetrics96(int index)
{
    using ForDpi = int(WINAPI*)(int, UINT);
    static const auto forDpi = reinterpret_cast<ForDpi>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetSystemMetricsForDpi"));
    return forDpi != nullptr ? forDpi(index, 96) : GetSystemMetrics(index);
}

void EnablePerMonitorDpiAwareness()
{
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32 != nullptr)
    {
        using SetProcessDpiAwarenessContextFunction = BOOL(WINAPI*)(HANDLE);
        const auto setDpiAwarenessContext =
            reinterpret_cast<SetProcessDpiAwarenessContextFunction>(
                GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
        if (setDpiAwarenessContext != nullptr &&
            setDpiAwarenessContext(reinterpret_cast<HANDLE>(-4)) != FALSE)
        {
            return;
        }
    }
    SetProcessDPIAware();
}

void ApplySallyIconIdentity(HWND window, int iconIndex)
{
    static constexpr WORD kIconResIds[5] = {
        IDI_SALAMANDER, IDI_SALAMANDER_RED, IDI_SALAMANDER_GREEN, IDI_SALAMANDER_BLUE, IDI_APPLICATION_BLUE};
    const WORD resId = (iconIndex >= 0 && iconIndex < 5) ? kIconResIds[iconIndex] : IDI_SALAMANDER;
    HINSTANCE instance = GetModuleHandleW(nullptr);
    const HICON bigIcon = static_cast<HICON>(LoadImageW(
        instance, MAKEINTRESOURCEW(resId), IMAGE_ICON,
        GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON),
        LR_DEFAULTCOLOR | LR_SHARED));
    const HICON smallIcon = static_cast<HICON>(LoadImageW(
        instance, MAKEINTRESOURCEW(resId), IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
        LR_DEFAULTCOLOR | LR_SHARED));

    if (bigIcon != nullptr)
    {
        SendMessageW(window, WM_SETICON, ICON_BIG,
                     reinterpret_cast<LPARAM>(bigIcon));
        SetClassLongPtrW(window, GCLP_HICON,
                         reinterpret_cast<LONG_PTR>(bigIcon));
    }
    SendMessageW(window, WM_SETICON, ICON_SMALL, 0);
    if (smallIcon != nullptr)
    {
        SetClassLongPtrW(window, GCLP_HICONSM,
                         reinterpret_cast<LONG_PTR>(smallIcon));
    }
}
}

QtWindowsBootstrap::QtWindowsBootstrap(QtLifecycleTrace& trace)
    : trace_(trace)
{
    trace_.Add("platform.bootstrap.begin");
    EnablePerMonitorDpiAwareness();
    const HRESULT result = OleInitialize(nullptr);
    errorCode_ = static_cast<std::int32_t>(result);
    if (SUCCEEDED(result))
    {
        oleInitialized_ = true;
        runningAsAdministrator_ = IsProcessRunningElevated();
        if (sally::salmon::Win32SalmonClient::Instance().Init())
            QtWin32TaskListHub::Instance().SetSalmonPid(sally::salmon::Win32SalmonClient::Instance().SalmonPid());
        trace_.Add("platform.ole.initialized");
        trace_.Add("platform.bootstrap.ready");
    }
    else
    {
        trace_.Add("platform.bootstrap.failed:" + std::to_string(errorCode_));
    }
}

QtWindowsBootstrap::~QtWindowsBootstrap()
{
    trace_.Add("platform.bootstrap.cleanup.begin");
    sally::salmon::Win32SalmonClient::Instance().Shutdown();
    if (oleInitialized_)
    {
        OleUninitialize();
        oleInitialized_ = false;
        trace_.Add("platform.ole.uninitialized");
    }
    trace_.Add("platform.bootstrap.cleanup.end");
}

bool QtWindowsBootstrap::IsReady() const
{
    return oleInitialized_;
}

std::int32_t QtWindowsBootstrap::ErrorCode() const
{
    return errorCode_;
}

MainFramePaletteColors QtWindowsBootstrap::MainFramePalette(QtMainFrameTheme theme) const
{
    if (theme == QtMainFrameTheme::Dark)
    {
        return MainFrameDarkPalette;
    }
    auto sys = [](int index) {
        const DWORD c = GetSysColor(index);
        return SalRgb{GetRValue(c), GetGValue(c), GetBValue(c)};
    };
    return {sys(COLOR_BTNFACE), sys(COLOR_BTNSHADOW), sys(COLOR_BTNHIGHLIGHT), sys(COLOR_BTNFACE)};
}

MenuBarPaletteColors QtWindowsBootstrap::MenuBarPalette(QtMainFrameTheme theme) const
{
    if (theme == QtMainFrameTheme::Dark)
    {
        return MenuBarDarkPalette;
    }
    auto sys = [](int index) {
        const DWORD c = GetSysColor(index);
        return SalRgb{GetRValue(c), GetGValue(c), GetBValue(c)};
    };
    return {sys(COLOR_BTNFACE), sys(COLOR_BTNTEXT), sys(COLOR_HIGHLIGHT), sys(COLOR_HIGHLIGHTTEXT)};
}

FileListColors QtWindowsBootstrap::FileListPalette(QtMainFrameTheme theme) const
{
    if (theme == QtMainFrameTheme::Dark)
    {
        return FileListDarkColors;
    }
    auto sys = [](int index) {
        const DWORD c = GetSysColor(index);
        return SalRgb{GetRValue(c), GetGValue(c), GetBValue(c)};
    };
    return FileListLightColors(sys(COLOR_WINDOW), sys(COLOR_WINDOWTEXT));
}

StatusLineCaptionColors QtWindowsBootstrap::CaptionPalette(QtMainFrameTheme theme) const
{
    if (theme == QtMainFrameTheme::Dark)
    {
        return StatusLineDarkCaption;
    }
    auto sys = [](int index) {
        const DWORD c = GetSysColor(index);
        return SalRgb{GetRValue(c), GetGValue(c), GetBValue(c)};
    };
    return StatusLineLightCaption(sys(COLOR_ACTIVECAPTION), sys(COLOR_CAPTIONTEXT), sys(COLOR_INACTIVECAPTION),
                                  sys(COLOR_INACTIVECAPTIONTEXT));
}

std::vector<std::string> QtWindowsBootstrap::Utf8Arguments(int argc, char* argv[])
{
    int count = 0;
    LPWSTR* wide = CommandLineToArgvW(GetCommandLineW(), &count);
    std::vector<std::string> arguments;
    if (wide == nullptr)
    {
        for (int i = 0; i < argc; i++)
        {
            arguments.emplace_back(argv[i] != nullptr ? argv[i] : "");
        }
        return arguments;
    }
    for (int i = 0; i < count; i++)
    {
        const int size = WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, nullptr, 0, nullptr, nullptr);
        std::string utf8(size > 0 ? static_cast<size_t>(size - 1) : 0, '\0');
        if (size > 1)
        {
            WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, utf8.data(), size, nullptr, nullptr);
        }
        arguments.push_back(std::move(utf8));
    }
    LocalFree(wide);
    return arguments;
}

int QtWindowsBootstrap::VerticalScrollBarWidth() const
{
    return GetSystemMetrics96(SM_CXVSCROLL);
}

int QtWindowsBootstrap::HorizontalScrollBarHeight() const
{
    return GetSystemMetrics96(SM_CYHSCROLL);
}

namespace
{
int CursorHeight(HCURSOR cursor)
{
    if (cursor == nullptr)
        return 0;
    HDC dc = CreateCompatibleDC(nullptr);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = 32;
    bi.bmiHeader.biHeight = 32;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 1;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ old = SelectObject(dc, dib);
    DrawIconEx(dc, 0, 0, cursor, 0, 0, 0, nullptr, DI_MASK | DI_DEFAULTSIZE);
    SelectObject(dc, old);
    GdiFlush();
    int i = 0;
    for (; i < 32; i++)
        if (static_cast<const DWORD*>(bits)[i] != 0xffffffff)
            break;
    DeleteObject(dib);
    DeleteDC(dc);
    ICONINFO ii = {};
    DWORD hotspot = 0;
    if (GetIconInfo(cursor, &ii))
    {
        hotspot = ii.yHotspot;
        DeleteObject(ii.hbmMask);
        DeleteObject(ii.hbmColor);
    }
    return 32 - i - static_cast<int>(hotspot);
}
}

QtToolTipLook QtWindowsBootstrap::ToolTipLook(QtMainFrameTheme theme) const
{
    QtToolTipLook look;
    NONCLIENTMETRICSW ncm = {};
    ncm.cbSize = sizeof(ncm);
    SystemParametersInfo96(SPI_GETNONCLIENTMETRICS, ncm.cbSize, &ncm);
    look.font.face = ncm.lfStatusFont.lfFaceName;
    look.font.pixelSize = ncm.lfStatusFont.lfHeight < 0 ? -ncm.lfStatusFont.lfHeight : ncm.lfStatusFont.lfHeight;
    look.font.weight = ncm.lfStatusFont.lfWeight;
    look.font.italic = ncm.lfStatusFont.lfItalic != 0;
    auto rgb = [](int index) {
        const COLORREF c = GetSysColor(index);
        return SalRgb{GetRValue(c), GetGValue(c), GetBValue(c)};
    };
    const bool dark = theme == QtMainFrameTheme::Dark;
    look.border = rgb(COLOR_WINDOWFRAME);
    look.background = dark ? ToolTipDarkBackground : rgb(COLOR_INFOBK);
    look.text = dark ? ToolTipDarkText : rgb(COLOR_INFOTEXT);
    look.cursorHeight = CursorHeight(LoadCursorW(nullptr, IDC_ARROW));
    look.doubleClickTime = static_cast<int>(GetDoubleClickTime());
    return look;
}

QtMenuFontSpec QtWindowsBootstrap::EnvFont() const
{
    LOGFONTW lf = {};
    if (!SystemParametersInfo96(SPI_GETICONTITLELOGFONT, sizeof(lf), &lf))
    {
        NONCLIENTMETRICSW ncm = {};
        ncm.cbSize = sizeof(ncm);
        SystemParametersInfo96(SPI_GETNONCLIENTMETRICS, ncm.cbSize, &ncm);
        lf = ncm.lfMessageFont;
        lf.lfWeight = FW_NORMAL;
    }
    QtMenuFontSpec font;
    font.face = lf.lfFaceName;
    font.pixelSize = lf.lfHeight < 0 ? -lf.lfHeight : lf.lfHeight;
    font.weight = lf.lfWeight;
    font.italic = lf.lfItalic != 0;
    return font;
}

QtMenuFontSpec QtWindowsBootstrap::MenuFont() const
{
    NONCLIENTMETRICSW ncm = {};
    ncm.cbSize = sizeof(ncm);
    QtMenuFontSpec font;
    if (SystemParametersInfo96(SPI_GETNONCLIENTMETRICS, ncm.cbSize, &ncm))
    {
        const LOGFONTW& lf = ncm.lfMenuFont;
        font.face = lf.lfFaceName;
        font.pixelSize = lf.lfHeight < 0 ? -lf.lfHeight : lf.lfHeight;
        font.weight = lf.lfWeight;
        font.italic = lf.lfItalic != 0;
    }
    return font;
}

bool QtWindowsBootstrap::KeyboardCuesAlwaysVisible() const
{
    BOOL alwaysVisible = TRUE;
    if (!SystemParametersInfoW(SPI_GETKEYBOARDCUES, 0, &alwaysVisible, FALSE))
    {
        alwaysVisible = TRUE;
    }
    return alwaysVisible != FALSE;
}

unsigned QtWindowsBootstrap::WheelScrollChars() const
{
    UINT chars = 3;
    if (!SystemParametersInfoW(SPI_GETWHEELSCROLLCHARS, 0, &chars, 0))
    {
        chars = 3;
    }
    return chars;
}

SalRgb QtWindowsBootstrap::HotLight() const
{
    const COLORREF c = GetSysColor(COLOR_HOTLIGHT);
    return {GetRValue(c), GetGValue(c), GetBValue(c)};
}

bool QtWindowsBootstrap::IsRunningAsAdministrator() const
{
    return runningAsAdministrator_;
}

bool QtWindowsBootstrap::FinalizeMainFrame(std::uintptr_t nativeWindow,
                                          const QtMainFrameSpec& spec)
{
    HWND window = reinterpret_cast<HWND>(nativeWindow);
    if (window == nullptr)
    {
        return false;
    }

    static bool wheelFilter = false;
    if (!wheelFilter && QCoreApplication::instance() != nullptr)
    {
        QCoreApplication::instance()->installNativeEventFilter(new WheelPositionFilter);
        wheelFilter = true;
    }

    LONG_PTR style = GetWindowLongPtrW(window, GWL_STYLE);
    style &= ~WS_POPUP;
    style |= WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN | WS_CLIPSIBLINGS;
    SetWindowLongPtrW(window, GWL_STYLE, style);
    ApplySallyIconIdentity(window, spec.EffectiveMainWindowIconIndex());

    const BOOL darkTitleBar = spec.theme == QtMainFrameTheme::Dark ? TRUE : FALSE;
    constexpr DWORD useImmersiveDarkMode = 20;
    DwmSetWindowAttribute(window, useImmersiveDarkMode, &darkTitleBar,
                          sizeof(darkTitleBar));

    const HWND insertAfter = spec.topmost ? HWND_TOPMOST : HWND_NOTOPMOST;
    return SetWindowPos(window, insertAfter, 0, 0, 0, 0,
                        SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE |
                            SWP_FRAMECHANGED) != FALSE;
}

static bool SystemDefaultWindowRect(RECT& out)
{
    HWND probe = CreateWindowExW(0, L"STATIC", L"", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, 0, CW_USEDEFAULT, 0, nullptr,
                                 nullptr, GetModuleHandleW(nullptr), nullptr);
    if (probe == nullptr)
        return false;
    const bool got = GetWindowRect(probe, &out) != FALSE;
    DestroyWindow(probe);
    return got && out.right > out.left && out.bottom > out.top;
}

bool QtWindowsBootstrap::ApplyMainFramePlacement(std::uintptr_t nativeWindow,
                                                 const QtMainFrameSpec& spec)
{
    HWND window = reinterpret_cast<HWND>(nativeWindow);
    if (!spec.usePhysicalNormalRect)
    {
        RECT first{};
        if (window != nullptr && SystemDefaultWindowRect(first))
            return SetWindowPos(window, nullptr, first.left, first.top, first.right - first.left,
                                first.bottom - first.top, SWP_NOACTIVATE | SWP_NOZORDER) != FALSE;
        return true;
    }

    if (window == nullptr)
    {
        return false;
    }

    const HWND insertAfter = spec.topmost ? HWND_TOPMOST : HWND_NOTOPMOST;
    ApplySallyIconIdentity(window, spec.EffectiveMainWindowIconIndex());
    return SetWindowPos(window, insertAfter, spec.normalRect.left,
                        spec.normalRect.top, spec.normalRect.Width(),
                        spec.normalRect.Height(), SWP_NOACTIVATE) != FALSE;
}

void QtWindowsBootstrap::NotifyCrashReporterLanguage(const std::wstring& slgName, const std::wstring& title,
                                                     const std::wstring& missingText)
{
    sally::salmon::Win32SalmonClient::Instance().SetLanguage(slgName, title, missingText);
}

void QtWindowsBootstrap::CheckCrashReports(const std::wstring& title, const std::wstring& missingText)
{
    sally::salmon::Win32SalmonClient::Instance().CheckBugs(title, missingText);
}
}
