// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <functional>
namespace winscp {
enum class DiagnosticEvent { Connecting, HostIdentity, Authentication, Connected, PacketSent, PacketReceived, CommandStarted, CommandFinished, Disconnected, Cancelled, Failed };
struct DiagnosticRecord { DiagnosticEvent event; std::uint64_t connection = 0, value = 0; };
struct LogOptions { bool enabled = false; std::filesystem::path directory; std::uint64_t maxBytes = 1024 * 1024; };
struct LogSnapshot { std::string text, error; };
class LogOutput {
public:
    virtual ~LogOutput() = default;
    virtual std::uint64_t Size() const = 0;
    virtual void Write(std::string_view) = 0;
};
std::unique_ptr<LogOutput> BeginDiagnosticFile(const std::filesystem::path&, std::string_view header, bool truncate);
class SessionLog {
public:
    static constexpr std::size_t MemoryLimit = 65536;
    static constexpr const char* Header = "Sally WinSCP diagnostic log v1\n";
    using FileFactory = std::function<std::unique_ptr<LogOutput>(const std::filesystem::path&, std::string_view, bool)>;
    explicit SessionLog(FileFactory = {}); ~SessionLog();
    void Configure(const LogOptions&);
    LogOptions Options() const;
    void Record(DiagnosticRecord) noexcept;
    LogSnapshot Snapshot() const;
    void Clear();
private:
    struct State; std::unique_ptr<State> state_;
};
}
