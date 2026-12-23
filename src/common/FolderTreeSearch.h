// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "FolderTree.h"
#include "PanelTypingSearch.h"
#include "PathModel.h"
#include "text/QuickSearchMask.h"
#include "../resource.rh2"
#include <algorithm>
#include <cwchar>

namespace sally::tree
{
    class FolderTreeSearch
    {
    public:
        FolderTreeSearch(const FolderTreeModel& model, input::TreeTypingCursor& cursor, wchar_t (*fold)(wchar_t))
            : model_(model), cursor_(cursor), nodes_(model.DisplayedNodes()), fold_(fold) {}

        bool Empty() const { return nodes_.empty(); }

        void Type(const std::wstring& text) const
        {
            if (Empty())
                return;
            int index = Current();
            if (!Find(index, true, false, text))
                Find(index, false, true, text);
            cursor_.Move(nodes_[index]);
        }

        bool Edit(unsigned command, int visibleCount) const
        {
            switch (command)
            {
            case CM_PANEL_SEARCH_ERASE:
                input::EraseTypingCharacter(cursor_.Query);
                return true;
            case CM_PANEL_SEARCH_LEFT:
                input::ShortenTypingMatch(cursor_.Query, cursor_.Matched, QuickSearchIsWildChar);
                return true;
            case CM_PANEL_SEARCH_COMPLETE:
                if (const auto* node = model_.Find(cursor_.Node))
                {
                    const auto more = input::NextTypingCharacter(Name(*node), cursor_.Matched.size());
                    cursor_.Query += more;
                    cursor_.Matched += more;
                }
                return true;
            }
            if (command < CM_PANEL_SEARCH_PREVIOUS || command > CM_PANEL_SEARCH_PAGEDOWN)
                return false;
            if (Empty())
                return true;
            const bool forward = command == CM_PANEL_SEARCH_NEXT || command == CM_PANEL_SEARCH_FIRST || command == CM_PANEL_SEARCH_PAGEDOWN;
            const bool page = command == CM_PANEL_SEARCH_PAGEUP || command == CM_PANEL_SEARCH_PAGEDOWN;
            int index = Current();
            if (command == CM_PANEL_SEARCH_FIRST)
                index = 0;
            if (command == CM_PANEL_SEARCH_LAST)
                index = static_cast<int>(nodes_.size()) - 1;
            bool skip = command != CM_PANEL_SEARCH_FIRST && command != CM_PANEL_SEARCH_LAST;
            const auto limit = static_cast<std::int64_t>(index) + (forward ? 1 : -1) * (std::max)(1, visibleCount - 2);
            while (Find(index, forward, skip, {}))
            {
                cursor_.Move(nodes_[index]);
                if (!page || (forward ? index > limit : index < limit))
                    break;
                skip = true;
            }
            return true;
        }

    private:
        static const wchar_t* Name(const Node& node)
        {
            const auto offset = node.ParentId ? node.Path.find_last_of(PathSeparator(NativePathFlavor())) + 1 : 0;
            return node.Path.c_str() + offset;
        }
        int Current() const
        {
            const auto it = std::find(nodes_.begin(), nodes_.end(), cursor_.Node);
            return it == nodes_.end() ? 0 : static_cast<int>(it - nodes_.begin());
        }
        bool Find(int& index, bool forward, bool skip, const std::wstring& text) const
        {
            return input::FindTypingMatch(nodes_.size(), index, forward, skip, false, text, cursor_.Query, cursor_.Matched, index, [this](size_t i)
                                          {
                                              const auto* name = Name(*model_.Find(nodes_[i]));
                                              return input::TypingSearchEntry{name, std::wcschr(name, L'.') != nullptr, false}; }, [](const auto& mask)
                                          { return QuickSearchPrepareMask(mask.c_str()); }, [this](const auto* name, bool ext, const auto& mask, bool whole, int& offset)
                                          { return QuickSearchAgree(name, ext, mask.c_str(), whole, offset, fold_); });
        }
        const FolderTreeModel& model_;
        input::TreeTypingCursor& cursor_;
        std::vector<std::uint64_t> nodes_;
        wchar_t (*fold_)(wchar_t);
    };
}
