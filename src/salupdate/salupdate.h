// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

#include <string>
#include <vector>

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

bool PrepareRelease(const Sally::Update::UpdaterCommand& command, Sally::Update::UpdateResult& result);
int Prepare(const Sally::Update::UpdaterCommand& command);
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
