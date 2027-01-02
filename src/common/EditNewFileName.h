// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IRegistry.h"
#include "NewDirectory.h"
#include "texts.rh2"

#include <cstdint>
#include <string>

inline constexpr const wchar_t* EditNewFileUseDefaultValue = L"Edit New File Use Default";
inline constexpr const wchar_t* EditNewFileDefaultValue = L"Edit New File Default";

inline bool SalWriteEditNewFileDefault(IRegistry& registry, HKEY configKey, bool useDefault, const std::wstring& defaultName)
{
    if (configKey == nullptr)
        return false;
    const bool wroteUse = registry.SetDWord(configKey, EditNewFileUseDefaultValue, useDefault ? 1u : 0u).success;
    const bool wroteName = registry.SetString(configKey, EditNewFileDefaultValue, defaultName.c_str()).success;
    return wroteUse && wroteName;
}

inline bool SalPersistEditNewFileDefault(IRegistry& registry, const wchar_t* rootPath, bool useDefault, const std::wstring& defaultName)
{
    if (rootPath == nullptr || *rootPath == L'\0')
        return false;
    const std::wstring configPath = std::wstring(rootPath) + L"\\Configuration";
    HKEY configKey = nullptr;
    if (!registry.CreateKey(HKEY_CURRENT_USER, configPath.c_str(), configKey).success)
        return false;
    const bool ok = SalWriteEditNewFileDefault(registry, configKey, useDefault, defaultName);
    registry.CloseKey(configKey);
    return ok;
}

enum class EditNewFocus
{
    None,
    File,
    Directory
};

inline std::wstring EditNewSuggestion(bool useDefault, const std::wstring& savedDefault, EditNewFocus focus,
                                      const std::wstring& name, const std::wstring& defaultText)
{
    if (useDefault)
        return savedDefault;
    if (focus == EditNewFocus::File)
    {
        const std::size_t dot = name.rfind(L'.');
        if (dot != std::wstring::npos && dot > 0)
            return name.substr(0, dot) + L"-new" + name.substr(dot);
        return name + L"-new";
    }
    if (focus == EditNewFocus::Directory && name != L"..")
        return name + L"-new.txt";
    return defaultText;
}

inline int EditNewSelectionEnd(bool selectAll, const std::wstring& offered)
{
    if (selectAll)
        return -1;
    const std::size_t dot = offered.rfind(L'.');
    return dot != std::wstring::npos && dot > 0 ? static_cast<int>(dot) : -1;
}

inline std::uint32_t EditNewDefaultProblem(PathFlavor flavor, const std::wstring& value, const std::wstring& folder)
{
    if (value.empty())
        return IDS_EMPTYNAMENOTALLOWED;
    std::wstring name = value;
    NewDirectoryNormalize(flavor, name);
    name.resize(std::wcslen(name.c_str()));
    if (name.empty() || name.back() == PathSeparator(flavor) ||
        (flavor == PathFlavor::Windows && name.find_first_of(L"<>\"|?*\r\n\t") != std::wstring::npos))
        return IDS_PATHISINVALID;
    NewDirectoryPlan plan;
    if (!NewDirectoryPrepare(flavor, name, folder.c_str(), plan, nullptr, [](wchar_t) { return std::wstring(); }) ||
        NewDirectoryLeafInvalid(flavor, plan.fullPath.c_str()))
        return IDS_PATHISINVALID;
    return 0;
}
