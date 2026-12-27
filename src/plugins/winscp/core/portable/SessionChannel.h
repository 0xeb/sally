// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "SftpPacket.h"
#include <chrono>
#include <functional>
#include <optional>

namespace winscp {
class ConnectionError : public std::runtime_error { public: using std::runtime_error::runtime_error; };
class OperationCancelled : public ConnectionError
{ public: OperationCancelled() : ConnectionError("Operation cancelled") {} };
struct OperationContext
{
    std::function<bool()> cancelled;
    std::function<void(std::uint64_t)> progress;
    enum class ProgressUnit { Bytes, Items };
    struct TransferProgress {
        std::string path;
        std::uint64_t fileBytes = 0, fileSize = 0, transferredBytes = 0;
        std::optional<std::uint64_t> sourceSize;
        bool scanning = false;
        ProgressUnit unit = ProgressUnit::Bytes;
    };
    std::function<void(const TransferProgress&)> transferProgress;
};
// SecureShell's packet boundary. A protocol error, deadline or cancellation
// invalidates the connection, including every outstanding request and handle.
class SessionChannel
{
public:
    virtual ~SessionChannel() = default;
    virtual void Send(const SftpPacket&, const OperationContext& = {}) = 0;
    virtual SftpPacket Receive(const OperationContext& = {}) = 0;
    virtual bool Connected() const noexcept = 0;
    virtual std::string Identity() const { return {}; }
    virtual std::string Digest(std::string_view) const { return {}; }
    virtual void Close() noexcept = 0;
};
}
