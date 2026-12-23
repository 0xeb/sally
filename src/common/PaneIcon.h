// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Which icon a pane's row shows and in which state, toolkit-neutral: native's DrawIcon decisions -
// the kind (an executable by its extension, an archive, an associated or a plain file, a folder,
// "..") that picks Sally's simple symbol or asks the platform for the file's own icon, and the
// state the image list draws it in (a hidden or cut item ghosted, the caret's, a selected one, a
// shortcut's arrow, an offline item's mark, a shared folder's hand). Native's panel and the Qt
// panes decide alike; each draws its own images.

#include <cstdint>
#include <cwctype>
#include <string>

// the Symbols bitmap's images (symbolsExecutable ... symbolsArchive, the same order)
enum class PaneIconKind
{
    Executable,
    Directory,
    NonAssociated,
    Associated,
    UpDir,
    Archive,
};

// the extensions native draws as programs (compared without case)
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

// Whether the row asks the platform for its own icon (UseSystemIcons): every kind but ".." and an
// archive, which keep Sally's symbols
inline bool PaneIconFromPlatform(PaneIconKind kind)
{
    return kind != PaneIconKind::UpDir && kind != PaneIconKind::Archive;
}

// the image list's states (IMAGE_STATE_*, the same bits)
enum PaneIconState : std::uint32_t
{
    PaneIconFocused = 0x001,
    PaneIconSelected = 0x002,
    PaneIconHidden = 0x004,   // ghosted
    PaneIconShared = 0x100,   // the hand
    PaneIconShortcut = 0x200, // the arrow
    PaneIconOffline = 0x800,
};

// DrawIcon's state: a hidden or cut item ghosted (but a selected hidden item, not cut, shows
// selected), else the caret's and the selection's; ".." never selected; the overlays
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
