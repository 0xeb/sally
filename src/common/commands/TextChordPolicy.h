// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "CatalogCodes.h"
#include "CommandCatalog.h"
#include <algorithm>
#include <utility>

namespace sally::commands
{
    inline bool HasExtendedAlias(unsigned key)
    {
        switch (key)
        {
        case VK_INSERT:
        case VK_DELETE:
        case VK_HOME:
        case VK_END:
        case VK_PRIOR:
        case VK_NEXT:
        case VK_LEFT:
        case VK_RIGHT:
        case VK_UP:
        case VK_DOWN:
        case VK_DIVIDE:
        case VK_RETURN:
        case VK_APPS:
            return true;
        default:
            return false;
        }
    }
    inline void AddExtendedKeyAliases(Action& action)
    {
        const auto declared = action.Defaults;
        for (auto binding : declared)
            if (HasExtendedAlias(binding.Key.Key))
            {
                binding.Key.Modifiers |= Extended;
                if (std::find(action.Defaults.begin(), action.Defaults.end(), binding) == action.Defaults.end())
                    action.Defaults.push_back(std::move(binding));
            }
    }
    inline bool AlwaysExtended(unsigned key) { return key == VK_DIVIDE || key == VK_APPS; }
    inline bool TextOwnsChord(Chord chord, bool commandLine = false)
    {
        const auto modifiers = chord.Modifiers & ~Extended;
        if (commandLine && ((chord.Key == VK_INSERT && modifiers == (Control | Shift)) || (chord.Key == VK_BACK && modifiers == Shift)))
            return false;
        if (modifiers == Control || modifiers == (Control | Shift))
        {
            switch (chord.Key)
            {
            case 'A':
            case 'C':
            case 'V':
            case 'X':
            case 'Z':
            case 'Y':
            case VK_INSERT:
            case VK_BACK:
            case VK_DELETE:
            case VK_LEFT:
            case VK_RIGHT:
            case VK_HOME:
            case VK_END:
                return true;
            }
        }
        if (modifiers == Shift && (chord.Key == VK_INSERT || chord.Key == VK_DELETE))
            return true;
        if (modifiers & (Control | Alt))
            return false;
        switch (chord.Key)
        {
        case VK_BACK:
        case VK_TAB:
        case VK_RETURN:
        case VK_ESCAPE:
        case VK_SPACE:
        case VK_INSERT:
        case VK_DELETE:
        case VK_HOME:
        case VK_END:
        case VK_LEFT:
        case VK_RIGHT:
        case VK_UP:
        case VK_DOWN:
        case VK_PRIOR:
        case VK_NEXT:
            return true;
        }
        return (chord.Key >= '0' && chord.Key <= 'Z') ||
               (chord.Key >= 0x60 && chord.Key <= VK_DIVIDE) || (chord.Key >= VK_OEM_1 && chord.Key <= 0xe2);
    }
}
