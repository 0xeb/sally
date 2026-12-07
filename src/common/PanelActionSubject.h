// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "CSelectionSnapshot.h"
#include <cstdint>
#include <string>
#include <vector>

namespace sally::commands
{
    // Owned input to a folder/file action. Selection.SourcePathW is the item-source
    // parent; Location is the directory for location actions. They differ in Tree.
    // Roots have an explicit kind and absolute path, never an invented child name.
    struct PanelActionSubject
    {
        CSelectionSnapshot Selection;
        std::wstring Location, AbsoluteFolder;
        std::uint64_t Panel = 0, Tab = 0, Lifetime = 0, Generation = 0;
        std::uint64_t Node = 0, SearchEpoch = 0;
        bool Tree = false, Root = false;
        // Files-only writeback destinations. These are never used to address a
        // Tree or a replacement tab after an action has pumped messages.
        std::vector<int> SourceIndexes;

        bool Empty() const noexcept { return !Root && Selection.Items.empty(); }
        std::size_t DirectoryCount() const noexcept
        {
            std::size_t count = 0;
            for (const auto& item : Selection.Items)
                if (item.IsDir)
                    ++count;
            return count;
        }
    };
} // namespace sally::commands
