// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <iosfwd>
#include <string>
#include <vector>

namespace sally::qt
{
class QtLifecycleTrace
{
public:
    void Add(std::string phase);
    void Write(std::ostream& output) const;

private:
    std::vector<std::string> phases_;
};
}
