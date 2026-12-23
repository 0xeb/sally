// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

#include "common/commands/PluginActionMetadata.h"
#include "command_actions_palette.h"
#include "common/OperationDestination.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace sally::commands
{
class ActionDispatcher;
class CommandCatalog;
class PluginActionLifetime;
}

namespace sally::qt
{
struct QtPluginActionFrontend
{
    std::function<bool()> publish;
    std::function<commands::NativePaletteResult(HWND owner, const std::vector<commands::NativePaletteItem>& items,
                                                const std::vector<std::wstring>& recents)>
        palette;
    std::function<bool(HWND owner, const std::wstring& action)> editShortcut;
    std::function<std::optional<commands::Origin>()> origin;
    std::function<commands::DispatchResult(const std::wstring& action)> runMenu;
    std::function<int(std::uint32_t code)> panel;
    std::function<std::uint64_t(int panel)> fingerprint;
    std::function<bool(int panel, const std::function<void()>& run)> withSource;
    std::function<std::optional<tabs::OperationDestination>(int source, const std::wstring& family, unsigned supported, const std::wstring& fsName)>
        destination;
};
void QtSetPluginActionFrontend(QtPluginActionFrontend frontend, HWND main, LANGID language);
void QtStopPluginActions();

std::shared_ptr<commands::ActionDispatcher> QtActionDispatcher(const std::shared_ptr<commands::CommandCatalog>& catalog);
void QtPluginBindingsChanged();

struct QtPluginActionOwner
{
    std::wstring dll, path, name;
};
std::vector<commands::PluginActionSource> QtPluginActionSources(const std::vector<QtPluginActionOwner>& plugins);
std::uint64_t QtPluginActionRevision();

class QtPluginActionLink
{
public:
    static std::unique_ptr<QtPluginActionLink> Connect(const QtPluginActionOwner& plugin, HMODULE module,
                                                       std::function<void(int id, std::function<bool()> still)> post);
    bool Busy() const;
    bool Pause();
    void Resume();
    bool End();

private:
    std::wstring owner_;
    std::shared_ptr<commands::PluginActionLifetime> lifetime_;
};
}
