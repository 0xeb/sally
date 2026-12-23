// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "ActionConnection.h"
#include <optional>
#include <string>
#include <utility>

namespace sally::plugin_actions
{
inline void ReportOperationOmission()
{
    const auto connection = GetConnection();
    if (connection && connection->Host.ReportOperationOmission) connection->Host.ReportOperationOmission(connection->Connection);
}

template<class T> struct OmissionGuard
{
    bool& Any; const T& Skipped;
    ~OmissionGuard() { Any |= Skipped != 0; }
};
template<class T> OmissionGuard(bool&, const T&) -> OmissionGuard<T>;

class OperationDestination
{
    std::shared_ptr<const ActionConnection> Connection;
    std::uint64_t Ticket = 0;
    std::optional<std::wstring> SuggestedPath;
    unsigned Kind = UINT32_MAX;
    bool Available = false;
public:
    OperationDestination() = default;
    explicit OperationDestination(const wchar_t* family, unsigned supported = 1, unsigned source = SALLY_ACTION_MAIN_PANEL_SOURCE, const wchar_t* fsName = L"") { Capture(family, supported, source, fsName); }
    ~OperationDestination() { Reset(); }
    OperationDestination(const OperationDestination&) = delete;
    OperationDestination& operator=(const OperationDestination&) = delete;
    OperationDestination(OperationDestination&& other) noexcept
        : Connection(std::move(other.Connection)), Ticket(std::exchange(other.Ticket, 0)), SuggestedPath(std::move(other.SuggestedPath)), Kind(other.Kind), Available(other.Available) {}
    OperationDestination& operator=(OperationDestination&& other) noexcept
    {
        if (this != &other)
        {
            Reset(); Connection = std::move(other.Connection); Ticket = std::exchange(other.Ticket, 0);
            SuggestedPath = std::move(other.SuggestedPath); Kind = other.Kind; Available = other.Available;
        }
        return *this;
    }
    bool Supported() const { return Available; }
    bool HasSuggestion() const { return SuggestedPath.has_value(); }
    std::wstring Path() const { return SuggestedPath.value_or(std::wstring{}); }
    unsigned LocationKind() const { return Kind; }
    void Capture(const wchar_t* family, unsigned supported = 1, unsigned source = SALLY_ACTION_MAIN_PANEL_SOURCE, const wchar_t* fsName = L"")
    {
        Reset(); Connection = GetConnection();
        Available = Connection && Connection->Host.CaptureDestination && Connection->Host.ReadDestination && Connection->Host.CompleteDestination;
        if (!Available) return;
        if (Connection->Host.CaptureDestination(Connection->Connection, source, Text(family), supported, Text(fsName), &Ticket) != SALLY_ACTION_OK) return;
        SallyActionDestinationBufferV1 output{}; output.Size = sizeof(output); output.Version = SALLY_ACTIONS_ABI_V1;
        auto status = Connection->Host.ReadDestination(Connection->Connection, Ticket, &output);
        if (status != SALLY_ACTION_OK && status != SALLY_ACTION_BUFFER_TOO_SMALL) return;
        if (output.Kind == UINT32_MAX) return;
        std::wstring primary(output.PrimaryRequired, wchar_t(0)), secondary(output.SecondaryRequired, wchar_t(0));
        output.Primary = reinterpret_cast<std::uint16_t*>(primary.data()); output.PrimaryCapacity = output.PrimaryRequired;
        output.Secondary = reinterpret_cast<std::uint16_t*>(secondary.data()); output.SecondaryCapacity = output.SecondaryRequired;
        if (Connection->Host.ReadDestination(Connection->Connection, Ticket, &output) != SALLY_ACTION_OK ||
            !output.PrimaryRequired || !output.SecondaryRequired || primary.back() || secondary.back()) return;
        primary.resize(output.PrimaryRequired - 1); secondary.resize(output.SecondaryRequired - 1);
        Kind = output.Kind;
        if (Kind == 2) primary += L":" + secondary;
        else if (!secondary.empty())
        {
            if (!primary.empty() && primary.back() != wchar_t(92)) primary += wchar_t(92);
            primary += secondary;
        }
        SuggestedPath = std::move(primary);
    }
    void Complete(bool fullSuccess, const std::wstring& primary, unsigned kind = 0, const std::wstring& secondary = {}) noexcept
    {
        const auto ticket = std::exchange(Ticket, 0);
        if (ticket && Connection)
            Connection->Host.CompleteDestination(Connection->Connection, ticket, fullSuccess ? 1 : 0, kind, Text(primary.c_str()), Text(secondary.c_str()));
    }
    void Reset() noexcept
    {
        Complete(false, {}); SuggestedPath.reset(); Kind = UINT32_MAX; Available = false; Connection.reset();
    }
};
}
