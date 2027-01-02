// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IRegistry.h"

#include <functional>
#include <string>
#include <vector>

namespace sally::config
{

bool RenameRegistryKey(IRegistry& registry, HKEY key, const wchar_t* name, const wchar_t* newName);

struct StartupQuestions
{
    std::function<bool(const std::wstring& root)> removeDamaged;
    std::function<int(const std::wstring& oldName)> upgradeOverExisting;
    std::function<bool(const std::vector<int>& offered, int& load, std::vector<int>& remove)> welcome;
    std::function<void()> enter, leave;
    std::function<void(HKEY key)> clearKey;
};

struct StartupChoice
{
    bool exit = false;
    int load = -1;
    std::vector<int> remove;
};

StartupChoice FindLatestConfiguration(IRegistry& registry, const std::vector<std::wstring>& roots,
                                      const StartupQuestions& questions);

std::wstring FindAutoImport(IRegistry& registry, const std::wstring& currentRoot);

}
