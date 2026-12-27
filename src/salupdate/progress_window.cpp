// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include <windows.h>
#include <commctrl.h>

#include <algorithm>
#include <string>

#include "salupdate.h"
#include "salupdate.rh"

using Sally::Update::InstallStage;

namespace salupdate
{

namespace
{

constexpr wchar_t kProgressClass[] = L"Sally.SalUpdate.Progress";
constexpr UINT WM_APP_REPORT = WM_APP + 1;
constexpr UINT WM_APP_DONE = WM_APP + 2;
constexpr int kTextId = 100;
constexpr int kBarId = 101;

int Scaled(int value, unsigned dpi)
{
    return MulDiv(value, static_cast<int>(dpi), 96);
}

LRESULT CALLBACK ProgressProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    auto* self = reinterpret_cast<ApplyProgressWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    switch (message)
    {
    case WM_NCCREATE:
        SetWindowLongPtrW(window, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams));
        break;
    case WM_CTLCOLORSTATIC:
        SetBkColor(reinterpret_cast<HDC>(wParam), GetSysColor(COLOR_WINDOW));
        SetTextColor(reinterpret_cast<HDC>(wParam), GetSysColor(COLOR_WINDOWTEXT));
        return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
    case WM_APP_REPORT:
        if (self != nullptr)
            self->Show(window);
        return 0;
    case WM_APP_DONE:
        DestroyWindow(window);
        return 0;
    case WM_CLOSE:
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

}

ApplyProgressWindow::ApplyProgressWindow(const std::wstring& version) : m_version(version)
{
    m_ready = CreateEventW(NULL, TRUE, FALSE, NULL);
    m_thread = CreateThread(NULL, 0, Run, this, 0, NULL);
    if (m_thread != NULL && m_ready != NULL)
        WaitForSingleObject(m_ready, 10 * 1000);
}

ApplyProgressWindow::~ApplyProgressWindow()
{
    const HWND window = m_window.load();
    if (window != NULL)
        PostMessageW(window, WM_APP_DONE, 0, 0);
    if (m_thread != NULL)
    {
        WaitForSingleObject(m_thread, 10 * 1000);
        CloseHandle(m_thread);
    }
    if (m_ready != NULL)
        CloseHandle(m_ready);
}

void ApplyProgressWindow::Report(InstallStage stage, size_t done, size_t total)
{
    m_stage = static_cast<int>(stage);
    m_done = done;
    m_total = total;
    const HWND window = m_window.load();
    if (window != NULL)
        PostMessageW(window, WM_APP_REPORT, 0, 0);
}

void ApplyProgressWindow::Show(HWND window)
{
    const InstallStage stage = static_cast<InstallStage>(m_stage.load());
    const size_t done = m_done.load();
    const size_t total = m_total.load();
    HWND bar = GetDlgItem(window, kBarId);
    const bool counted = stage == InstallStage::Installing && total > 0;
    std::wstring text = stage == InstallStage::Waiting ? Text(IDS_UPDATER_WAITING)
                                                       : Text(IDS_UPDATER_INSTALLING, m_version.c_str());
    if (counted)
    {
        text += L" " + std::to_wstring(done) + L"/" + std::to_wstring(total) + L" (" +
                std::to_wstring(done * 100 / total) + L" %)";
    }
    SetDlgItemTextW(window, kTextId, text.c_str());
    const LONG_PTR style = GetWindowLongPtrW(bar, GWL_STYLE);
    if (counted)
    {
        if (style & PBS_MARQUEE)
        {
            SendMessageW(bar, PBM_SETMARQUEE, FALSE, 0);
            SetWindowLongPtrW(bar, GWL_STYLE, style & ~PBS_MARQUEE);
        }
        SendMessageW(bar, PBM_SETRANGE32, 0, static_cast<LPARAM>(std::min<size_t>(total, 0x7FFFFFFF)));
        SendMessageW(bar, PBM_SETPOS, static_cast<WPARAM>(std::min(done, total)), 0);
    }
    else if (!(style & PBS_MARQUEE))
    {
        SetWindowLongPtrW(bar, GWL_STYLE, style | PBS_MARQUEE);
        SendMessageW(bar, PBM_SETMARQUEE, TRUE, 30);
    }
}

DWORD WINAPI ApplyProgressWindow::Run(void* parameter)
{
    auto* self = static_cast<ApplyProgressWindow*>(parameter);
    const HINSTANCE module = GetModuleHandleW(NULL);
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_PROGRESS_CLASS};
    InitCommonControlsEx(&controls);
    WNDCLASSEXW windowClass{sizeof(windowClass)};
    windowClass.lpfnWndProc = ProgressProc;
    windowClass.hInstance = module;
    windowClass.hCursor = LoadCursorW(NULL, IDC_WAIT);
    windowClass.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    windowClass.lpszClassName = kProgressClass;
    RegisterClassExW(&windowClass);

    const Sally::Appearance::Snapshot appearance = CurrentApplicationAppearance();
    HDC screen = GetDC(NULL);
    const unsigned dpi = static_cast<unsigned>(GetDeviceCaps(screen, LOGPIXELSY));
    ReleaseDC(NULL, screen);
    LOGFONTW logFont = Sally::Appearance::FontForDpi(appearance, dpi);
    HFONT font = CreateFontIndirectW(&logFont);
    const int margin = Scaled(14, dpi);
    const int width = Scaled(380, dpi);
    const int textHeight = Scaled(20, dpi) + std::abs(logFont.lfHeight);
    const int barHeight = Scaled(14, dpi);
    RECT client{0, 0, width, margin + textHeight + Scaled(6, dpi) + barHeight + margin};
    const DWORD style = WS_POPUP | WS_CAPTION | WS_CLIPCHILDREN;
    const DWORD exStyle = WS_EX_APPWINDOW | WS_EX_DLGMODALFRAME;
    AdjustWindowRectEx(&client, style, FALSE, exStyle);
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    const int outerWidth = client.right - client.left;
    const int outerHeight = client.bottom - client.top;
    HWND window = CreateWindowExW(exStyle, kProgressClass, Text(IDS_UPDATER_TITLE).c_str(), style,
                                  work.left + (work.right - work.left - outerWidth) / 2,
                                  work.top + (work.bottom - work.top - outerHeight) / 2, outerWidth, outerHeight,
                                  NULL, NULL, module, self);
    if (window != NULL)
    {
        Sally::Appearance::SetWindowIcon(window, module, appearance.Icon);
        HWND text = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX | SS_ENDELLIPSIS,
                                    margin, margin, width - 2 * margin, textHeight, window,
                                    reinterpret_cast<HMENU>(static_cast<INT_PTR>(kTextId)), module, NULL);
        SendMessageW(text, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
        CreateWindowExW(0, PROGRESS_CLASSW, L"", WS_CHILD | WS_VISIBLE | PBS_MARQUEE, margin,
                        margin + textHeight + Scaled(6, dpi), width - 2 * margin, barHeight, window,
                        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kBarId)), module, NULL);
        self->m_window = window;
        self->Show(window);
        ShowWindow(window, SW_SHOWNORMAL);
        SetForegroundWindow(window);
    }
    if (self->m_ready != NULL)
        SetEvent(self->m_ready);
    if (window != NULL)
    {
        MSG msg;
        while (GetMessageW(&msg, NULL, 0, 0) > 0)
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    self->m_window = NULL;
    if (font != NULL)
        DeleteObject(font);
    return 0;
}

}
