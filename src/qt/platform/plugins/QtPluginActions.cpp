// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtPluginActions.h"

#include "QtUiThread.h"
#include "../../dialogs/QtActionKeys.h"
#include "command_actions_plugins.h"
#include "command_actions_resources.h"
#include "command_actions_resource_cache.h"
#include "common/commands/PluginActionLifetime.h"
#include "common/commands/PluginMenuActions.h"
#include "common/lang/LanguageCatalog.h"

#include <map>

namespace sally::qt
{
namespace
{
struct State
{
    QtPluginActionFrontend frontend;
    HWND main = nullptr;
    LANGID language = 0x409;
    std::shared_ptr<commands::ActionDispatcher> dispatcher;
    std::shared_ptr<commands::NativePluginActionService> service;
    std::map<std::wstring, commands::PluginActionSource> live;
    std::map<std::wstring, std::optional<commands::PluginActionMetadata>> declared;
    std::uint64_t revision = 1;
    bool stopped = false;
};
State& Actions()
{
    static State state;
    return state;
}

bool Publish(const commands::PluginActionSource& source)
{
    State& state = Actions();
    const auto before = state.live;
    state.live.insert_or_assign(commands::PluginOwnerIdentity(source.OwnerKey), source);
    ++state.revision;
    if (state.frontend.publish && state.frontend.publish())
        return true;
    state.live = before;
    ++state.revision;
    return false;
}

using Service_ = commands::NativePluginActionService;

bool Same(const commands::Origin& captured)
{
    const auto now = Actions().frontend.origin ? Actions().frontend.origin() : std::nullopt;
    return now && now->Panel == captured.Panel && now->StateGeneration == captured.StateGeneration && now->OtherStateGeneration == captured.OtherStateGeneration;
}

Service_::MainMenuTransport Transport()
{
    Service_::MainMenuTransport transport;
    transport.Capture = []() -> std::optional<Service_::MainMenuCapture> {
        const auto origin = Actions().frontend.origin ? Actions().frontend.origin() : std::nullopt;
        if (!origin)
            return std::nullopt;
        Service_::MainMenuCapture captured;
        captured.Source = *origin;
        return captured;
    };
    transport.Invoke = [](const std::wstring& id, const Service_::MainMenuCapture& captured) {
        return Actions().frontend.runMenu && Same(captured.Source) ? Actions().frontend.runMenu(id) : commands::DispatchResult::StaleOrigin;
    };
    transport.CaptureTarget = []() -> std::shared_ptr<const commands::Origin> {
        return TryOnUiThread([]() -> std::shared_ptr<const commands::Origin> {
                   const auto origin = Actions().frontend.origin ? Actions().frontend.origin() : std::nullopt;
                   return origin ? std::make_shared<const commands::Origin>(*origin) : nullptr;
               })
            .value_or(nullptr);
    };
    transport.CapturePanel = [](std::uint32_t code, const std::wstring& owner) -> std::optional<Service_::MainPanelCapture> {
        const auto& frontend = Actions().frontend;
        const int panel = frontend.panel ? frontend.panel(code) : -1;
        if (panel < 0 || !frontend.fingerprint)
            return std::nullopt;
        Service_::MainPanelCapture captured;
        captured.Panel = panel == 0 ? SALLY_ACTION_MAIN_PANEL_LEFT : SALLY_ACTION_MAIN_PANEL_RIGHT;
        captured.PluginOwner = owner;
        captured.Subject = std::make_shared<const commands::PanelActionSubject>();
        captured.Identity.Panel = static_cast<std::uint64_t>(panel) + 1;
        captured.Identity.StateGeneration = frontend.fingerprint(panel);
        return captured;
    };
    transport.InvokePanel = [](const Service_::MainPanelCapture& captured, SallyActionMainPanelCallbackV1 callback, void* data) -> SallyActionStatusV1 {
        const auto frontend = Actions().frontend;
        const int panel = captured.Panel == SALLY_ACTION_MAIN_PANEL_LEFT ? 0 : 1;
        if (!frontend.withSource || !frontend.fingerprint || frontend.fingerprint(panel) != captured.Identity.StateGeneration)
            return SALLY_ACTION_STALE_ORIGIN;
        SallyActionStatusV1 status = SALLY_ACTION_STALE_ORIGIN;
        return frontend.withSource(panel, [&] { status = callback(data, captured.Panel); }) ? status : SALLY_ACTION_STALE_ORIGIN;
    };
    transport.CaptureDestination = [](std::uint32_t code, const std::wstring& family, unsigned supported,
                                      const std::wstring& fsName) -> std::optional<tabs::OperationDestination> {
        const auto& frontend = Actions().frontend;
        const int panel = frontend.panel ? frontend.panel(code) : -1;
        return panel < 0 || !frontend.destination ? std::nullopt : frontend.destination(panel, family, supported, fsName);
    };
    return transport;
}

commands::NativePluginActionService* Service()
{
    State& state = Actions();
    if (state.service || state.stopped || !state.main)
        return state.service.get();
    if (!state.dispatcher && (!state.frontend.publish || !state.frontend.publish() || !state.dispatcher))
        return nullptr;
    state.service = std::make_shared<commands::NativePluginActionService>(state.dispatcher, state.main, Publish, state.language);
    state.service->SetShortcutEditor([](HWND owner, const std::wstring& action) {
        const auto edit = Actions().frontend.editShortcut;
        return edit && edit(owner, action);
    });
    state.service->SetMainMenuTransport(Transport());
    return state.service.get();
}
}

void QtSetPluginActionFrontend(QtPluginActionFrontend frontend, HWND main, LANGID language)
{
    State& state = Actions();
    state.frontend = std::move(frontend);
    state.main = main;
    state.language = language;
    if (state.service)
        state.service->SetMainWindow(main);
}

void QtStopPluginActions()
{
    State& state = Actions();
    state.stopped = true;
    if (state.service)
        state.service->StopPublishing();
    state.service.reset();
    state.frontend = {};
}

std::shared_ptr<commands::ActionDispatcher> QtActionDispatcher(const std::shared_ptr<commands::CommandCatalog>& catalog)
{
    State& state = Actions();
    if (!state.dispatcher)
        state.dispatcher = std::make_shared<commands::ActionDispatcher>(catalog);
    return state.dispatcher;
}

void QtPluginBindingsChanged()
{
    if (Actions().service)
        Actions().service->NotifyBindingsChanged();
}

std::uint64_t QtPluginActionRevision() { return Actions().revision; }

std::vector<commands::PluginActionSource> QtPluginActionSources(const std::vector<QtPluginActionOwner>& plugins)
{
    State& state = Actions();
    std::vector<commands::PluginActionSource> sources;
    for (const QtPluginActionOwner& plugin : plugins)
    {
        if (const auto live = state.live.find(commands::PluginOwnerIdentity(plugin.dll)); live != state.live.end())
        {
            sources.push_back(live->second);
            sources.back().DisplayName = plugin.name;
            continue;
        }
        auto read = state.declared.find(plugin.path);
        if (read == state.declared.end())
        {
            commands::PluginActionMetadata metadata;
            const bool loaded = commands::ReadPluginActionResourcesCached(plugin.path, state.language, metadata, SalLanguageCatalogForModule,
                                                                          commands::PluginResourceReadMode::ReadOnMiss).Status ==
                                commands::PluginResourceStatus::Loaded;
            read = state.declared.emplace(plugin.path, loaded ? std::optional(std::move(metadata)) : std::nullopt).first;
        }
        if (read->second)
            sources.push_back({plugin.dll, *read->second, 0, plugin.name});
    }
    return sources;
}

std::unique_ptr<QtPluginActionLink> QtPluginActionLink::Connect(const QtPluginActionOwner& plugin, HMODULE module,
                                                               std::function<void(int id, std::function<bool()> still)> post)
{
    if (GetProcAddress(module, SALLY_ACTIONS_EXPORT_NAME) == nullptr)
        return nullptr;
    commands::NativePluginActionService* service = Service();
    if (service == nullptr)
        return nullptr;
    auto link = std::make_unique<QtPluginActionLink>();
    link->owner_ = commands::PluginOwnerIdentity(plugin.dll);
    link->lifetime_ = std::make_shared<commands::PluginActionLifetime>();
    if (!link->lifetime_->BeginConnection())
        return nullptr;
    const bool connected = service->Connect(plugin.dll, plugin.path, module, link->lifetime_,
        [post = std::move(post)](int command, std::shared_ptr<const commands::Origin> source, std::uint64_t, std::uint64_t) {
            post(command, [source] { return !source || Same(*source); });
            return true;
        },
        plugin.name);
    if (!link->lifetime_->CommitConnection())
        return nullptr;
    if (connected)
        service->Commit(link->lifetime_->Read().Connection);
    return link;
}

bool QtPluginActionLink::Busy() const { return lifetime_->Read().Leases != 0; }

bool QtPluginActionLink::Pause()
{
    if (Actions().service)
        Actions().service->BeginQuiesce(lifetime_->Read().Connection);
    return lifetime_->Quiesce(GetCurrentThreadId(), std::chrono::milliseconds(0));
}

void QtPluginActionLink::Resume()
{
    if (lifetime_->Restore() && Actions().service)
        Actions().service->Restore(lifetime_->Read().Connection);
}

bool QtPluginActionLink::End()
{
    State& state = Actions();
    if (state.live.erase(owner_) != 0)
        ++state.revision;
    if ((!state.service || state.service->Disconnect(lifetime_->Read().Connection)) && lifetime_->Retire())
        return true;
    lifetime_->RetainUntilExit();
    return false;
}
}

namespace sally::commands
{
std::wstring FormatActionChord(Chord chord) { return sally::qt::QtActionChordText(chord); }

NativePaletteResult ShowActionPalette(HWND owner, const std::vector<NativePaletteItem>& items, const std::vector<std::wstring>& recents,
                                      const NativePaletteLifetime&)
{
    return sally::qt::OnUiThread([&] {
        const auto palette = sally::qt::Actions().frontend.palette;
        return palette ? palette(owner, items, recents) : NativePaletteResult();
    });
}
}
