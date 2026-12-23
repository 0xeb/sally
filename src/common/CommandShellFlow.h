// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "ShellTarget.h"

#include <cstddef>
#include <functional>
#include <string>
#include <utility>
#include <vector>

struct ShellChoice
{
    ShellTarget target;
    std::wstring label;
};

inline bool ShellTargetsSame(const ShellTarget& left, const ShellTarget& right,
                             const std::function<bool(const std::wstring&, const std::wstring&)>& sameText)
{
    if (left.kind != right.kind)
        return false;
    if (left.kind != ShellTargetKind::WindowsTerminalProfile && left.kind != ShellTargetKind::Terminal)
        return true;
    if (!left.profileGuid.empty() && !right.profileGuid.empty())
        return sameText(left.profileGuid, right.profileGuid);
    return sameText(left.profileName, right.profileName);
}

inline int ShellChoiceIndex(const std::vector<ShellChoice>& choices, const ShellTarget& current,
                            const std::function<bool(const std::wstring&, const std::wstring&)>& sameText)
{
    int selected = 0;
    for (size_t index = 0; index < choices.size(); index++)
        if (ShellTargetsSame(choices[index].target, current, sameText))
            selected = static_cast<int>(index);
    return selected;
}

inline std::wstring CommandShellFolder(bool diskOrArchive, const std::wstring& panelPath)
{
    return diskOrArchive ? panelPath : std::wstring();
}

enum class CommandShellCommand
{
    Open,
    OpenAsAdministrator,
    Configure,
    Target,
    Shortcut,
};

struct CommandShellServices
{
    std::function<ShellTarget()> configured;
    std::function<bool(size_t slot, ShellTarget& target)> shortcut;
    std::function<bool(const ShellTarget& requested, ShellTarget& resolved)> resolve;
    std::function<void(bool shortcut)> showUnavailable;
    std::function<void()> configure;
    std::function<bool(const ShellTarget&)> allowed;
    std::function<void()> showPolicyError;
    std::function<void()> prepare;
    std::function<bool(const ShellTarget&, bool administrator, DWORD& error)> launch;
    std::function<void(DWORD error)> showLaunchError;
};

struct CommandShellStep
{
    bool configured = false;
    ShellTarget target;
    bool launched = false;
};

namespace command_shell_detail
{
    constexpr DWORD CancelledError = 1223;

    inline bool Launch(const ShellTarget& target, bool administrator, const CommandShellServices& s)
    {
        if (!s.allowed(target))
        {
            s.showPolicyError();
            return false;
        }
        if (s.prepare)
            s.prepare();
        DWORD error = 0;
        if (!s.launch(target, administrator, error))
        {
            if (!administrator || error != CancelledError)
                s.showLaunchError(error);
            return false;
        }
        return true;
    }
}

inline CommandShellStep RunCommandShell(CommandShellCommand command, const ShellTarget& requested, size_t slot,
                                        const CommandShellServices& s)
{
    CommandShellStep step;
    ShellTarget target;
    switch (command)
    {
    case CommandShellCommand::Configure:
        if (s.configure)
            s.configure();
        step.configured = true;
        return step;
    case CommandShellCommand::Shortcut:
        if (!s.shortcut || !s.shortcut(slot, target) || target.kind == ShellTargetKind::Unassigned)
            return step;
        break;
    case CommandShellCommand::Target:
        target = requested;
        break;
    case CommandShellCommand::Open:
    case CommandShellCommand::OpenAsAdministrator:
        target = s.configured();
        break;
    }
    ShellTarget resolved;
    if (!s.resolve(target, resolved))
    {
        s.showUnavailable(command == CommandShellCommand::Shortcut);
        return step;
    }
    const bool configured = command == CommandShellCommand::Open || command == CommandShellCommand::OpenAsAdministrator;
    step.target = configured ? std::move(resolved) : std::move(target);
    step.launched = command_shell_detail::Launch(step.target, command == CommandShellCommand::OpenAsAdministrator, s);
    return step;
}

struct ShellSlotRows
{
    std::vector<ShellChoice> rows;
    int selected = 0;
};

inline ShellSlotRows KeyboardShellRows(bool optional, const std::vector<ShellChoice>& offered, const ShellTarget& stored,
                                       const std::function<std::wstring(ShellTargetKind)>& kindLabel,
                                       const std::wstring& unavailableWord,
                                       const std::function<bool(const ShellTarget&, ShellTarget&)>& resolve,
                                       const std::function<bool(const std::wstring&, const std::wstring&)>& sameText)
{
    auto available = [&](const ShellTarget& target)
    {
        ShellTarget ignored;
        return target.kind == ShellTargetKind::Unassigned || resolve(target, ignored);
    };
    auto label = [&](const ShellTarget& target, const std::wstring& given)
    {
        std::wstring text = given;
        if (target.kind == ShellTargetKind::Unassigned || (text.empty() && target.kind != ShellTargetKind::WindowsTerminalProfile &&
                                                           target.kind != ShellTargetKind::Terminal))
            text = kindLabel(target.kind);
        else if (target.kind == ShellTargetKind::WindowsTerminalProfile || target.kind == ShellTargetKind::Terminal)
        {
            if (text.empty())
                text = target.profileName.empty() ? target.profileGuid : target.profileName;
            size_t matches = 0;
            for (const ShellChoice& row : offered)
                if (row.target.kind == target.kind && sameText(row.target.profileName, target.profileName))
                    ++matches;
            if (matches > 1 && !target.profileGuid.empty())
                text += L" [" + target.profileGuid + L"]";
        }
        if (!available(target))
            text += L" (" + unavailableWord + L")";
        return text;
    };
    ShellSlotRows result;
    if (optional)
    {
        ShellTarget none;
        none.kind = ShellTargetKind::Unassigned;
        result.rows.push_back({none, label(none, std::wstring())});
    }
    for (const ShellChoice& row : offered)
        result.rows.push_back({row.target, label(row.target, row.label)});
    ShellTarget displayed = stored, resolved;
    if (stored.kind != ShellTargetKind::Unassigned && resolve(stored, resolved))
        displayed = std::move(resolved);
    for (size_t i = 0; i < result.rows.size(); ++i)
        if (ShellTargetsSame(result.rows[i].target, displayed, sameText))
        {
            result.selected = static_cast<int>(i);
            return result;
        }
    result.rows.push_back({stored, label(stored, std::wstring())});
    result.selected = static_cast<int>(result.rows.size() - 1);
    return result;
}

enum class KeyboardShellStatus
{
    None,
    Conflict,
    Unavailable,
};

template <typename Targets>
KeyboardShellStatus KeyboardShellStatusFor(const Targets& targets, const std::function<bool(const ShellTarget&)>& available,
                                           const std::function<bool(size_t slot)>& conflicts)
{
    bool conflict = false, unavailable = false;
    size_t index = 0;
    for (const ShellTarget& target : targets)
    {
        unavailable |= target.kind != ShellTargetKind::Unassigned && !available(target);
        if (index > 0 && target.kind != ShellTargetKind::Unassigned)
            conflict |= conflicts(index - 1);
        ++index;
    }
    return conflict ? KeyboardShellStatus::Conflict : unavailable ? KeyboardShellStatus::Unavailable
                                                                  : KeyboardShellStatus::None;
}