// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "common/PanelActionSubject.h"
#include "snooper.h"
#include <vector>

// Named borrowed-metadata adapter for legacy native controllers and enumeration
// callbacks. This is not a panel listing, owns no UI rows and cannot be installed
// into CFilesWindow::Files/Dirs. Names remain owned by the captured subject.
class CActionSubjectMetadata
{
    std::vector<CFileData> Items;
    int Directories = 0;

public:
    explicit CActionSubjectMetadata(const sally::commands::PanelActionSubject& subject)
    {
        Items.reserve(subject.Selection.Items.size());
        for (const auto& item : subject.Selection.Items)
        {
            CFileData value{};
            value.Name = const_cast<wchar_t*>(item.NameW.c_str());
            value.NameLen = static_cast<DWORD>(item.NameW.size());
            const auto dot = item.NameW.find_last_of(L'.');
            const auto offset = item.ExtensionOffset <= item.NameW.size() ? item.ExtensionOffset : item.IsDir || dot == std::wstring::npos ? item.NameW.size()
                                                                                                                                           : dot + 1;
            value.Ext = value.Name + offset;
            value.DosName = item.DosNameW.empty() ? nullptr : const_cast<wchar_t*>(item.DosNameW.c_str());
            value.Attr = item.Attr;
            value.LastWrite = item.LastWrite;
            value.Size.SetUI64(item.Size);
            value.Hidden = (item.Attr & FILE_ATTRIBUTE_HIDDEN) != 0;
            value.IsOffline = (item.Attr & FILE_ATTRIBUTE_OFFLINE) != 0;
            value.IsLink = item.IsLink;
            value.Archive = item.Archive;
            value.SizeValid = item.SizeKnown;
            value.Selected = TRUE; // every captured item participates in this action
            if (item.IsDir)
                ++Directories;
            Items.push_back(value);
        }
    }
    int Count() const noexcept { return static_cast<int>(Items.size()); }
    int DirCount() const noexcept { return Directories; }
    CFileData& At(int index) { return Items.at(static_cast<std::size_t>(index)); }
    const CFileData& At(int index) const { return Items.at(static_cast<std::size_t>(index)); }
    CFileData& DirAt(int index) { return At(index); }
    CFileData& FileAt(int index) { return At(Directories + index); }
};

class CPanelActionOperationScope
{
    BOOL& Busy;
    BOOL Before;

public:
    explicit CPanelActionOperationScope(BOOL& busy) : Busy(busy), Before(busy)
    {
        BeginSuspendMode();
        BeginStopRefresh();
        Busy = TRUE;
    }
    ~CPanelActionOperationScope()
    {
        EndStopRefresh();
        EndSuspendMode();
        Busy = Before;
    }
    CPanelActionOperationScope(const CPanelActionOperationScope&) = delete;
    CPanelActionOperationScope& operator=(const CPanelActionOperationScope&) = delete;
};

class CPanelActionAnalysisScope
{
    CMainWindow& Main;
    bool Waiting = false, Animating = false, Disabled = false, CursorChanged = false;
    HCURSOR PreviousCursor = nullptr;

public:
    explicit CPanelActionAnalysisScope(CMainWindow& main) : Main(main) {}
    void Begin(const wchar_t* message)
    {
        Waiting = true;
        CreateSafeWaitWindow(message, nullptr, 1000, TRUE, Main.HWindow);
        Animating = true;
        Main.StartAnimate();
        Disabled = IsWindowEnabled(Main.HWindow) != FALSE;
        if (Disabled)
            EnableWindow(Main.HWindow, FALSE);
        PreviousCursor = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
        CursorChanged = true;
    }
    void EndAnalysis()
    {
        if (Disabled)
        {
            EnableWindow(Main.HWindow, TRUE);
            Disabled = false;
        }
        if (Waiting)
        {
            DestroySafeWaitWindow();
            Waiting = false;
        }
    }
    void RestoreCursor()
    {
        if (CursorChanged)
        {
            SetCursor(PreviousCursor);
            CursorChanged = false;
        }
    }
    ~CPanelActionAnalysisScope()
    {
        EndAnalysis();
        RestoreCursor();
        if (Animating)
            Main.StopAnimate();
    }
};
