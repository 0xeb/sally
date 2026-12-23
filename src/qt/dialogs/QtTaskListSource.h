// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/TaskListTypes.h"

#include <QDateTime>

#include <cstdint>
#include <vector>

namespace sally::qt
{
class QtTaskListSource
{
public:
    virtual ~QtTaskListSource() = default;
    virtual std::vector<sally::tasks::TaskProcess> List() = 0;
    virtual std::uint64_t Generation() = 0;
    virtual bool Request(int pid, sally::tasks::TaskCommand command) = 0;
    virtual QDateTime StartedAt(std::uint64_t start) const = 0;
    [[noreturn]] virtual void TerminateSelf() = 0;
};
}
