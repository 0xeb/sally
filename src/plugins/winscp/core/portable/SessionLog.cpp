// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SessionLog.h"
#include <chrono>
#include <deque>
#include <mutex>
#include <stdexcept>
namespace winscp {
struct SessionLog::State {
    mutable std::mutex mutex; LogOptions options; std::deque<std::string> rows;
    std::size_t bytes = 0; unsigned slot = 0; std::unique_ptr<LogOutput> output; std::string error;
    FileFactory open;
};
SessionLog::SessionLog(FileFactory factory) : state_(std::make_unique<State>()) { state_->open = std::move(factory); }
SessionLog::~SessionLog() = default;
void SessionLog::Configure(const LogOptions& options)
{
    if (options.maxBytes < 1024 || options.maxBytes > 16 * 1024 * 1024) throw std::invalid_argument("Diagnostic file size must be between 1 and 16384 KiB");
    if (options.directory.u8string().find('\0') != std::string::npos || (options.enabled && (!options.directory.is_absolute() || options.directory.empty())))
        throw std::invalid_argument("Choose an absolute diagnostic log folder");
    auto staged = options;
    if (options.enabled && !state_->open) throw std::invalid_argument("A diagnostic file adapter is required");
    std::lock_guard lock(state_->mutex); state_->options = std::move(staged); state_->output.reset(); state_->slot = 0; state_->error.clear();
}
LogOptions SessionLog::Options() const { std::lock_guard lock(state_->mutex); return state_->options; }
void SessionLog::Record(DiagnosticRecord record) noexcept
{
    try {
        static constexpr const char* events[] = {"SSH connecting", "Host identity observed", "Authentication requested", "SSH connected", "SFTP packet sent", "SFTP packet received", "Remote command started", "Remote command finished", "SSH disconnected", "Operation cancelled", "Operation failed"};
        const auto event = static_cast<unsigned>(record.event);
        if (event >= std::size(events)) return;
        const auto time = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        const auto row = std::to_string(time) + " connection=" + std::to_string(record.connection) + " " + events[event] + " value=" + std::to_string(record.value) + '\n';
        std::lock_guard lock(state_->mutex); auto& state = *state_;
        state.rows.push_back(row); state.bytes += row.size();
        while (state.bytes > MemoryLimit) { state.bytes -= state.rows.front().size(); state.rows.pop_front(); }
        if (!state.options.enabled || !state.error.empty()) return;
        try {
            const auto name = [&] { return state.options.directory / ("sally-winscp-" + std::to_string(state.slot) + ".log"); };
            if (!state.output) state.output = state.open(name(), Header, false);
            if (state.output->Size() + row.size() > state.options.maxBytes) {
                state.output.reset(); state.slot = (state.slot + 1) % 3; state.output = state.open(name(), Header, true);
            }
            state.output->Write(row);
        } catch (const std::exception& error) { state.output.reset(); state.error = error.what(); }
    } catch (...) {}
}
LogSnapshot SessionLog::Snapshot() const
{
    std::lock_guard lock(state_->mutex); LogSnapshot value; value.text.reserve(state_->bytes);
    for (const auto& row : state_->rows) value.text += row;
    value.error = state_->error; return value;
}
void SessionLog::Clear() { std::lock_guard lock(state_->mutex); state_->rows.clear(); state_->bytes = 0; }
}
