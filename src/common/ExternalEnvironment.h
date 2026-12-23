// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <vector>

namespace sally::environment
{
inline constexpr const char* OriginalPrefix = "SALLY_DROP_ORIGINAL_";

inline std::vector<std::string> ExternalEnvironment(const std::vector<std::string>& current)
{
    const std::string prefix = OriginalPrefix;
    struct Restore
    {
        std::string name;
        bool set = false;
        std::string value;
    };
    std::vector<Restore> restores;
    for (const std::string& entry : current)
    {
        const size_t equals = entry.find('=');
        if (equals == std::string::npos || entry.compare(0, prefix.size(), prefix) != 0)
            continue;
        Restore r;
        r.name = entry.substr(prefix.size(), equals - prefix.size());
        const std::string recorded = entry.substr(equals + 1);
        if (r.name.empty())
            continue;
        if (recorded.compare(0, 4, "set:") == 0)
        {
            r.set = true;
            r.value = recorded.substr(4);
        }
        else if (recorded != "unset")
            continue;
        restores.push_back(std::move(r));
    }
    if (restores.empty())
        return current;
    std::vector<std::string> child;
    child.reserve(current.size());
    for (const std::string& entry : current)
    {
        if (entry.compare(0, prefix.size(), prefix) == 0)
            continue;
        const size_t equals = entry.find('=');
        const std::string name = equals == std::string::npos ? entry : entry.substr(0, equals);
        bool restored = false;
        for (const Restore& r : restores)
            if (r.name == name)
                restored = true;
        if (!restored)
            child.push_back(entry);
    }
    for (const Restore& r : restores)
        if (r.set)
            child.push_back(r.name + "=" + r.value);
    return child;
}
}
