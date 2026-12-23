// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IRegistry.h"

#include <cstring>
#include <functional>
#include <new>
#include <string>
#include <vector>

struct RunPolicies
{
    DWORD noRun = 0;
    DWORD restrictRun = 0;
    DWORD disallowRun = 0;
    std::vector<std::wstring> restrictRunList;
    std::vector<std::wstring> disallowRunList;
    DWORD noNetConnectDisconnect = 0;

    bool Restricted() const { return restrictRun != 0 || disallowRun != 0; }
};

using RunPolicyNamesEqual = std::function<bool(const std::wstring&, const std::wstring&)>;

inline std::wstring RunPolicyFileName(const std::wstring& fileName, const wchar_t* separators)
{
    const size_t slash = fileName.find_last_of(separators);
    size_t start = slash == std::wstring::npos ? 0 : slash + 1;
    while (start < fileName.size() && fileName[start] == L' ')
        start++;
    std::wstring name = fileName.substr(start);
    while (!name.empty() && name.back() == L' ')
        name.pop_back();
    return name;
}

inline bool RunPolicyCanRun(const RunPolicies& policies, const std::wstring& fileName, const wchar_t* separators,
                            const RunPolicyNamesEqual& equal)
{
    const std::wstring name = RunPolicyFileName(fileName, separators);
    auto listed = [&](const std::vector<std::wstring>& list) {
        for (const std::wstring& entry : list)
            if (equal(entry, name))
                return true;
        return false;
    };
    if (policies.disallowRun != 0 && listed(policies.disallowRunList))
        return false;
    if (policies.restrictRun != 0 && !listed(policies.restrictRunList))
        return false;
    return true;
}

inline bool RunPolicyAllows(const RunPolicies& policies, const std::wstring& program, const wchar_t* separators,
                            const RunPolicyNamesEqual& equal)
{
    return policies.noRun == 0 && (!policies.Restricted() || RunPolicyCanRun(policies, program, separators, equal));
}

namespace run_policies_detail
{
inline void ReadValue(IRegistry& registry, HKEY key, const wchar_t* name, DWORD& value)
{
    RegValueType type = RegValueType::None;
    std::vector<uint8_t> data;
    if (registry.GetValue(key, name, type, data).success && data.size() <= sizeof(DWORD) && !data.empty())
        std::memcpy(&value, data.data(), data.size());
}

inline bool ReadList(IRegistry& registry, const wchar_t* keyName, std::vector<std::wstring>& list)
{
    HKEY key = nullptr;
    if (!registry.OpenKeyRead(HKEY_CURRENT_USER, keyName, key).success)
        return true;
    bool ok = true;
    try
    {
        std::vector<std::wstring> names;
        if (registry.EnumValues(key, names).success)
            for (const std::wstring& name : names)
            {
                std::wstring program;
                if (registry.GetString(key, name.c_str(), program).success)
                    list.push_back(program);
            }
    }
    catch (const std::bad_alloc&)
    {
        ok = false;
    }
    registry.CloseKey(key);
    return ok;
}
}

inline RunPolicies LoadRunPolicies(IRegistry& registry, const wchar_t* explorerKey, const wchar_t* restrictRunKey,
                                   const wchar_t* disallowRunKey)
{
    RunPolicies policies;
    HKEY key = nullptr;
    if (!registry.OpenKeyRead(HKEY_CURRENT_USER, explorerKey, key).success)
        return policies;
    run_policies_detail::ReadValue(registry, key, L"NoRun", policies.noRun);
    run_policies_detail::ReadValue(registry, key, L"NoNetConnectDisconnect", policies.noNetConnectDisconnect);
    run_policies_detail::ReadValue(registry, key, L"RestrictRun", policies.restrictRun);
    if (policies.restrictRun && !run_policies_detail::ReadList(registry, restrictRunKey, policies.restrictRunList))
        policies.restrictRun = 0;
    run_policies_detail::ReadValue(registry, key, L"DisallowRun", policies.disallowRun);
    if (policies.disallowRun && !run_policies_detail::ReadList(registry, disallowRunKey, policies.disallowRunList))
        policies.disallowRun = 0;
    registry.CloseKey(key);
    return policies;
}
