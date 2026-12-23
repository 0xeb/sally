// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CommandShellSettings.h"

#include <cwctype>

namespace Sally::ShellProfiles
{
    namespace
    {
        std::wstring ValueName(size_t slot, const wchar_t* suffix)
        {
            return L"Command Shell Shortcut " + std::to_wstring(slot + 1) + suffix;
        }

        bool SameText(const std::wstring& left, const std::wstring& right)
        {
            if (left.size() != right.size())
                return false;
            for (size_t i = 0; i < left.size(); ++i)
                if (std::towlower(static_cast<wint_t>(left[i])) != std::towlower(static_cast<wint_t>(right[i])))
                    return false;
            return true;
        }
    }

    Shortcuts EmptyShortcuts()
    {
        Shortcuts result;
        for (auto& target : result)
            target.kind = ShellTargetKind::Unassigned;
        return result;
    }

    ShellTargetKind DefaultKind()
    {
#ifdef _WIN32
        return ShellTargetKind::ComSpec;
#else
        return ShellTargetKind::SystemTerminal;
#endif
    }

    ShellTarget DefaultTarget()
    {
        ShellTarget target;
        target.kind = DefaultKind();
        return target;
    }

    bool PersistableKind(DWORD kind)
    {
#ifdef _WIN32
        return kind <= static_cast<DWORD>(ShellTargetKind::WindowsTerminalProfile);
#else
        return kind == static_cast<DWORD>(ShellTargetKind::SystemTerminal) || kind == static_cast<DWORD>(ShellTargetKind::Terminal);
#endif
    }

    bool NamedKind(ShellTargetKind kind)
    {
        return kind == ShellTargetKind::WindowsTerminalProfile || kind == ShellTargetKind::Terminal;
    }

    bool SameTarget(const ShellTarget& left, const ShellTarget& right)
    {
        if (left.kind != right.kind)
            return false;
        if (!NamedKind(left.kind))
            return true;
        if (!left.profileGuid.empty() || !right.profileGuid.empty())
            return !left.profileGuid.empty() && !right.profileGuid.empty() && SameText(left.profileGuid, right.profileGuid);
        return SameText(left.profileName, right.profileName);
    }

    int ShortcutForKey(unsigned key, bool control, bool shift, bool alt)
    {
        if (key != NumpadDivideKey || static_cast<int>(control) + static_cast<int>(shift) + static_cast<int>(alt) != 1)
            return -1;
        return control ? 0 : shift ? 1
                                   : 2;
    }

    WORD ShortcutHotKey(size_t slot, bool extended)
    {
        if (slot >= std::tuple_size<Shortcuts>::value)
            return 0;
        unsigned modifiers = slot == 0 ? HotKeyControl : slot == 1 ? HotKeyShift
                                                                   : HotKeyAlt;
        if (extended)
            modifiers |= HotKeyExtended;
        return static_cast<WORD>(NumpadDivideKey | (modifiers << 8));
    }

    ShellTarget LoadDefaultTarget(IRegistry* registry, HKEY key)
    {
        ShellTarget target = DefaultTarget();
        if (registry == nullptr)
            return target;
        DWORD kind = 0;
        if (registry->GetDWord(key, L"Command Shell Kind", kind).success && PersistableKind(kind))
            target.kind = static_cast<ShellTargetKind>(kind);
        std::wstring value;
        if (registry->GetString(key, L"Command Shell Profile GUID", value).success)
            target.profileGuid = value;
        if (registry->GetString(key, L"Command Shell Profile Name", value).success)
            target.profileName = value;
        return target;
    }

    RegistryResult SaveDefaultTarget(IRegistry* registry, HKEY key, const ShellTarget& target)
    {
        if (registry == nullptr)
            return RegistryResult::Error(ERROR_INVALID_HANDLE);
        auto result = registry->SetDWord(key, L"Command Shell Kind", static_cast<DWORD>(target.kind));
        if (result.success)
            result = registry->SetString(key, L"Command Shell Profile GUID", target.profileGuid.c_str());
        if (result.success)
            result = registry->SetString(key, L"Command Shell Profile Name", target.profileName.c_str());
        return result;
    }

    Shortcuts LoadShortcuts(IRegistry* registry, HKEY key)
    {
        Shortcuts result = EmptyShortcuts();
        if (registry == nullptr)
            return result;
        for (size_t slot = 0; slot < result.size(); ++slot)
        {
            DWORD kind = static_cast<DWORD>(ShellTargetKind::Unassigned);
            if (!registry->GetDWord(key, ValueName(slot, L" Kind").c_str(), kind).success || !PersistableKind(kind))
                continue;
            ShellTarget target;
            target.kind = static_cast<ShellTargetKind>(kind);
            if (NamedKind(target.kind))
            {
                const auto guid = registry->GetString(key, ValueName(slot, L" GUID").c_str(), target.profileGuid);
                const auto name = registry->GetString(key, ValueName(slot, L" Name").c_str(), target.profileName);
                if ((!guid.success && guid.errorCode != ERROR_FILE_NOT_FOUND) ||
                    (!name.success && name.errorCode != ERROR_FILE_NOT_FOUND) ||
                    (target.profileGuid.empty() && target.profileName.empty()))
                    continue;
            }
            result[slot] = std::move(target);
        }
        return result;
    }

    RegistryResult SaveShortcuts(IRegistry* registry, HKEY key, const Shortcuts& shortcuts)
    {
        if (registry == nullptr)
            return RegistryResult::Error(ERROR_INVALID_HANDLE);
        for (size_t slot = 0; slot < shortcuts.size(); ++slot)
        {
            const auto& target = shortcuts[slot];
            auto result = registry->SetDWord(key, ValueName(slot, L" Kind").c_str(), static_cast<DWORD>(target.kind));
            if (!result.success)
                return result;
            result = registry->SetString(key, ValueName(slot, L" GUID").c_str(), target.profileGuid.c_str());
            if (!result.success)
                return result;
            result = registry->SetString(key, ValueName(slot, L" Name").c_str(), target.profileName.c_str());
            if (!result.success)
                return result;
        }
        return RegistryResult::Ok();
    }
}
