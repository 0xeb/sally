// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/IRegistry.h"
#include "common/security/CredentialRewriteJournal.h"

#include <string>

namespace sally::security
{
inline constexpr const wchar_t* CredentialJournalValue = L"Credential Rewrite Journal";

struct RegistryKeyOwner
{
    IRegistry& Registry;
    HKEY Key;
    ~RegistryKeyOwner() { Registry.CloseKey(Key); }
};

inline RegistryResult ReadCredentialJournal(IRegistry& registry, const std::wstring& path, CredentialJournalSnapshot& snapshot)
{
    HKEY key = nullptr;
    auto result = registry.OpenKeyRead(HKEY_CURRENT_USER, path.c_str(), key);
    if (result.notFound())
    {
        snapshot = {};
        return RegistryResult::Ok();
    }
    if (!result.success)
        return result;
    RegistryKeyOwner owner{registry, key};
    CredentialJournalSnapshot candidate;
    RegValueType type = RegValueType::None;
    DWORD size = 0;
    result = registry.ReadValue(key, CredentialJournalValue, type, nullptr, size);
    if (result.notFound())
        result = RegistryResult::Ok();
    else if (result.success && type != RegValueType::Binary)
        result = RegistryResult::Error(ERROR_INVALID_DATA);
    else if (result.success)
    {
        candidate.Present = true;
        for (;;)
        {
            candidate.Bytes.resize(size);
            DWORD actual = size;
            result = registry.ReadValue(key, CredentialJournalValue, type, candidate.Bytes.data(), actual);
            if (result.errorCode == ERROR_MORE_DATA && actual > size)
            {
                size = actual;
                continue;
            }
            if (result.success && (type != RegValueType::Binary || actual != size))
                result = RegistryResult::Error(ERROR_INVALID_DATA);
            break;
        }
    }
    if (result.success)
        snapshot = std::move(candidate);
    return result;
}

inline RegistryResult ReplaceCredentialJournal(IRegistry& registry, const std::wstring& path, const CredentialJournalSnapshot& expected,
                                               const CredentialBytes& replacement)
{
    CredentialJournalSnapshot observed;
    auto result = ReadCredentialJournal(registry, path, observed);
    if (!result.success)
        return result;
    if (observed.Present != expected.Present || observed.Bytes != expected.Bytes)
        return RegistryResult::Error(ERROR_REVISION_MISMATCH);
    HKEY key = nullptr;
    result = registry.CreateKey(HKEY_CURRENT_USER, path.c_str(), key);
    if (!result.success)
        return result;
    RegistryKeyOwner owner{registry, key};
    result = registry.SetBinary(key, CredentialJournalValue, replacement.data(), replacement.size());
    return result.success ? registry.FlushKey(key) : result;
}
}
