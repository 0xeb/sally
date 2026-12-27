// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include "SallyUrls.h"
#include <string>
#include <string_view>
#include <vector>
#include "common/diagnostics/DiagnosticReport.h"

namespace sally::salmon
{

struct CrashSummary
{
    std::string Version;
    std::string Windows;
    std::string Architecture;
    std::string Exception;
    std::string Location;
    std::string Plugin;
    std::string LoadingPluginDll;
    std::string LoadingPluginVersion;
    std::string LoadingPluginSdk;
    std::string PluginPhase;
    bool Break = false;
    bool Manual = false;
    std::vector<std::string> Frames;
};

CrashSummary SummarizeBugReport(std::string_view report);
sally::diagnostics::Report LegacyDiagnosticReport(std::string_view report);

inline constexpr std::string_view kNewIssueAddress = Sally::Urls::NewIssueUtf8;

inline constexpr size_t kMaxIssueAddressLength = 2000;

std::string ComposeCrashIssueTitle(const CrashSummary& summary);

std::string ComposeCrashIssueBody(const CrashSummary& summary, std::string_view lastAction,
                                  int otherReports, size_t frameCount);

std::string EncodeQueryValue(std::string_view text);

std::string BuildCrashIssueAddress(const CrashSummary& summary, std::string_view lastAction,
                                   int otherReports, size_t maxLength = kMaxIssueAddressLength);

}
