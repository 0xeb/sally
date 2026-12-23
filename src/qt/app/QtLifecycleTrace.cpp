// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtLifecycleTrace.h"

#include <ostream>
#include <utility>

namespace sally::qt
{
void QtLifecycleTrace::Add(std::string phase)
{
    phases_.push_back(std::move(phase));
}

void QtLifecycleTrace::Write(std::ostream& output) const
{
    for (const std::string& phase : phases_)
    {
        output << phase << '\n';
    }
}
}
