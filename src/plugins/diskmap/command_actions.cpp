// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "DiskMapPlugin/precomp.h"
#include "command_actions.h"
#include <cwchar>
#include <map>
extern CSalamanderGeneralAbstract* SalamanderGeneral;
namespace sally::diskmap_actions
{
namespace {
const Definition Definitions[] = {
    {L"viewer.open", 111, 4000},
    {L"viewer.focus-panel", 112, 4001},
    {L"viewer.abort", 113, 4002},
    {L"viewer.refresh", 114, 4003},
    {L"viewer.close", 115, 4004},
    {L"viewer.zoom-in", 121, 4005},
    {L"viewer.zoom-out", 122, 4006},
    {L"viewer.root", 123, 4007},
    {L"viewer.log", 124, 4008},
    {L"viewer.about", 131, 4009},
    {L"viewer.confirm-close", 141, 4010},
    {L"viewer.folders", 142, 4011},
    {L"viewer.tooltip", 143, 4012},
    {L"tooltip.absolute-path", 300, 4013},
    {L"tooltip.relative-path", 302, 4014},
    {L"tooltip.filename", 303, 4015},
    {L"directory.parent", 61001, 4017},
    {L"directory.open-panel", 61002, 4016},
    {L"viewer.palette", PaletteCommand, PaletteLabel},
};
plugin_actions::ActionCallGate Gate;
std::mutex PreferencesMutex;
Preferences Settings;
struct PendingPanelRequest
{
    std::weak_ptr<RequestSource> Source;
    std::uint64_t Generation = 0, Expires = 0;
    PanelRequest Request;
};
thread_local std::weak_ptr<RequestSource> ThreadSource;
std::mutex RequestsMutex;
std::map<unsigned, PendingPanelRequest> Requests;
unsigned NextRequest = PanelRequestFirst;
bool RequestsClosed = false;
}
plugin_actions::ActionCallGate& Calls() { return Gate; }
UINT_PTR NewSourceIdentity() noexcept
{
    static std::atomic<UINT_PTR> next{1};
    auto value = next.load();
    while (value != UINTPTR_MAX)
        if (next.compare_exchange_weak(value, value + 1)) return value;
    return 0;
}
UINT NativeCloseMessage() noexcept
{
    static const UINT message = RegisterWindowMessageW(L"Sally.DiskMap.OwnerClose.ActionsV1");
    return message;
}
void SetThreadSource(const std::shared_ptr<RequestSource>& source) { ThreadSource = source; }
#ifdef SAL_POSIX_PLUGIN
namespace {
std::mutex WindowSourcesMutex;
std::map<HWND, std::weak_ptr<RequestSource>> WindowSources;
}
void SetWindowSource(HWND window, const std::shared_ptr<RequestSource>& source)
{
    std::lock_guard<std::mutex> lock(WindowSourcesMutex);
    for (auto item = WindowSources.begin(); item != WindowSources.end();)
        if (item->second.expired()) item = WindowSources.erase(item);
        else ++item;
    if (!window) return;
    if (source) WindowSources[window] = source;
    else WindowSources.erase(window);
}
WindowSourceScope::WindowSourceScope(HWND window) : Previous(ThreadSource)
{
    for (HWND at = window; at; at = GetParent(at))
    {
        std::lock_guard<std::mutex> lock(WindowSourcesMutex);
        const auto item = WindowSources.find(at);
        if (item != WindowSources.end() && !item->second.expired())
        {
            ThreadSource = item->second;
            return;
        }
    }
}
WindowSourceScope::~WindowSourceScope() { ThreadSource = Previous; }
#endif
unsigned QueuePanelRequest(std::wstring path, bool directory)
{
    const auto source = ThreadSource.lock();
    if (!source || path.empty() || !source->Alive.load()) return 0;
    const auto generation = source->Generation.load();
    if (generation == UINT64_MAX) return 0;
    const auto now = GetTickCount64();
    PendingPanelRequest candidate{source, generation, now + 500, {std::move(path), directory}};
    std::lock_guard<std::mutex> lock(RequestsMutex);
    for (auto item = Requests.begin(); item != Requests.end();)
    {
        const auto owner = item->second.Source.lock();
        if (!owner || !owner->Alive.load() || item->second.Expires <= now) item = Requests.erase(item);
        else ++item;
    }
    if (RequestsClosed || Requests.size() >= 64 || NextRequest > PanelRequestLast) return 0;
    const auto command = NextRequest++;
    Requests.emplace(command, std::move(candidate));
    return command;
}
bool PostPanelRequest(unsigned command)
{
    const auto source = ThreadSource.lock();
    if (!source || !source->Alive.load()) { TakePanelRequest(command); return false; }
    if (source->Destination.Supported())
    {
        const bool posted = source->Destination.Post(command);
        if (posted) return true;
        TakePanelRequest(command); return false;
    }
    SalamanderGeneral->PostMenuExtCommand(static_cast<int>(command), TRUE);
    return true;
}
std::optional<PanelRequest> TakePanelRequest(unsigned command)
{
    PendingPanelRequest request;
    {
        std::lock_guard<std::mutex> lock(RequestsMutex);
        const auto item = Requests.find(command);
        if (item == Requests.end() || RequestsClosed) return {};
        request = std::move(item->second); Requests.erase(item);
    }
    const auto source = request.Source.lock();
    if (!source || !source->Alive.load() || source->Generation.load() != request.Generation || GetTickCount64() >= request.Expires) return {};
    return std::move(request.Request);
}
void ClosePanelRequests()
{
    std::map<unsigned, PendingPanelRequest> retired;
    { std::lock_guard<std::mutex> lock(RequestsMutex); RequestsClosed = true; retired.swap(Requests); }
}
Preferences ReadPreferences()
{
    std::lock_guard<std::mutex> lock(PreferencesMutex);
    return Settings;
}
bool PublishPreferences(const Preferences& proposed)
{
    std::lock_guard<std::mutex> lock(PreferencesMutex);
    if (proposed.Generation != Settings.Generation || Settings.Generation == UINT64_MAX) return false;
    const auto generation = Settings.Generation + 1;
    Settings = proposed; Settings.Generation = generation;
    return true;
}
void SetPreference(unsigned command, int value)
{
    std::lock_guard<std::mutex> lock(PreferencesMutex);
    if (Settings.Generation == UINT64_MAX) return;
    switch (command)
    {
    case IDM_OPTIONS_CONSFIRMCLOSE: Settings.CloseConfirmation = value != 0; break;
    case IDM_OPTIONS_SHOWFOLDERS: Settings.ShowFolders = value != 0; break;
    case IDM_OPTIONS_SHOWTOOLTIP: Settings.ShowTooltip = value != 0; break;
    case IDM_PATHFORMAT_FIRST:
        if (value < 0 || value > IDM_PATHFORMAT_LAST - IDM_PATHFORMAT_FIRST) return;
        Settings.PathFormat = value; break;
    default: return;
    }
    ++Settings.Generation;
}

const Definition* Find(unsigned command)
{
    for (const auto& value : Definitions) if (value.Command == command) return &value;
    return nullptr;
}
std::optional<plugin_actions::DialogActionIdentity> Lookup(const wchar_t* context, unsigned command)
{
    if (!context || (std::wcscmp(context, L"viewer") && std::wcscmp(context, L"directory"))) return {};
    const auto* value = Find(command);
    if (!value || ((command == DirectoryParent || command == DirectoryPanel) && std::wcscmp(context, L"directory"))) return {};
    return plugin_actions::DialogActionIdentity{value->Id, command == PaletteCommand ? SALLY_ACTION_ADAPTER_PALETTE : command, command};
}
std::optional<plugin_actions::DialogActionIdentity> Adapter(const wchar_t* context, std::uint64_t adapter)
{
    if (adapter == SALLY_ACTION_ADAPTER_PALETTE) return Lookup(context, PaletteCommand);
    if (adapter > UINT_MAX) return {};
    return Lookup(context, static_cast<unsigned>(adapter));
}
}
extern "C" SallyActionStatusV1 SALLY_ACTION_CALL SallyPluginConnectActionsV1(const SallyActionHostV1* host, std::uint64_t connection, SallyActionPluginV1* plugin)
{
    return sally::plugin_actions::Connect(host, connection, plugin);
}
