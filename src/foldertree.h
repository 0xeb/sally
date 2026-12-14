// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "common/FolderTree.h"
#include "common/PanelTabs.h"
#include "common/PanelSynchronization.h"
#include "common/OperationDestination.h"
#include <commctrl.h>
#include <functional>
#include <memory>
#include <utility>

class CMainWindow;
class CFilesWindow;

UINT FolderTreeMessage();
inline constexpr UINT_PTR FolderTreeTimer = 0x53465452;

// UI-thread adapter for the two live panel hosts. Worker code owns no pointer
// to this object, a panel, a tree item or a window.
class CFolderTreeHost
{
public:
    explicit CFolderTreeHost(CMainWindow& main);
    ~CFolderTreeHost();
    sally::tabs::OperationDestination CaptureDestination(CFilesWindow* source, const std::wstring& family,
        unsigned supported = sally::tabs::AllDestinationKinds,
        const std::function<bool(const sally::tabs::PanelLocation&)>& eligible = {});
    bool Busy() const;
    bool CommittingBackend() const;
    void CaptureSaveSnapshot(std::vector<sally::tabs::TabRecord> (&records)[2], std::size_t (&active)[2]);
    bool DragProtected() const;
    bool DeferClose(UINT message, WPARAM low, LPARAM high);
    bool HasListing(CFilesWindow* panel) const;
    bool OpeningOrdinary() const;
    std::wstring ActionFolderPath(CFilesWindow* panel) const;
    std::pair<std::uint64_t, std::uint64_t> ActionCursor(CFilesWindow* panel) const;
    bool Typing(CFilesWindow* panel) const;
    void UpdateTypingCaret(CFilesWindow* panel, bool hide = false);
    std::wstring TreeError(CFilesWindow* panel, std::uint32_t tab) const;
    bool HasErrorView(CFilesWindow* panel, std::uint32_t tab = 0) const;
    bool IsErrorControl(HWND window) const;
    std::wstring ErrorPath(CFilesWindow* panel, std::uint32_t tab = 0) const;
    std::wstring ErrorTitle(CFilesWindow* panel, std::uint32_t tab = 0) const;
    bool ReturnFromError(CFilesWindow* panel, std::uint32_t tab);
    bool Type(CFilesWindow* panel, const std::wstring& text);
    void FinishTyping(CFilesWindow* panel, bool commit = true, bool memoryOnly = false);
    bool TypingCommand(CFilesWindow* panel, unsigned command);
    std::uint64_t BeginNavigation(CFilesWindow* panel);
    bool NavigationCurrent(CFilesWindow* panel) const;
    void NavigationCommitted(CFilesWindow* panel, bool immediate = true, std::uint32_t tab = 0, std::uint64_t sequence = 0, bool passive = false);
    bool Synchronize(CFilesWindow* panel, std::uint32_t source, std::uint32_t chosen);
    bool StopSynchronization(CFilesWindow* panel, std::uint32_t tab);
    bool RetrySynchronization(CFilesWindow* panel, std::uint32_t tab);
    bool CanRetrySynchronization(CFilesWindow* panel, std::uint32_t tab, bool requireFocus = true) const;
    unsigned SynchronizationMarker(CFilesWindow* panel, std::uint32_t tab) const;
    sally::tabs::SynchronizationState SynchronizationStatus(CFilesWindow* panel, std::uint32_t tab) const;
    std::wstring SynchronizationDescription(CFilesWindow* panel, std::uint32_t tab) const;
    bool SetSynchronizationMarker(CFilesWindow* panel, std::uint32_t tab, unsigned marker);
    bool TakePrepared(CFilesWindow* panel, BOOL& detach);
    bool Toggle(CFilesWindow* panel, std::size_t index);
    bool IsTreeMode(CFilesWindow* panel, std::size_t index) const;
    unsigned ToggleLabelResource(CFilesWindow* panel, std::size_t index) const;
    bool Switch(CFilesWindow* panel, std::size_t index, bool revealPartner = false);
    bool ShowPartner(CFilesWindow* panel, std::uint32_t tabId);
    bool RefreshPresentation(CFilesWindow* panel);
    bool ChangeSort(CFilesWindow* panel, int type, bool reverse, bool force = false);
    void SortMenu(CFilesWindow* panel);
    void ApplyTreeFilesShowFolders(bool showFolders);
    bool Duplicate(CFilesWindow* panel, std::size_t index);
    bool Close(CFilesWindow* panel, std::size_t index);
    bool Reopen(CFilesWindow* panel);
    void Capture(CFilesWindow* panel);
    void Activated(CFilesWindow* panel);
    bool EnterBackend(CFilesWindow* panel, const sally::tabs::TabRecord& record);
    bool NavigateFilesDisk(CFilesWindow* panel, const std::wstring& path, int top = -1, const wchar_t* focus = nullptr);
    bool Navigate(CFilesWindow* panel, const std::wstring& path, bool immediate = true,
        int suggestedTopIndex = -1, const wchar_t* suggestedFocusName = nullptr);
    bool OpenOrdinary(CFilesWindow* panel, const std::function<bool()>& action);
    bool Refresh(CFilesWindow* panel);
    void Poll();
    void DeviceChanged(unsigned driveMask);
    void Layout(CFilesWindow* panel);
    HWND FocusWindow(CFilesWindow* panel) const;
    bool Notify(CFilesWindow* panel, NMHDR* header, LRESULT& result);
    bool Command(CFilesWindow* panel, unsigned command);
    void ContextMenu(CFilesWindow* panel, POINT screen, bool mouse = true);
    const wchar_t* DropDirectory(CFilesWindow* panel, POINTL point, DWORD* effect, int sourceType);
    void EndDrop(CFilesWindow* panel);
    void BeginTargetDrag(CFilesWindow* panel);
    void EndTargetDrag(CFilesWindow* panel);
    void Restore(bool sameSaveGeneration);
    void Reconcile(const std::wstring& oldPath, const std::wstring& newPath, bool created = false,
        CFilesWindow* creationOwner = nullptr, std::uint32_t creationTab = 0);
    void Closing();

private:
    bool TypeInput(CFilesWindow* panel, const std::wstring& text, std::optional<std::uint64_t> sequence);
    bool TypingCommandInput(CFilesWindow* panel, unsigned command, std::optional<std::uint64_t> sequence);
    void PollSynchronization();
    struct Implementation;
    std::unique_ptr<Implementation> State;
};
