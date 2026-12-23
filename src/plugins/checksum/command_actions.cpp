// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "command_actions.h"
#include "checksum.h"
#include "dialogs.h"
#include "lang/lang.rh"
#include <mutex>
#include <cwchar>
#include <map>
namespace sally::checksum_actions
{
namespace
{
struct Definition { const wchar_t* Context; plugin_actions::DialogActionIdentity Action; };
constexpr Definition Definitions[] = {
    {L"calculate", {L"calculate.palette", SALLY_ACTION_ADAPTER_PALETTE, PaletteCommand}},
    {L"verify", {L"verify.palette", SALLY_ACTION_ADAPTER_PALETTE, PaletteCommand}},
    {L"calculate", {L"calculate.copy-crc", CopyCommand, CopyCommand}},
    {L"calculate", {L"calculate.copy-md5", CopyCommand + 1, CopyCommand + 1}},
    {L"calculate", {L"calculate.copy-sha1", CopyCommand + 2, CopyCommand + 2}},
    {L"calculate", {L"calculate.copy-sha256", CopyCommand + 3, CopyCommand + 3}},
    {L"calculate", {L"calculate.copy-sha512", CopyCommand + 4, CopyCommand + 4}},
    {L"calculate", {L"calculate.remove", RemoveCommand, RemoveCommand}},
    {L"calculate", {L"calculate.save", IDC_BUTTON_SAVE, IDC_BUTTON_SAVE}},
    {L"calculate", {L"calculate.configure", IDC_BUTTON_CONFIGURE, IDC_BUTTON_CONFIGURE}},
    {L"verify", {L"verify.focus", IDC_BUTTON_FOCUS, IDC_BUTTON_FOCUS}}};
std::mutex Admission;
bool Closing = false;
struct FocusRequest
{
    std::shared_ptr<FocusSource> Source;
    std::uint64_t Generation;
    ULONGLONG Expires;
    std::wstring Path;
};
std::map<unsigned, FocusRequest> FocusRequests;
unsigned NextFocus = FocusCommandFirst;
}
std::optional<plugin_actions::DialogActionIdentity> Command(const wchar_t* context, unsigned command)
{
    if (context) for (const auto& row : Definitions)
        if (!wcscmp(context, row.Context) && row.Action.Command == command) return row.Action;
    return {};
}
std::optional<plugin_actions::DialogActionIdentity> Adapter(const wchar_t* context, std::uint64_t adapter)
{
    if (context) for (const auto& row : Definitions)
        if (!wcscmp(context, row.Context) && row.Action.Adapter == adapter) return row.Action;
    return {};
}
bool RegisterDialog(HWND window)
{
    std::lock_guard<std::mutex> lock(Admission);
    return !Closing && ModelessQueue.Add(new CWindowQueueItem(window));
}
void Quiesce() { std::lock_guard<std::mutex> lock(Admission); Closing = true; FocusRequests.clear(); }
void Resume() { std::lock_guard<std::mutex> lock(Admission); Closing = false; }
unsigned QueueFocus(std::shared_ptr<FocusSource> source, std::wstring path)
{
    if (!source || path.empty() || !source->Alive.load()) return 0;
    std::lock_guard<std::mutex> lock(Admission);
    const auto now = GetTickCount64();
    for (auto item = FocusRequests.begin(); item != FocusRequests.end();)
        if (item->second.Expires <= now || !item->second.Source->Alive.load()) item = FocusRequests.erase(item);
        else ++item;
    if (Closing || NextFocus > FocusCommandLast || FocusRequests.size() >= 64) return 0;
    const auto command = NextFocus++;
    const auto generation = source->Generation.load();
    FocusRequests.emplace(command, FocusRequest{std::move(source), generation, now + 500, std::move(path)});
    return command;
}
std::wstring TakeFocus(unsigned command)
{
    std::lock_guard<std::mutex> lock(Admission);
    const auto item = FocusRequests.find(command);
    if (item == FocusRequests.end()) return {};
    auto request = std::move(item->second);
    FocusRequests.erase(item);
    if (Closing || request.Expires <= GetTickCount64() || !request.Source->Alive.load() ||
        request.Source->Generation.load() != request.Generation) return {};
    return std::move(request.Path);
}
}
