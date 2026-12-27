// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace sally::diagnostics
{
inline constexpr unsigned ReportSchema = 1;
inline constexpr unsigned ActionCapacity = 32;
enum class Activity : unsigned { Command = 1, ViewerOpen, ViewerClose, PluginLoad, PluginReady, TransferStart, TransferEnd };

struct ActivityHistory
{
    std::atomic<std::uint32_t> next{0};
    std::array<std::atomic<std::uint64_t>, ActionCapacity> entries{};
};
inline ActivityHistory localHistory;
inline std::atomic<ActivityHistory*> activeHistory{&localHistory};
static_assert(std::atomic<std::uint64_t>::is_always_lock_free, "Crash history must be lock-free");
inline void RecordActivity(Activity activity, std::uint16_t command = 0) noexcept
{
    auto* history = activeHistory.load(std::memory_order_acquire);
    const auto sequence = history->next.fetch_add(1, std::memory_order_relaxed) + 1;
    const auto event = (static_cast<std::uint64_t>(sequence) << 32) |
                       (static_cast<std::uint32_t>(activity) << 16) | command;
    history->entries[(sequence - 1) % ActionCapacity].store(event, std::memory_order_release);
}
std::vector<std::string> RecentActions(const ActivityHistory& history);

struct RuntimeContext
{
    std::uint32_t schema = ReportSchema;
    char build[128]{};
    char frontend[16]{};
    ActivityHistory history;
};

struct Frame { std::string module, offset, symbolId; };
struct Module { std::string name, symbolId; };
struct Report
{
    std::string id, created, version, build, frontend, os, architecture;
    std::string kind = "crash", exception, access, faultAddress, faultModule, faultOffset;
    std::string stackStatus = "unavailable", stackReason = "not captured";
    std::string dumpStatus = "unavailable", dumpReason = "not captured";
    std::vector<Frame> frames;
    std::vector<Module> modules;
    std::vector<std::string> actions;
    std::vector<std::string> applicationTrace;
};
enum class Repeatability { Unanswered, Yes, No, Unknown };
enum class Disposition { Pending, Prepared, BrowserOpened, Submitted };
struct Context
{
    std::string description;
    bool unknownAction = false;
    Repeatability repeatability = Repeatability::Unanswered;
    Disposition disposition = Disposition::Pending;
    bool deferred = false;
};

std::string NewReportId();
std::string UtcNow();
std::string BuildIdentity();
std::string SafeToken(std::string text, std::size_t limit = 160);
std::string ModuleBasename(std::string text);
bool ContextComplete(const Context& context);
std::string RepeatabilityName(Repeatability value);
std::string PublicJson(const Report& report, const Context& context = {});
std::string PublicText(const Report& report, const Context& context = {});
bool ParsePublicJson(const std::string& json, Report& report, Context* context = nullptr);
bool ReadReport(const std::filesystem::path& base, Report& report, Context* context = nullptr);
bool SaveReport(const std::filesystem::path& base, const Report& report, const Context& context = {}, std::string* error = nullptr);
bool SaveContext(const std::filesystem::path& base, const Context& context, std::string* error = nullptr);
Context ReadContext(const std::filesystem::path& base);
std::vector<std::filesystem::path> PendingReports(const std::filesystem::path& folder);
bool DiscardReport(const std::filesystem::path& base, std::string* error = nullptr);
bool CreatePrivateArchive(const std::filesystem::path& base, std::string* error = nullptr);
std::filesystem::path WithSuffix(const std::filesystem::path& base, const char* suffix);
std::string GitHubAddress(const Report& report);
}
