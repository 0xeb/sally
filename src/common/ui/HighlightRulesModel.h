// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// The highlighting rules, UI-free (native CHighlightMasks / CHighlightMasksItem, cfgdlg.h:50-64,
// dialogs_highlight_registry.cpp:45-61; the Colors page's rule buttons, :3706-3801): the default rules, a new rule,
// a rule's masks checked, the first rule matching a file, a rule button's menu and its commands.

#include "../ConfigColors.h"
#include "../text/MaskGroup.h"
#include "ColorsPageModel.h"
#include "FileListPalette.h"

#include <optional>
#include <string>
#include <vector>

namespace sally::colors
{

constexpr DWORD AttributeCompressed = 0x00000800; // FILE_ATTRIBUTE_COMPRESSED
constexpr DWORD AttributeEncrypted = 0x00004000;  // FILE_ATTRIBUTE_ENCRYPTED

// the page's five rule buttons (IDC_C_MASK1_C..5_C: Normal, Focused, Selected, Focused and Selected, Highlighted
// part) and each one's foreground slot in HighlightRule::colors (stored Normal, Selected, Focused, FocSel, Highlight;
// the background five later)
constexpr int RuleButtons = 5;
constexpr int RuleButtonLabels[RuleButtons] = {IDS_COLORLABEL_NORMAL, IDS_COLORLABEL_FOCUSED, IDS_COLORLABEL_SELECTED,
                                               IDS_COLORLABEL_FOCUSEDSELECTED, IDS_COLORLABEL_HIGHLIGHTED};
constexpr int RuleButtonSlot[RuleButtons] = {0, 2, 1, 3, 4};

// CHighlightMasksItem(): every colour "Don't change" (the default flag)
inline HighlightRule NewRule(const std::wstring& masks = std::wstring())
{
    HighlightRule rule;
    rule.masks = masks;
    rule.colors.fill(AutomaticFlag);
    return rule;
}

// CMainWindow's defaults (main_window_ui_basics.cpp:361-388): compressed files blue, encrypted ones green
inline std::vector<HighlightRule> DefaultHighlightRules()
{
    HighlightRule compressed = NewRule(L"*.*");
    compressed.colors[0] = compressed.colors[2] = Rgbf(0, 0, 255, 0); // NormalFg, FocusedFg
    compressed.attr = compressed.validAttr = AttributeCompressed;
    HighlightRule encrypted = NewRule(L"*.*");
    encrypted.colors[0] = encrypted.colors[2] = Rgbf(19, 143, 13, 0); // Windows XP's
    encrypted.attr = encrypted.validAttr = AttributeEncrypted;
    return {compressed, encrypted};
}

// Validate (:3558-3578): a rule's masks parse (CMaskGroup's PrepareMasks, not the extended mode), else the position
// of the error
inline std::optional<int> RuleMaskError(const std::wstring& masks)
{
    MaskGroup group;
    int errorPos = 0;
    if (group.Prepare(masks, false, errorPos))
        return std::nullopt;
    return errorPos;
}

// the rules ready to match: each rule's masks prepared once; 'folds' the caller's case folds (native's tables, the
// frontend's own)
class HighlightMatcher
{
public:
    HighlightMatcher(const std::vector<HighlightRule>& rules, const MaskFolds& folds) : folds_(folds)
    {
        for (const HighlightRule& rule : rules)
        {
            Entry e;
            e.rule = rule;
            int errorPos = 0;
            e.prepared = e.masks.Prepare(rule.masks, false, errorPos);
            entries_.push_back(std::move(e));
        }
    }

    // AgreeMasks: the first rule whose attributes agree under its valid ones and whose masks agree with the name;
    // 'ext' into 'name' at its extension or terminator, nullptr found by the matcher
    const HighlightRule* Match(const std::wstring& name, const wchar_t* ext, DWORD attributes) const
    {
        for (const Entry& e : entries_)
            if (e.prepared && (e.rule.attr & e.rule.validAttr) == (attributes & e.rule.validAttr) &&
                e.masks.Agree(name.c_str(), ext, folds_))
                return &e.rule;
        return nullptr;
    }

private:
    struct Entry
    {
        HighlightRule rule;
        MaskGroup masks;
        bool prepared = false;
    };
    std::vector<Entry> entries_;
    MaskFolds folds_;
};

// a rule button's menu (:3744-3801): "Custom color of text..." / "Don't change color of text" (for the Highlighted
// part of row: "Automatic color of text"), a separator, the same for the background; each checked by the colour's
// kind; nothing greyed (enabledFg and enabledBk are set for a rule)
struct RuleButtonMenu
{
    bool dontChangeFg; // the second entry checked, else "Custom color..."
    bool dontChangeBk;
    bool automaticWording; // the Highlighted part's button: "Automatic color" instead of "Don't change color"
};

inline RuleButtonMenu RuleMenuFor(const HighlightRule& rule, int button)
{
    RuleButtonMenu menu{};
    const int slot = RuleButtonSlot[button];
    menu.dontChangeFg = (rule.colors[static_cast<size_t>(slot)] & AutomaticFlag) != 0;
    menu.dontChangeBk = (rule.colors[static_cast<size_t>(slot + RuleButtons)] & AutomaticFlag) != 0;
    menu.automaticWording = button == RuleButtons - 1;
    return menu;
}

// the commands on a rule's colour (:3856-3882): Custom the dialog's RGB with the flag clear, Don't change the flag set
// (the RGB kept) - ColorCommand's AutomaticFg / AutomaticBk are "Don't change" for a rule
constexpr ColorCommand DontChangeFg = ColorCommand::AutomaticFg;
constexpr ColorCommand DontChangeBk = ColorCommand::AutomaticBk;

inline void ApplyRule(HighlightRule& rule, int button, ColorCommand command, DWORD rgb = 0)
{
    const bool fg = command == ColorCommand::CustomFg || command == ColorCommand::AutomaticFg;
    const int slot = RuleButtonSlot[button];
    DWORD& color = rule.colors[static_cast<size_t>(fg ? slot : slot + RuleButtons)];
    if (command == ColorCommand::CustomFg || command == ColorCommand::CustomBk)
        color = (rgb & 0x00ffffff) | (color & 0xff000000 & ~AutomaticFlag);
    else
        color |= AutomaticFlag;
}

// SetFontAndColors with a matched rule: each of the file list's text and background colours the rule's where it
// changes it, else the panel's own (files_window_paint.cpp:587, 608)
// In the dark theme a rule's dark text (grey level under 96) or light background (over 160) gives way to the
// panel's, so the name stays readable (files_window_paint.cpp:785-790, 826-834; the grey level is iconlist.h's
// GetGrayscaleFromRGB).
inline FileListColors WithRule(const FileListColors& panel, const HighlightRule& rule, bool dark = false)
{
    FileListColors out = panel;
    auto take = [&rule, dark](SalRgb& into, int slot) {
        const DWORD c = rule.colors[static_cast<size_t>(slot)];
        if ((c & AutomaticFlag) != 0)
            return;
        const SalRgb rgb = {static_cast<unsigned char>(c & 0xFF), static_cast<unsigned char>((c >> 8) & 0xFF),
                            static_cast<unsigned char>((c >> 16) & 0xFF)};
        if (dark)
        {
            int gray = (55 * rgb.R + 183 * rgb.G + 19 * rgb.B) / 255;
            if (gray > 255)
                gray = 255;
            if (slot < RuleButtons ? gray < 96 : gray > 160)
                return;
        }
        into = rgb;
    };
    take(out.NormalText, 0);
    take(out.SelectedText, 1);
    take(out.FocusedText, 2);
    take(out.FocSelText, 3);
    take(out.HighlightText, 4);
    take(out.NormalBk, 5);
    take(out.SelectedBk, 6);
    take(out.FocusedBk, 7);
    take(out.FocSelBk, 8);
    take(out.HighlightBk, 9);
    return out;
}

inline bool SameRules(const std::vector<HighlightRule>& a, const std::vector<HighlightRule>& b)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); i++)
        if (a[i].masks != b[i].masks || a[i].attr != b[i].attr || a[i].validAttr != b[i].validAttr || a[i].colors != b[i].colors)
            return false;
    return true;
}

// a matched rule's colour for a slot, else nullopt ("Don't change": the panel's own)
inline std::optional<DWORD> RuleColor(const HighlightRule& rule, int slot)
{
    const DWORD c = rule.colors[static_cast<size_t>(slot)];
    if (c & AutomaticFlag)
        return std::nullopt;
    return c & 0x00ffffff;
}

} // namespace sally::colors
