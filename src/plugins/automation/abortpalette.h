// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

/*
	Automation Plugin for Open Salamander
	
	Copyright (c) 2009-2023 Milan Kase <manison@manison.cz>
	Copyright (c) 2010-2023 Open Salamander Authors
	
	abortpalette.h
	Palette window with toolbar button to abort running script.
*/

#pragma once
#include "action_lifetime.h"
#include <atomic>
#include <memory>
struct CScriptAbortPaletteState
{
    HANDLE Ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    std::atomic<HWND> Window{nullptr};
    ~CScriptAbortPaletteState() { if (Ready) CloseHandle(Ready); }
};

/// Script abort palette window.
class CScriptAbortPaletteWindow : public CWindow
{
private:
    std::shared_ptr<CScriptAbortPaletteState> m_state;
    CGUIToolBarAbstract* m_pToolBar;
    class CScriptInfo* m_pScriptInfo;
    int m_cInitialCountDown;

    enum
    {
        TimerCheckForegroundApp = 1,
        PeriodCheckForegroundApp = 250, // we are calling WindowBelongsToProcessID() every time
        InitialDelay = 1000,
    };

    void OnCreate();
    void OnDestroy();
    void OnAbortBtnClick();

    /// Checks whether Salamander is currently foreground application
    /// and shows or hides the palette window appropriately.
    void CheckForegroundApp();

    /// Finds ideal placement for the palette window.
    /// \return Returns suggested placement in the screen coordinates.
    POINT FindPlacement(int cx, int cy);

protected:
    virtual LRESULT WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam);

public:
    enum
    {
        WM_USER_CLOSEPALETTE = WM_USER + 0x1C,
        WM_USER_SETTINGCHANGE = WM_USER + 0x1D,
        ToolCmdAbort = 1,
    };

    CScriptAbortPaletteWindow(class CScriptInfo* pScriptInfo, std::shared_ptr<CScriptAbortPaletteState> state);
    ~CScriptAbortPaletteWindow();
};

class CScriptAbortPaletteThread : public CThread
{
private:
    CScriptAbortPaletteWindow* m_pPalette;
    std::shared_ptr<CScriptAbortPaletteState> m_state;
    sally::plugin_actions::ActionCallGate::Lease m_call{sally::automation_actions::Calls()};
    class CScriptInfo* m_pScriptInfo;

public:
    CScriptAbortPaletteThread(class CScriptInfo* pScriptInfo, std::shared_ptr<CScriptAbortPaletteState> state);
    ~CScriptAbortPaletteThread();

    virtual unsigned Body();


};

/// Script abort palette window running its own thread.
class CScriptAbortPalette
{
private:
    CThreadQueue m_oThreadQueue;
    HANDLE m_thread = nullptr;
    std::shared_ptr<CScriptAbortPaletteState> m_state;

public:
    CScriptAbortPalette(class CScriptInfo* pScriptInfo);
    ~CScriptAbortPalette();

    HWND GetHwnd() const
    {
        return m_state ? m_state->Window.load() : nullptr;
    }
};
