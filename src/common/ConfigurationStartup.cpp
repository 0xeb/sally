// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ConfigurationStartup.h"

#include <algorithm>
#include <cwctype>

namespace sally::config
{

namespace
{
const wchar_t* const kSaveInProgress = L"Save In Progress";
const wchar_t* const kCopyIsOk = L"Copy Is OK";
const wchar_t* const kConfigurationKey = L"Configuration";
const wchar_t* const kBackupSuffix = L".backup.63A7CD13";       // the suffix keeps the name from matching a user's
const wchar_t* const kCorruptedSuffix = L".corrupted.63A7CD13"; // (as native's)
} // namespace

bool RenameRegistryKey(IRegistry& registry, HKEY key, const wchar_t* name, const wchar_t* newName)
{
    // native's MyRegRenameKey: the target must not exist; the source copied into it, then deleted
    HKEY newKey = NULL;
    if (registry.OpenKeyRead(key, newName, newKey).success)
    {
        registry.CloseKey(newKey);
        return false;
    }
    if (!registry.CreateKey(key, newName, newKey).success)
        return false;
    const bool copied = registry.CopyTree(key, name, newKey).success;
    registry.CloseKey(newKey);
    if (copied)
        registry.DeleteKeyRecursive(key, name);
    return copied;
}

StartupChoice FindLatestConfiguration(IRegistry& registry, const std::vector<std::wstring>& roots,
                                      const StartupQuestions& questions)
{
    auto enter = [&] { if (questions.enter) questions.enter(); };
    auto leave = [&] { if (questions.leave) questions.leave(); };
    StartupChoice choice;
    if (roots.empty())
        return choice;
    enter();
    // the shutdown backup: valid when marked "Copy Is OK", else deleted as never made
    const std::wstring backup = roots[0] + kBackupSuffix;
    HKEY backupKey = NULL;
    bool backupFound = registry.OpenKeyRead(HKEY_CURRENT_USER, backup.c_str(), backupKey).success;
    if (backupFound)
    {
        DWORD copyIsOk = 0;
        const bool ok = registry.GetDWord(backupKey, kCopyIsOk, copyIsOk).success;
        registry.CloseKey(backupKey);
        if (!ok)
        {
            registry.DeleteKeyRecursive(HKEY_CURRENT_USER, backup.c_str());
            backupFound = false;
        }
    }
    std::vector<int> offered;
    for (size_t index = 0; index < roots.size();)
    {
        const std::wstring& root = roots[index];
        HKEY rootKey = NULL;
        bool rootFound = registry.OpenKeyRead(HKEY_CURRENT_USER, root.c_str(), rootKey).success;
        DWORD saveInProgress = 0;
        if (rootFound && registry.GetDWord(rootKey, kSaveInProgress, saveInProgress).success)
        { // a save cut off: this configuration is damaged
            rootFound = false;
            registry.CloseKey(rootKey);
            if (index == 0 && backupFound) // the backup stands in, without a word
            {
                const std::wstring corrupted = root + kCorruptedSuffix;
                registry.DeleteKeyRecursive(HKEY_CURRENT_USER, corrupted.c_str()); // one kept damaged copy is enough
                if (RenameRegistryKey(registry, HKEY_CURRENT_USER, root.c_str(), corrupted.c_str()) &&
                    RenameRegistryKey(registry, HKEY_CURRENT_USER, backup.c_str(), root.c_str()))
                {
                    backupFound = false;
                    HKEY made = NULL;
                    if (registry.CreateKey(HKEY_CURRENT_USER, root.c_str(), made).success)
                    {
                        registry.DeleteValue(made, kCopyIsOk);
                        registry.CloseKey(made);
                    }
                    continue; // the same root again, now the backup's
                }
            }
            if (index == 0) // this version's: the user removes it or exits (older ones are just not offered)
            {
                leave();
                if (!questions.removeDamaged || !questions.removeDamaged(root))
                {
                    choice.exit = true;
                    return choice;
                }
                enter();
                HKEY damaged = NULL;
                if (registry.OpenKeyReadWrite(HKEY_CURRENT_USER, root.c_str(), damaged).success)
                {
                    if (questions.clearKey)
                        questions.clearKey(damaged);
                    registry.CloseKey(damaged);
                    registry.DeleteKeyRecursive(HKEY_CURRENT_USER, root.c_str());
                }
            }
        }
        HKEY configuration = NULL;
        const bool configurationFound =
            rootFound && registry.OpenKeyRead(rootKey, kConfigurationKey, configuration).success;
        if (rootFound)
            registry.CloseKey(rootKey);
        if (index == 0 && backupFound) // not needed: this version's configuration is whole
        {
            registry.DeleteKeyRecursive(HKEY_CURRENT_USER, backup.c_str());
            backupFound = false;
        }
        if (configurationFound) // a key counts only with its Configuration subkey
        {
            registry.CloseKey(configuration);
            if (index == 0)
            {
                choice.load = 0;
                leave();
                return choice;
            }
            offered.push_back(static_cast<int>(index));
        }
        index++;
    }
    leave();
    if (!offered.empty())
    {
        int load = offered.front();
        std::vector<int> remove;
        if (!questions.welcome || !questions.welcome(offered, load, remove))
        {
            choice.exit = true;
            return choice;
        }
        choice.load = load;
        choice.remove = remove;
    }
    return choice;
}

std::wstring FindAutoImport(IRegistry& registry, const std::wstring& currentRoot)
{
    const wchar_t* const value = L"AutoImportConfig";
    auto same = [](const std::wstring& a, const std::wstring& b) {
        return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](wchar_t x, wchar_t y) {
                   return towlower(x) == towlower(y);
               });
    };
    std::wstring found;
    HKEY current = NULL;
    if (registry.OpenKeyRead(HKEY_CURRENT_USER, currentRoot.c_str(), current).success)
    {
        std::wstring name;
        const size_t cut = currentRoot.find_last_of(L'\\');
        if (registry.GetString(current, value, name).success && cut != std::wstring::npos)
        {
            for (int rounds = 0; rounds <= 50; rounds++)
            {
                const std::wstring candidate = currentRoot.substr(0, cut + 1) + name;
                HKEY old = NULL;
                if (same(candidate, currentRoot) || !registry.OpenKeyRead(HKEY_CURRENT_USER, candidate.c_str(), old).success)
                    break;
                const bool follows = registry.GetString(old, value, name).success;
                DWORD saving = 0;
                HKEY configuration = NULL;
                if (!follows && !registry.GetDWord(old, L"Save In Progress", saving).success &&
                    registry.OpenKeyRead(old, L"Configuration", configuration).success)
                {
                    registry.CloseKey(configuration);
                    found = candidate;
                }
                registry.CloseKey(old);
                if (!follows)
                    break;
            }
        }
        registry.CloseKey(current);
    }
    HKEY writable = NULL;
    if (found.empty() && registry.OpenKeyReadWrite(HKEY_CURRENT_USER, currentRoot.c_str(), writable).success)
    {
        registry.DeleteValue(writable, value); // pointing nowhere valid, it makes no sense here
        registry.CloseKey(writable);
    }
    return found;
}

} // namespace sally::config
