// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <string_view>

#include <cstddef>

// A shell menu's canonical verb (GCS_VERBW), compared as the shell does: ASCII letters in either case
inline bool ShellVerbIs(std::wstring_view verb, std::wstring_view name)
{
    if (verb.size() != name.size())
        return false;
    for (size_t i = 0; i < verb.size(); ++i)
    {
        wchar_t a = verb[i], b = name[i];
        if (a >= L'A' && a <= L'Z')
            a += L'a' - L'A';
        if (b >= L'A' && b <= L'Z')
            b += L'a' - L'A';
        if (a != b)
            return false;
    }
    return true;
}

// Context-menu command IDs are assigned by each shell provider. Only the
// canonical verb identifies the asynchronous Format operation.
inline bool ShellVerbRequiresPermanentPanelRelease(std::wstring_view verb)
{
    return ShellVerbIs(verb, L"format");
}

// The disk panel's shell menu (ShellAction(saContextMenu), shellsup.cpp): the commands Sally runs itself instead of
// the shell (rule/context-menus/own-verbs)
enum class ShellMenuOwnCommand
{
    None,            // the shell runs it
    Paste,           // Ctrl+V into the menu's folder (the one folder item, or the panel's folder)
    Copy,            // Ctrl+C
    Cut,             // Ctrl+X
    Delete,          // F8 (the items' menu only)
    MapNetworkDrive, // Connect Network Drive (the menu of a UNC root: IsUNCRootPathW)
    Rename,          // Rename (one item, else the focused one)
};

// 'shellCommand': a command of the shell's items or folder menu (not New's, not Sally's Paste rows) with canonical
// verb 'verb'; 'itemsMenu': the menu of items (not of the folder or its background); 'subjectCount': its items;
// 'pasteFolder': Paste has a folder to go into (the one item is a folder, or the menu is the folder's); 'uncRoot':
// the panel shows a UNC root (IsUNCRootPathW: a server's or a share's). Paste on one file is the shell's.
inline ShellMenuOwnCommand OwnShellMenuCommand(bool shellCommand, std::wstring_view verb, bool itemsMenu, size_t subjectCount,
                                               bool pasteFolder, bool uncRoot)
{
    if (!shellCommand)
        return ShellMenuOwnCommand::None;
    if (ShellVerbIs(verb, L"paste") && subjectCount <= 1 && pasteFolder)
        return ShellMenuOwnCommand::Paste;
    if (ShellVerbIs(verb, L"copy"))
        return ShellMenuOwnCommand::Copy;
    if (ShellVerbIs(verb, L"cut"))
        return ShellMenuOwnCommand::Cut;
    if (itemsMenu && ShellVerbIs(verb, L"delete"))
        return ShellMenuOwnCommand::Delete;
    if (uncRoot && ShellVerbIs(verb, L"connectNetworkDrive"))
        return ShellMenuOwnCommand::MapNetworkDrive;
    if (ShellVerbIs(verb, L"rename"))
        return ShellMenuOwnCommand::Rename;
    return ShellMenuOwnCommand::None;
}

// How the panels on the same drive let go of it while the shell runs a verb (rule/context-menus/shell-verbs)
enum class ShellMenuPanelRelease
{
    None,
    WhileInvoking, // HandsOff for the call
    ToFixedDrive,  // Format: they leave the drive for good
};

// A shell command of the folder's own menu (not the items') when that folder is its drive's root; Properties,
// Find, Open, Explore and Create Shortcut keep the panels where they are
inline ShellMenuPanelRelease ShellMenuReleaseFor(bool shellCommand, std::wstring_view verb, bool itemsMenu, bool folderIsDriveRoot)
{
    if (!shellCommand || itemsMenu || !folderIsDriveRoot)
        return ShellMenuPanelRelease::None;
    for (const std::wstring_view keeps : {L"properties", L"find", L"open", L"explore", L"link"})
        if (ShellVerbIs(verb, keeps))
            return ShellMenuPanelRelease::None;
    return ShellVerbRequiresPermanentPanelRelease(verb) ? ShellMenuPanelRelease::ToFixedDrive : ShellMenuPanelRelease::WhileInvoking;
}
