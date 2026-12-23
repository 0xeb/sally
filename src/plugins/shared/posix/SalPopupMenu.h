// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace sally::posix
{
    struct PopupMenu
    {
        struct Item
        {
            std::wstring text;
            uint32_t id = 0, state = 0;
            bool separator = false;
            PopupMenu* submenu = nullptr;
        };
        std::vector<Item> items;
        PopupMenu* parent = nullptr;
        void* window = nullptr;

        Item* Find(uint32_t key, bool byPosition, PopupMenu** owner = nullptr)
        {
            if (owner)
                *owner = this;
            if (byPosition)
                return key < items.size() ? &items[key] : nullptr;
            for (auto& item : items)
            {
                if (!item.separator && item.id == key)
                    return &item;
                if (item.submenu)
                    if (auto* found = item.submenu->Find(key, false, owner))
                        return found;
                if (owner)
                    *owner = this;
            }
            return nullptr;
        }

        bool CanAttach(const PopupMenu* child) const
        {
            if (!child)
                return true;
            for (const auto* up = this; up; up = up->parent)
                if (up == child)
                    return false;
            return !child->parent && !child->window;
        }
    };

    class PopupMenus
    {
    public:
        PopupMenu* Create()
        {
            auto menu = std::make_unique<PopupMenu>();
            auto* handle = menu.get();
            menus_.emplace(handle, std::move(menu));
            return handle;
        }
        PopupMenu* Get(void* handle) const
        {
            const auto it = menus_.find(handle);
            return it == menus_.end() ? nullptr : it->second.get();
        }
        bool Destroy(void* handle)
        {
            auto* menu = Get(handle);
            if (!menu || menu->parent || menu->window)
                return false;
            for (const auto& item : menu->items)
                if (item.submenu)
                {
                    item.submenu->parent = nullptr;
                    Destroy(item.submenu);
                }
            menus_.erase(menu);
            return true;
        }

    private:
        std::map<void*, std::unique_ptr<PopupMenu>> menus_;
    };
}
