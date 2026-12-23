// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// The panels' colours as the configuration keeps them under "Colors": the colour scheme, the scheme colours, the
// highlighting rules ("Panel Items Hilighting\<n>") and the colour dialog's custom colours ("Custom Colors\1..16").
// UI-free: the registry through IRegistry, the colours as SALCOLOR/COLORREF DWORDs indexed as sal_color_ids.h.
// The format is native's LoadConfig/SaveConfig (main_window_config_persistence.cpp) with LoadRGB/LoadRGBF/SaveRGB/
// SaveRGBF (sally_strings_waitwindow.cpp): a DWORD is written; a DWORD or the old "r, g, b[, f]" string is read.

#include "IRegistry.h"
#include "configuration/RegistryWriteBatch.h"
#include "ColorSchemes.h"
#include "../sal_color_ids.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace sally::colors
{

using Dword = DWORD; // native's SALCOLOR and COLORREF arrays bind as they are

// "Color Scheme": 0 Sally, 1 Windows Explorer, 2 Norton Commander, 3 DOS Navigator, 4 Custom
enum class Scheme : Dword
{
    Sally = 0,
    Explorer = 1,
    Norton = 2,
    Navigator = 3,
    Custom = 4,
};

// the scheme colours' value names, by their index (sal_color_ids.h)
constexpr const wchar_t* SchemeColorNames[NUMBER_OF_COLORS] = {
    L"Focus Active Normal", L"Focus Active Selected", L"Focus Inactive Normal", L"Focus Inactive Selected",
    L"Focus Bk Inactive Normal", L"Focus Bk Inactive Selected",
    L"Item Fg Normal", L"Item Fg Selected", L"Item Fg Focused", L"Item Fg Focused and Selected", L"Item Fg Highlight",
    L"Item Bk Normal", L"Item Bk Selected", L"Item Bk Focused", L"Item Bk Focused and Selected", L"Item Bk Highlight",
    L"Icon Blend Selected", L"Icon Blend Focused", L"Icon Blend Focused and Selected",
    L"Progress Fg Normal", L"Progress Fg Selected", L"Progress Bk Normal", L"Progress Bk Selected",
    L"Hot Panel", L"Hot Active", L"Hot Inactive",
    L"Active Caption Fg", L"Active Caption Bk", L"Inactive Caption Fg", L"Inactive Caption Bk",
    L"Thumbnail Frame Normal", L"Thumbnail Frame Focused", L"Thumbnail Frame Selected",
    L"Thumbnail Frame Focused and Selected"};

// a highlighting rule's colours, in this order (CHighlightMasksItem: NormalFg .. HighlightFg, NormalBk .. HighlightBk)
constexpr const wchar_t* RuleColorNames[10] = {
    L"Item Fg Normal", L"Item Fg Selected", L"Item Fg Focused", L"Item Fg Focused and Selected", L"Item Fg Highlight",
    L"Item Bk Normal", L"Item Bk Selected", L"Item Bk Focused", L"Item Bk Focused and Selected", L"Item Bk Highlight"};

// colors in RuleColorNames' order: NormalFg, SelectedFg, FocusedFg, FocSelFg, HighlightFg, then the five backgrounds
struct HighlightRule
{
    std::wstring masks;
    Dword attr = 0;
    Dword validAttr = 0;
    std::array<Dword, 10> colors{};
};

// what the Colors page edits and the configuration keeps (native: CurrentColorScheme's number, UserColors - the
// Custom scheme's colours, kept whatever scheme is chosen - the colour dialog's CustomColors and the highlighting
// rules in priority order, which the frontend starts as native's defaults)
struct ColorsValues
{
    DWORD scheme = 0;                  // "Color Scheme": 0-3 a predefined table, 4 Custom (UserColors)
    SchemeTable user = SallyScheme;    // UserColors: the Custom scheme's (native starts them as Sally's)
    std::array<DWORD, NUMBER_OF_CUSTOMCOLORS> custom = [] {
        std::array<DWORD, NUMBER_OF_CUSTOMCOLORS> white{};
        white.fill(0x00ffffff); // RGB(255, 255, 255)
        return white;
    }();
    std::vector<HighlightRule> rules;
};

// ParseLegacyRegSzColor: the old string form, up to 'count' decimal numbers separated by anything else
inline void ParseLegacyColor(const std::wstring& text, uint8_t* out, int count)
{
    int n = 0;
    size_t i = 0;
    while (n < count && i < text.size())
    {
        while (i < text.size() && (text[i] < L'0' || text[i] > L'9'))
            i++;
        if (i >= text.size())
            break;
        unsigned value = 0;
        while (i < text.size() && text[i] >= L'0' && text[i] <= L'9')
            value = value * 10 + static_cast<unsigned>(text[i++] - L'0');
        out[n++] = static_cast<uint8_t>(value);
    }
}

// LoadRGBF (withFlag) / LoadRGB: a DWORD, or the old string; LoadRGB keeps the low 24 bits
inline bool ReadColor(IRegistry& registry, HKEY key, const wchar_t* name, Dword& color, bool withFlag)
{
    RegValueType type;
    std::vector<uint8_t> data;
    if (!registry.GetValue(key, name, type, data).success)
        return false;
    if (type == RegValueType::DWord && data.size() >= 4)
    {
        const Dword v = Dword(data[0]) | Dword(data[1]) << 8 | Dword(data[2]) << 16 | Dword(data[3]) << 24;
        color = withFlag ? v : (v & 0x00ffffff);
        return true;
    }
    if (type == RegValueType::String)
    {
        std::wstring text(reinterpret_cast<const wchar_t*>(data.data()), data.size() / sizeof(wchar_t));
        while (!text.empty() && text.back() == L'\0')
            text.pop_back();
        uint8_t c[4] = {0, 0, 0, 0};
        ParseLegacyColor(text, c, withFlag ? 4 : 3);
        color = Dword(c[0]) | Dword(c[1]) << 8 | Dword(c[2]) << 16 | (withFlag ? Dword(c[3]) << 24 : 0);
        return true;
    }
    return false;
}

// "Color Scheme" as stored (the caller converts an older configuration's number, as native's
// sally::config::versions::ColorScheme does); nullopt when absent
inline std::optional<Dword> ReadScheme(IRegistry& registry, HKEY colors)
{
    DWORD scheme = 0;
    if (!registry.GetDWord(colors, L"Color Scheme", scheme).success)
        return std::nullopt;
    return static_cast<Dword>(scheme);
}

// the scheme colours read over 'user' (a value absent keeps what is there); the two inactive focus backgrounds,
// when absent, take the normal item background (native's conversion of older configurations)
inline void ReadSchemeColors(IRegistry& registry, HKEY colors, Dword* user /* NUMBER_OF_COLORS */)
{
    for (int i = 0; i < NUMBER_OF_COLORS; i++)
    {
        const bool read = ReadColor(registry, colors, SchemeColorNames[i], user[i], true);
        if (!read && (i == FOCUS_BK_INACTIVE_NORMAL || i == FOCUS_BK_INACTIVE_SELECTED))
            user[i] = user[ITEM_BK_NORMAL];
    }
}

inline RegistryResult WriteScheme(IRegistry& registry, HKEY colors, Scheme scheme, const Dword* user /* NUMBER_OF_COLORS */)
{
    configuration::RegistryWriteBatch writes;
    writes.Add(registry.SetDWord(colors, L"Color Scheme", static_cast<DWORD>(scheme)));
    for (int i = 0; i < NUMBER_OF_COLORS; i++)
        writes.Add(registry.SetDWord(colors, SchemeColorNames[i], user[i]));
    return writes.result;
}

// "Panel Items Hilighting": "1", "2", ... while each opens; a rule without masks is skipped. nullopt when the key
// is absent (the defaults stay)
inline std::optional<std::vector<HighlightRule>> ReadHighlightRules(IRegistry& registry, HKEY colors)
{
    HKEY rules = NULL;
    if (!registry.OpenKeyRead(colors, L"Panel Items Hilighting", rules).success)
        return std::nullopt;
    std::vector<HighlightRule> out;
    for (int i = 1;; i++)
    {
        HKEY sub = NULL;
        if (!registry.OpenKeyRead(rules, std::to_wstring(i).c_str(), sub).success)
            break;
        HighlightRule rule;
        if (registry.GetString(sub, L"Masks", rule.masks).success)
        {
            DWORD v = 0;
            if (registry.GetDWord(sub, L"Attributes", v).success)
                rule.attr = v;
            if (registry.GetDWord(sub, L"Valid Attributes", v).success)
                rule.validAttr = v;
            for (int c = 0; c < 10; c++)
                ReadColor(registry, sub, RuleColorNames[c], rule.colors[static_cast<size_t>(c)], true);
            out.push_back(std::move(rule));
        }
        registry.CloseKey(sub);
    }
    registry.CloseKey(rules);
    return out;
}

// the rules written afresh (native's ClearKey, then "1".."n")
inline RegistryResult WriteHighlightRules(IRegistry& registry, HKEY colors, const std::vector<HighlightRule>& rules)
{
    const auto removed = registry.DeleteKeyRecursive(colors, L"Panel Items Hilighting");
    if (!removed.success && !removed.notFound() && removed.errorCode != ERROR_PATH_NOT_FOUND)
        return removed;
    configuration::RegistryWriteBatch writes;
    HKEY key = NULL;
    if (!writes.Add(registry.CreateKey(colors, L"Panel Items Hilighting", key)))
        return writes.result;
    for (size_t i = 0; i < rules.size(); i++)
    {
        HKEY sub = NULL;
        if (!writes.Add(registry.CreateKey(key, std::to_wstring(i + 1).c_str(), sub)))
            continue;
        writes.Add(registry.SetString(sub, L"Masks", rules[i].masks.c_str()));
        writes.Add(registry.SetDWord(sub, L"Attributes", rules[i].attr));
        writes.Add(registry.SetDWord(sub, L"Valid Attributes", rules[i].validAttr));
        for (int c = 0; c < 10; c++)
            writes.Add(registry.SetDWord(sub, RuleColorNames[c], rules[i].colors[static_cast<size_t>(c)]));
        registry.CloseKey(sub);
    }
    registry.CloseKey(key);
    return writes.result;
}

// "Custom Colors\1..16" (LoadRGB / SaveRGB: no flag byte); a value absent keeps what is there
inline void ReadCustomColors(IRegistry& registry, HKEY custom, Dword* colors /* NUMBER_OF_CUSTOMCOLORS */)
{
    for (int i = 0; i < NUMBER_OF_CUSTOMCOLORS; i++)
        ReadColor(registry, custom, std::to_wstring(i + 1).c_str(), colors[i], false);
}

inline RegistryResult WriteCustomColors(IRegistry& registry, HKEY custom, const Dword* colors /* NUMBER_OF_CUSTOMCOLORS */)
{
    configuration::RegistryWriteBatch writes;
    for (int i = 0; i < NUMBER_OF_CUSTOMCOLORS; i++)
        writes.Add(registry.SetDWord(custom, std::to_wstring(i + 1).c_str(), colors[i] & 0x00ffffff));
    return writes.result;
}

} // namespace sally::colors
