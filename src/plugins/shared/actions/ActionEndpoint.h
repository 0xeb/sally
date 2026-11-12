// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "ActionConnection.h"
#include <string>

namespace sally::plugin_actions
{
// Each instance belongs to its dialog's UI thread. SDK callback data has a
// separate lifetime: closing clears the target before unregistering, and a
// queued unregister retains the callback cell until its owner thread drains it.
class ActionEndpoint
{
public:
    ActionEndpoint();
    ~ActionEndpoint();
    ActionEndpoint(const ActionEndpoint&) = delete;
    ActionEndpoint& operator=(const ActionEndpoint&) = delete;
    bool Initialize(std::shared_ptr<const ActionConnection> connection, HWND window,
        const wchar_t* context, void* target, SallyActionCaptureV1 capture,
        SallyActionQueryCallbackV1 query, SallyActionExecuteV1 execute,
        SallyActionBindingsChangedV1 changed = nullptr);
    void Close() noexcept;
    // SDK Disconnect runs only after every endpoint callback has drained.
    static void ConnectionDisconnected(std::uint64_t connection) noexcept;
    bool Connected() const { return Connection != nullptr; }
    bool Ready() const;
    std::uint64_t Token() const noexcept;
    bool SetContext(const wchar_t* context);
    bool Capture(std::uint32_t source, SallyActionOriginV1& origin) const;
    SallyActionStatusV1 Invoke(const wchar_t* action, const SallyActionOriginV1& origin) const;
    bool HandleKey(WPARAM key, LPARAM flags, bool protectedInput, bool composing) const;
    std::wstring Shortcut(const wchar_t* action, const wchar_t* context = nullptr) const;

private:
    struct Cell;
    struct Retired;
    static Retired& Retirements();
    static void Retain(Cell* cell) noexcept;
    static void DrainRetired() noexcept;
    std::shared_ptr<const ActionConnection> Connection;
    std::unique_ptr<Cell> Callbacks;
    std::wstring Context;
};
}
