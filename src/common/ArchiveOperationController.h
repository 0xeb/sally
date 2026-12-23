// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// Shared archive Pack/Unpack orchestration rules over PackNames.h and PackerConfig.h.
// Native Sally (files_window_pack_unpack.cpp) and Qt (QtMainClientArchives.cpp) both
// use these pure helpers to choose initial packer/unpacker indices, propose archive names,
// and build unpack target paths without duplicating path or index lookup logic.

#include "PackNames.h"

#include <functional>
#include <string>
#include <vector>

namespace sally::archives
{

struct PackProposalInput
{
    PathFlavor flavor = PathFlavor::Windows;
    bool singleSelectedItem = false;
    bool singleItemIsDirectory = false;
    std::wstring singleItemName;
    std::wstring sourceFolder;
    std::wstring targetFolder;
    bool useAnotherPanel = false;
    std::wstring defaultArchiveStem; // IDS_NEW_ARCHIVE ("archive.")
    std::wstring packerExtension;
};

struct PackProposalResult
{
    std::wstring primaryName;
    std::wstring alternateName;
};

inline PackProposalResult BuildPackProposal(const PackProposalInput& in)
{
    PackProposalResult out;
    const std::wstring stem = PackProposedStem(
        in.flavor,
        in.singleSelectedItem,
        in.singleItemIsDirectory,
        in.singleItemName,
        in.sourceFolder,
        in.defaultArchiveStem);
    const std::wstring localName = stem + in.packerExtension;
    if (in.targetFolder.empty())
    {
        out.primaryName = localName;
        return out;
    }
    const std::wstring otherName = PackInFolder(in.flavor, in.targetFolder, localName);
    if (in.useAnotherPanel)
    {
        out.primaryName = otherName;
        out.alternateName = localName;
    }
    else
    {
        out.primaryName = localName;
        out.alternateName = otherName;
    }
    return out;
}

// Finds the packer/unpacker index whose stored type equals -(pluginIndex + 1), or -1 if absent.
template <class GetTypeFn>
inline int FindPluginArchiverIndex(int count, int pluginIndex, GetTypeFn&& getType)
{
    if (pluginIndex < 0)
        return -1;
    const int expectedType = -pluginIndex - 1;
    for (int i = 0; i < count; i++)
    {
        if (getType(i) == expectedType)
            return i;
    }
    return -1;
}

} // namespace sally::archives
