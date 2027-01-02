// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdint>
#include <cwctype>
#include <string>

enum class PaneIconKind
{
    Executable,
    Directory,
    NonAssociated,
    Associated,
    UpDir,
    Archive,
};

inline bool PaneIsExecutableExtension(const std::wstring& ext)
{
    static const wchar_t* const programs[] = {L"exe", L"bat", L"pif", L"com", L"scf", L"scr", L"cmd"};
    for (const wchar_t* p : programs)
    {
        const std::wstring e(p);
        if (ext.size() != e.size())
            continue;
        bool same = true;
        for (size_t i = 0; i < e.size() && same; i++)
            same = std::towlower(ext[i]) == e[i];
        if (same)
            return true;
    }
    return false;
}

inline PaneIconKind PaneIconKindOf(bool isDir, bool isUpDir, const std::wstring& ext, bool association, bool archive)
{
    if (isDir)
        return isUpDir ? PaneIconKind::UpDir : PaneIconKind::Directory;
    if (PaneIsExecutableExtension(ext))
        return PaneIconKind::Executable;
    if (association)
        return archive ? PaneIconKind::Archive : PaneIconKind::Associated;
    return PaneIconKind::NonAssociated;
}

inline bool PaneIconFromPlatform(PaneIconKind kind)
{
    return kind != PaneIconKind::UpDir && kind != PaneIconKind::Archive;
}

enum PaneIconState : std::uint32_t
{
    PaneIconFocused = 0x001,
    PaneIconSelected = 0x002,
    PaneIconHidden = 0x004,
    PaneIconShared = 0x100,
    PaneIconShortcut = 0x200,
    PaneIconOffline = 0x800,
};

inline std::uint32_t PaneIconStateOf(bool hidden, bool cut, bool selected, bool caretShown, bool isUpDir, bool link,
                                     bool offline, bool sharedDir)
{
    std::uint32_t s = 0;
    if ((hidden || cut) && !isUpDir)
        s |= (!cut && selected) ? PaneIconSelected : PaneIconHidden;
    else
    {
        if (caretShown)
            s |= PaneIconFocused;
        if (!isUpDir && selected)
            s |= PaneIconSelected;
    }
    if (link)
        s |= PaneIconShortcut;
    if (offline)
        s |= PaneIconOffline;
    if (sharedDir)
        s |= PaneIconShared;
    return s;
}
