// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// Shared Find search-runner contracts composing FindLog, FindIgnore, FindContent,
// FindDirectoryWalk, and FindResultPersistence across native Sally and the Qt frontend.

#include "FindContent.h"
#include "FindWalk.h"
#include "FindIgnore.h"
#include "FindLog.h"
#include "FindResultPersistence.h"

namespace sally::find
{

struct FindRunSummary
{
    std::uint64_t foundItems = 0;
    int errorCount = 0;
    int infoCount = 0;
    int skippedLogItems = 0;
    bool stopped = false;

    static FindRunSummary FromLog(std::uint64_t found, const FindLog& log, bool wasStopped)
    {
        FindRunSummary s;
        s.foundItems = found;
        s.errorCount = log.ErrorCount();
        s.infoCount = log.InfoCount();
        s.skippedLogItems = log.SkippedCount();
        s.stopped = wasStopped;
        return s;
    }
};

} // namespace sally::find
