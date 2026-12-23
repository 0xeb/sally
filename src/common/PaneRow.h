// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

enum class PaneRowKind
{
    UpDir,
    Dir,
    File,
};

inline bool IsUpDirName(const wchar_t* name)
{
    return name != nullptr && name[0] == L'.' && name[1] == L'.' && name[2] == 0;
}

inline PaneRowKind PaneRowKindAt(int index, int dirCount, const wchar_t* name)
{
    if (index >= dirCount)
        return PaneRowKind::File;
    return index == 0 && IsUpDirName(name) ? PaneRowKind::UpDir : PaneRowKind::Dir;
}

inline int TransferIsDirOf(PaneRowKind kind)
{
    return kind == PaneRowKind::UpDir ? 2 : kind == PaneRowKind::Dir ? 1 : 0;
}
