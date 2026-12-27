// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

#include <atomic>
#include <functional>
#include <string>
#include <vector>

#include "update/UpdateInstall.h"
#include "update/UpdaterCommand.h"
#include "ApplicationAppearance.h"

namespace salupdate
{

Sally::Appearance::Snapshot CurrentApplicationAppearance();
extern std::wstring LogPath;
void Log(const std::wstring& text);

std::wstring ParentFolder(const std::wstring& path);
std::wstring FileNameOf(const std::wstring& path);
std::wstring ModulePath();
bool RemoveTree(const std::wstring& folder);

extern LANGID Language;
std::wstring Text(UINT id);
template <typename... Args> std::wstring Text(UINT id, Args... args)
{
    const std::wstring format = Text(id);
    const int length = _scwprintf(format.c_str(), args...);
    if (length < 0)
        return format;
    std::wstring text(static_cast<size_t>(length) + 1, L'\0');
    swprintf_s(&text[0], text.size(), format.c_str(), args...);
    text.resize(static_cast<size_t>(length));
    return text;
}
void Tell(const std::wstring& text, UINT icon, HWND owner = NULL);
bool Ask(const std::wstring& text, HWND owner = NULL);
std::wstring SystemErrorText(DWORD error);
std::wstring ReleaseVersion(const std::wstring& fileVersion);

using InstallProgress = std::function<void(Sally::Update::InstallStage stage, size_t done, size_t total)>;
bool PrepareRelease(const Sally::Update::UpdaterCommand& command, Sally::Update::UpdateResult& result,
                    const InstallProgress& progress = {});
int Prepare(const Sally::Update::UpdaterCommand& command);

class ApplyProgressWindow
{
public:
    explicit ApplyProgressWindow(const std::wstring& version);
    ~ApplyProgressWindow();
    ApplyProgressWindow(const ApplyProgressWindow&) = delete;
    ApplyProgressWindow& operator=(const ApplyProgressWindow&) = delete;
    void Report(Sally::Update::InstallStage stage, size_t done, size_t total);
    void Show(HWND window);

private:
    static DWORD WINAPI Run(void* parameter);
    std::wstring m_version;
    HANDLE m_thread = NULL;
    HANDLE m_ready = NULL;
    std::atomic<HWND> m_window{NULL};
    std::atomic<int> m_stage{static_cast<int>(Sally::Update::InstallStage::Waiting)};
    std::atomic<size_t> m_done{0};
    std::atomic<size_t> m_total{0};
};
int Apply(const Sally::Update::UpdaterCommand& command);
int Manual(const Sally::Update::UpdaterCommand& command);

struct ProgramsInFolder
{
    std::vector<DWORD> SallyPids;
    std::wstring Others;
};
ProgramsInFolder FindProgramsInFolder(const std::wstring& installRoot);
void CloseSallyWindows(const std::vector<DWORD>& pids);
bool StartApply(const Sally::Update::UpdaterCommand& apply, const std::wstring& updaterCopy, DWORD& error);

int CheckForUpdates(const Sally::Update::UpdaterCommand& command);
int ReportUpdate(const Sally::Update::UpdaterCommand& command);

}
