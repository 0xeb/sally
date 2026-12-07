// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ActionConnection.h"
#include "ActionEndpoint.h"
#include <cwchar>
#include <mutex>
#include <new>
#include <cstring>

namespace sally::plugin_actions
{
namespace
{
std::mutex ConnectionMutex;
std::shared_ptr<const ActionConnection> Connection;

void SALLY_ACTION_CALL Disconnect(void*)
{
    std::shared_ptr<const ActionConnection> retired;
    {
        std::lock_guard<std::mutex> lock(ConnectionMutex);
        retired = std::move(Connection);
    }
    // Host guarantees all callbacks have drained before Disconnect. Never call
    // SDK functions or destroy their retained callback storage under our lock.
    if (retired)
        ActionEndpoint::ConnectionDisconnected(retired->Connection);
}
}

std::shared_ptr<const ActionConnection> GetConnection()
{
    std::lock_guard<std::mutex> lock(ConnectionMutex);
    return Connection;
}

SallyActionTextV1 Text(const wchar_t* value)
{
    return {reinterpret_cast<const std::uint16_t*>(value), static_cast<std::uint32_t>(std::wcslen(value)), 0};
}

SallyActionStatusV1 Connect(const SallyActionHostV1* host, std::uint64_t connection,
                          SallyActionPluginV1* plugin) noexcept
{
    if (!host || host->Size < SALLY_ACTION_HOST_V1_PREFIX_SIZE || host->Version != SALLY_ACTIONS_ABI_V1 || !connection ||
        !plugin || plugin->Size < sizeof(*plugin) || plugin->Version != SALLY_ACTIONS_ABI_V1 ||
        !host->RegisterEndpoint || !host->UnregisterEndpoint || !host->SetContext || !host->CaptureOrigin ||
        !host->HandleKey || !host->InvokeAction || !host->FormatShortcut || !host->ShowPalette)
        return SALLY_ACTION_UNSUPPORTED;
    try
    {
        auto candidate = std::make_shared<ActionConnection>();
        // The original V1 prefix is mandatory. Only copy complete optional
        // capabilities; a partial tail must never publish half a pointer pair.
        std::memcpy(&candidate->Host, host, SALLY_ACTION_HOST_V1_PREFIX_SIZE);
        if (host->Size >= SALLY_ACTION_HOST_V1_MENU_SIZE)
        {
            candidate->Host.CaptureMainMenuOrigin = host->CaptureMainMenuOrigin;
            candidate->Host.InvokeMainMenuOrigin = host->InvokeMainMenuOrigin;
            if (!candidate->Host.CaptureMainMenuOrigin || !candidate->Host.InvokeMainMenuOrigin)
                candidate->Host.CaptureMainMenuOrigin = nullptr, candidate->Host.InvokeMainMenuOrigin = nullptr;
        }
        if (host->Size >= SALLY_ACTION_HOST_V1_TARGET_SIZE)
        {
            candidate->Host.CaptureMainTargetOrigin = host->CaptureMainTargetOrigin;
            candidate->Host.PostMainTargetCommand = host->PostMainTargetCommand;
            if (!candidate->Host.CaptureMainTargetOrigin || !candidate->Host.PostMainTargetCommand)
                candidate->Host.CaptureMainTargetOrigin = nullptr, candidate->Host.PostMainTargetCommand = nullptr;
        }
        if (host->Size >= SALLY_ACTION_HOST_V1_PANEL_SIZE)
        {
            candidate->Host.CaptureMainPanelOrigin = host->CaptureMainPanelOrigin;
            candidate->Host.InvokeMainPanelOrigin = host->InvokeMainPanelOrigin;
            if (!candidate->Host.CaptureMainPanelOrigin || !candidate->Host.InvokeMainPanelOrigin)
                candidate->Host.CaptureMainPanelOrigin = nullptr, candidate->Host.InvokeMainPanelOrigin = nullptr;
        }
        if (host->Size >= SALLY_ACTION_HOST_V1_COMMAND_SIZE && candidate->Host.CaptureMainPanelOrigin)
            candidate->Host.InvokeMainPanelCommand = host->InvokeMainPanelCommand;
        if (host->Size >= SALLY_ACTION_HOST_V1_DESTINATION_SIZE && host->CaptureDestination && host->ReadDestination && host->CompleteDestination)
        {
            candidate->Host.CaptureDestination = host->CaptureDestination;
            candidate->Host.ReadDestination = host->ReadDestination;
            candidate->Host.CompleteDestination = host->CompleteDestination;
        }
        if (host->Size >= SALLY_ACTION_HOST_V1_OUTCOME_SIZE) candidate->Host.ReportOperationOmission = host->ReportOperationOmission;
        candidate->Host.Size = sizeof(candidate->Host);
        candidate->Connection = connection;
        {
            std::lock_guard<std::mutex> lock(ConnectionMutex);
            if (Connection)
                return SALLY_ACTION_UNAVAILABLE;
            Connection = std::move(candidate);
        }
        plugin->Size = sizeof(*plugin);
        plugin->Version = SALLY_ACTIONS_ABI_V1;
        plugin->UserData = nullptr;
        plugin->Disconnect = Disconnect;
        return SALLY_ACTION_OK;
    }
    catch (const std::bad_alloc&)
    {
        return SALLY_ACTION_OUT_OF_MEMORY;
    }
    catch (...)
    {
        return SALLY_ACTION_INTERNAL_ERROR;
    }
}
}
