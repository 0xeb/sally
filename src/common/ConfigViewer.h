// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The internal viewer's settings and the viewer and editor associations, toolkit-neutral: native's defaults
// (CConfiguration's constructor, CMainWindow's default lists), the profile's names and shapes (SaveConfig's
// "Viewer" key, "Colors", "Viewers", "Alternative Viewers", "Editors"; LoadViewers, SaveViewers, LoadEditors,
// SaveEditors), what the Internal Viewer, Viewers and Editors pages check (CCfgPageViewer::Validate,
// CCfgPageViewers::Validate, CCfgPageEditors::Validate), the font's description (LoadControls), the mode a new
// file opens in (DefViewMode and the Auto-Select masks) and View With's and Edit With's lists (each viewer or
// editor once).

#include "IRegistry.h"
#include "ConfigUserMenu.h"
#include "text/MaskGroup.h"

#include <array>
#include <cstdint>
#include <cwchar>
#include <cwctype>
#include <optional>
#include <string>
#include <vector>

namespace sally::viewer
{
// VIEWER_FG_NORMAL, VIEWER_BK_NORMAL, VIEWER_FG_SELECTED, VIEWER_BK_SELECTED (ViewerColors): RGBF, the flags in the
// high byte - SCF_DEFAULT: the theme's colour (UpdateViewerColors), the RGB part ignored
constexpr int ViewerFgNormal = 0, ViewerBkNormal = 1, ViewerFgSelected = 2, ViewerBkSelected = 3, ViewerColorsCount = 4;
constexpr std::uint32_t ColorDefaultFlag = 0x01; // SCF_DEFAULT
constexpr std::uint32_t Rgbf(unsigned r, unsigned g, unsigned b, unsigned f)
{
    return (r & 0xFFu) | ((g & 0xFFu) << 8) | ((b & 0xFFu) << 16) | ((f & 0xFFu) << 24);
}
inline bool ColorIsDefault(std::uint32_t rgbf) { return ((rgbf >> 24) & ColorDefaultFlag) != 0; }

// The viewer's font as LOGFONT keeps it (the fields SaveLogFont writes): GetDefaultViewerLogFont - Consolas, 10 pt at
// the system's DPI, normal weight, fixed pitch
struct ViewerFont
{
    std::wstring face = L"Consolas";
    int height = -(10 * 96) / 72; // lfHeight: -(VIEWER_FONT_PTS * SystemDPI) / 72
    int weight = 400;
    int italic = 0;
    int charSet = 1;         // UserCharset (DEFAULT_CHARSET)
    int outPrecision = 0;    // OUT_DEFAULT_PRECIS
    int clipPrecision = 0;   // CLIP_DEFAULT_PRECIS
    int quality = 0;         // DEFAULT_QUALITY
    int pitchAndFamily = 1;  // FIXED_PITCH | FF_DONTCARE

    bool operator==(const ViewerFont& o) const
    {
        return face == o.face && height == o.height && weight == o.weight && italic == o.italic && charSet == o.charSet &&
               outPrecision == o.outPrecision && clipPrecision == o.clipPrecision && quality == o.quality &&
               pitchAndFamily == o.pitchAndFamily;
    }
};

inline ViewerFont DefaultViewerFont(int dpi = 96)
{
    ViewerFont font;
    font.height = -(10 * dpi) / 72;
    return font;
}

// FormatLogFont / ParseLogFont (common/LegacyConfigTextEncoding.h): "face,height,weight,italic,charset,out,clip,
// quality,pitch"
inline std::wstring FormatViewerFont(const ViewerFont& f)
{
    return f.face + L"," + std::to_wstring(f.height) + L"," + std::to_wstring(f.weight) + L"," + std::to_wstring(f.italic) +
           L"," + std::to_wstring(f.charSet) + L"," + std::to_wstring(f.outPrecision) + L"," +
           std::to_wstring(f.clipPrecision) + L"," + std::to_wstring(f.quality) + L"," + std::to_wstring(f.pitchAndFamily);
}

inline bool ParseViewerFont(const std::wstring& text, ViewerFont& out)
{
    std::vector<std::wstring> fields;
    size_t start = 0;
    for (;;)
    {
        const size_t comma = text.find(L',', start);
        fields.push_back(text.substr(start, comma == std::wstring::npos ? std::wstring::npos : comma - start));
        if (comma == std::wstring::npos)
            break;
        start = comma + 1;
    }
    if (fields.size() != 9)
        return false;
    long values[8];
    for (int i = 0; i < 8; i++)
    {
        const std::wstring& s = fields[static_cast<size_t>(i) + 1];
        if (s.empty())
            return false;
        wchar_t* end = nullptr;
        values[i] = std::wcstol(s.c_str(), &end, 10);
        if (end == nullptr || *end != 0)
            return false;
        if (i >= 2 && (values[i] < 0 || values[i] > 255))
            return false;
    }
    ViewerFont f;
    f.face = fields[0].substr(0, 31); // LF_FACESIZE - 1
    f.height = static_cast<int>(values[0]);
    f.weight = static_cast<int>(values[1]);
    f.italic = static_cast<int>(values[2]);
    f.charSet = static_cast<int>(values[3]);
    f.outPrecision = static_cast<int>(values[4]);
    f.clipPrecision = static_cast<int>(values[5]);
    f.quality = static_cast<int>(values[6]);
    f.pitchAndFamily = static_cast<int>(values[7]);
    out = f;
    return true;
}

// CCfgPageViewer::LoadControls: IDS_FONTDESCRIPTION ("%d pt. %s (%s)") with the points (MulDiv(-lfHeight, 72,
// LOGPIXELSY), rounded), the face and default or custom; 'format' the language's text
inline std::wstring ViewerFontDescription(const std::wstring& format, const ViewerFont& font, const std::wstring& kind, int dpi = 96)
{
    const long long n = -static_cast<long long>(font.height) * 72;
    const long long points = n >= 0 ? (n + dpi / 2) / dpi : -((-n + dpi / 2) / dpi); // MulDiv rounds half away from 0
    std::wstring out;
    size_t used = 0;
    const std::wstring args[] = {std::to_wstring(points), font.face, kind};
    for (size_t i = 0; i < format.size(); i++)
    {
        if (format[i] == L'%' && i + 1 < format.size())
        {
            const wchar_t c = format[i + 1];
            if (c == L'%')
            {
                out += L'%';
                i++;
                continue;
            }
            if ((c == L'd' || c == L's') && used < 3)
            {
                out += args[used++];
                i++;
                continue;
            }
        }
        out += format[i];
    }
    return out;
}

// The viewer's window placement (Configuration.WindowPlacement's rcNormalPosition and showCmd), when kept
struct ViewerPlacement
{
    int left = 0, top = 0, right = 0, bottom = 0, show = 1;
    bool operator==(const ViewerPlacement& o) const
    {
        return left == o.left && top == o.top && right == o.right && bottom == o.bottom && show == o.show;
    }
};

// GlobalFindDialog's options and text, kept in "Viewer"
struct ViewerFindSettings
{
    bool forward = true;
    bool wholeWords = false;
    bool caseSensitive = false;
    bool regular = false;
    bool hexMode = false;
    std::wstring text;
};

// The "Viewer" key's values (and "Copy Find Text" from "Configuration", the four viewer colours from "Colors")
struct ConfigViewerValues
{
    bool copyFindText = true; // CopyFindText
    bool eolCrlf = true;      // EOL_CRLF ... every line end on by default
    bool eolCr = true;
    bool eolLf = true;
    bool eolNull = true;
    int tabSize = 8;           // TabSize
    bool savePosition = false; // SavePosition: "Set to position of Salamander's main window"
    std::optional<ViewerPlacement> placement; // WindowPlacement (length != 0)
    std::wstring textMasks = L"*.txt;*.602;*.xml"; // TextModeMasks
    std::wstring hexMasks;                          // HexModeMasks
    int defViewMode = 0;       // DefViewMode: 0 Auto-Select, 1 Text, 2 Hex
    bool wrapText = true;      // WrapText
    bool autoCopySelection = false;
    bool goToOffsetIsHex = true;
    bool useCustomFont = false; // UseCustomViewerFont
    ViewerFont font;            // ViewerLogFont
    std::array<std::uint32_t, ViewerColorsCount> colors = {Rgbf(0, 0, 0, ColorDefaultFlag), Rgbf(255, 255, 255, ColorDefaultFlag),
                                                           Rgbf(255, 255, 255, ColorDefaultFlag), Rgbf(0, 0, 0, ColorDefaultFlag)};
    ViewerFindSettings find;
};

// ---- the associations ----------------------------------------------------------------------------------------------

constexpr int AssociationExternal = 0; // VIEWER_EXTERNAL
constexpr int AssociationInternal = 1; // VIEWER_INTERNAL; a plugin's viewer: -(its index + 1)

// CViewerMasksItem: the masks, the viewer's type and, for an external one, its command, arguments and folder
struct ViewerAssociationItem
{
    std::wstring masks;
    std::wstring command;
    std::wstring arguments = L"\"$(Name)\"";
    std::wstring initDir = L"$(FullPath)";
    int type = AssociationInternal;
    bool operator==(const ViewerAssociationItem& o) const
    {
        return masks == o.masks && command == o.command && arguments == o.arguments && initDir == o.initDir && type == o.type;
    }
};

// CEditorMasksItem
struct EditorAssociationItem
{
    std::wstring masks;
    std::wstring command;
    std::wstring arguments = L"\"$(Name)\"";
    std::wstring initDir = L"$(FullPath)";
    bool operator==(const EditorAssociationItem& o) const
    {
        return masks == o.masks && command == o.command && arguments == o.arguments && initDir == o.initDir;
    }
};

struct ConfigAssociations
{
    std::vector<ViewerAssociationItem> viewers;    // ViewerMasks ("Viewers")
    std::vector<ViewerAssociationItem> altViewers; // AltViewerMasks ("Alternative Viewers")
    std::vector<EditorAssociationItem> editors;    // EditorMasks ("Editors")
};

inline ViewerAssociationItem ViewerItem(const std::wstring& masks, int type)
{
    ViewerAssociationItem item;
    item.masks = masks;
    item.type = type;
    return item;
}

// CMainWindow's constructor (main_window_ui_basics.cpp:381-457): F3's list - the IE viewer (the 4th plugin) for web
// pages, TAR (the 2nd) for *.rpm, the internal viewer for the rest; Alt+F3's - the internal viewer for everything;
// one editor, *.* with notepad.exe "$(Name)" in $(FullPath)
inline ConfigAssociations DefaultAssociations()
{
    ConfigAssociations a;
    a.viewers = {ViewerItem(L"*.htm;*.html;*.xml;*.mht", -4), ViewerItem(L"*.rpm", -2), ViewerItem(L"*.*", AssociationInternal)};
    a.altViewers = {ViewerItem(L"*.*", AssociationInternal)};
    EditorAssociationItem editor;
    editor.masks = L"*.*";
    editor.command = L"notepad.exe";
    a.editors = {editor};
    return a;
}

// The first association whose masks take 'name' (a bare file name); a plugin's viewer passed over when
// 'pluginViews' does not take the file (the Qt build loads none). -1: none matches
template <class Item, class PluginViews>
int ChooseAssociation(const std::vector<Item>& items, const std::wstring& name, const MaskFolds& folds, PluginViews pluginViews)
{
    for (size_t i = 0; i < items.size(); i++)
    {
        MaskGroup masks;
        int error = 0;
        if (!masks.Prepare(items[i].masks, false, error) || !masks.Agree(name.c_str(), nullptr, folds))
            continue;
        if (!pluginViews(items[i]))
            continue;
        return static_cast<int>(i);
    }
    return -1;
}

// GetViewersAssoc(VIEWER_INTERNAL): every mask of the list's internal viewer, joined (Other Files' filter)
inline std::wstring InternalViewerMasks(const std::vector<ViewerAssociationItem>& items)
{
    std::wstring masks;
    for (const ViewerAssociationItem& a : items)
        if (a.type == AssociationInternal)
            masks += (masks.empty() ? L"" : L";") + a.masks;
    return masks;
}

// ViewFileWith's menu (FillViewWithData, files_window_view_edit.cpp:1660-1718): every viewer of the normal then the
// alternate list once - an external one not when an earlier line has the same command, arguments and folder (no case),
// another not when an earlier line has its type; EditFileWith's (FillEditWithData): every editor once per command,
// arguments and folder. The indices into 'normal' then 'alternate' (alternate's offset by normal's size).
namespace config_viewer_detail
{
inline bool SameNoCase(const std::wstring& a, const std::wstring& b)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); i++)
        if (std::towlower(a[i]) != std::towlower(b[i]))
            return false;
    return true;
}
} // namespace config_viewer_detail

inline std::vector<int> ViewWithList(const std::vector<ViewerAssociationItem>& normal, const std::vector<ViewerAssociationItem>& alternate)
{
    using config_viewer_detail::SameNoCase;
    std::vector<const ViewerAssociationItem*> all;
    for (const ViewerAssociationItem& a : normal)
        all.push_back(&a);
    for (const ViewerAssociationItem& a : alternate)
        all.push_back(&a);
    std::vector<int> out;
    for (size_t i = 0; i < all.size(); i++)
    {
        const ViewerAssociationItem& item = *all[i];
        bool seen = false;
        for (int j : out)
        {
            const ViewerAssociationItem& o = *all[static_cast<size_t>(j)];
            seen = item.type == AssociationExternal
                       ? SameNoCase(item.command, o.command) && SameNoCase(item.arguments, o.arguments) && SameNoCase(item.initDir, o.initDir)
                       : item.type == o.type;
            if (seen)
                break;
        }
        if (!seen)
            out.push_back(static_cast<int>(i));
    }
    return out;
}

inline std::vector<int> EditWithList(const std::vector<EditorAssociationItem>& editors)
{
    using config_viewer_detail::SameNoCase;
    std::vector<int> out;
    for (size_t i = 0; i < editors.size(); i++)
    {
        bool seen = false;
        for (int j : out)
        {
            const EditorAssociationItem& o = editors[static_cast<size_t>(j)];
            seen |= SameNoCase(o.command, editors[i].command) && SameNoCase(o.arguments, editors[i].arguments) &&
                    SameNoCase(o.initDir, editors[i].initDir);
        }
        if (!seen)
            out.push_back(static_cast<int>(i));
    }
    return out;
}

// ---- the pages' checks ---------------------------------------------------------------------------------------------

enum class AssociationField
{
    Masks,
    Command,
    Arguments,
    InitDir,
};

struct AssociationProblem
{
    int index = -1;
    AssociationField field = AssociationField::Masks;
    std::uint32_t textId = 0; // the message's string (IDS_INCORRECTSYNTAX, IDS_INVALIDPATH ...); 0: none
    std::wstring argument;
    int position1 = 0, position2 = 0;
};

// CMaskGroup::PrepareMasks with '|' refused (Validate: GetViewersAssoc cannot merge a negation): false with the error's
// position
inline bool AssociationMasksValid(const std::wstring& masks, int& errorPos)
{
    const size_t bar = masks.find(L'|');
    if (bar != std::wstring::npos)
    {
        errorPos = static_cast<int>(bar);
        return false;
    }
    MaskGroup group;
    errorPos = 0;
    return group.Prepare(masks, false, errorPos);
}

// ValidateCommandFile, ValidateArguments, ValidateInitDir (execute.cpp:1705-1763) through the user menu's checks
inline bool ExternalRunValid(const std::wstring& command, const std::wstring& arguments, const std::wstring& initDir, int index,
                             AssociationProblem& problem)
{
    UserMenuItemValue item;
    item.command = command;
    item.arguments = arguments;
    item.initDir = initDir;
    item.type = UserMenuItemType::Item;
    ConfigUserMenuProblem p;
    if (ConfigUserMenuValid({item}, p))
        return true;
    problem.index = index;
    problem.field = p.field == ConfigUserMenuField::Command     ? AssociationField::Command
                    : p.field == ConfigUserMenuField::Arguments ? AssociationField::Arguments
                                                                : AssociationField::InitDir;
    problem.textId = p.textId;
    problem.argument = p.argument;
    problem.position1 = p.position1;
    problem.position2 = p.position2;
    return false;
}

// CCfgPageViewers::Validate: each line's masks, then an external viewer's command, arguments and folder; the first
// problem stops
inline bool ViewerAssociationsValid(const std::vector<ViewerAssociationItem>& items, std::uint32_t incorrectSyntaxId,
                                    AssociationProblem& problem)
{
    for (size_t i = 0; i < items.size(); i++)
    {
        int error = 0;
        if (!AssociationMasksValid(items[i].masks, error))
        {
            problem = AssociationProblem();
            problem.index = static_cast<int>(i);
            problem.textId = incorrectSyntaxId;
            problem.position1 = error;
            problem.position2 = error + 1;
            return false;
        }
        if (items[i].type == AssociationExternal &&
            !ExternalRunValid(items[i].command, items[i].arguments, items[i].initDir, static_cast<int>(i), problem))
            return false;
    }
    return true;
}

// CCfgPageEditors::Validate
inline bool EditorAssociationsValid(const std::vector<EditorAssociationItem>& items, std::uint32_t incorrectSyntaxId,
                                    AssociationProblem& problem)
{
    for (size_t i = 0; i < items.size(); i++)
    {
        int error = 0;
        if (!AssociationMasksValid(items[i].masks, error))
        {
            problem = AssociationProblem();
            problem.index = static_cast<int>(i);
            problem.textId = incorrectSyntaxId;
            problem.position1 = error;
            problem.position2 = error + 1;
            return false;
        }
        if (!ExternalRunValid(items[i].command, items[i].arguments, items[i].initDir, static_cast<int>(i), problem))
            return false;
    }
    return true;
}

// CCfgPageViewer::Validate's tab size (1 to 30)
inline bool TabSizeValid(int tabSize) { return tabSize > 0 && tabSize <= 30; }

// The mode a file opens in (FileChanged's detectFileType): DefViewMode 1 text (and a question before hex), 2 hex;
// Auto-Select (0): the Force Text masks, then the Force Hex masks, else the bytes decide (-1). 'quiet' whether a long
// line may switch to hex without a question
inline int ChooseDefaultMode(int defViewMode, const std::wstring& name, const MaskFolds& folds, const std::wstring& textMasks,
                             const std::wstring& hexMasks, bool& quiet)
{
    auto agrees = [&](const std::wstring& masks) {
        MaskGroup group;
        int error = 0;
        return !masks.empty() && group.Prepare(masks, false, error) && group.Agree(name.c_str(), nullptr, folds);
    };
    quiet = true;
    if (defViewMode == 0)
    {
        if (agrees(textMasks))
        {
            quiet = false;
            return 1;
        }
        if (agrees(hexMasks))
            return 2;
        return 0;
    }
    if (defViewMode == 1)
        quiet = false;
    return defViewMode;
}

// ---- the profile ---------------------------------------------------------------------------------------------------

namespace config_viewer_detail
{
inline void ReadFlag(IRegistry& registry, HKEY key, const wchar_t* name, bool& value)
{
    DWORD read = 0;
    if (registry.GetDWord(key, name, read).success)
        value = read != 0;
}
inline void ReadNumber(IRegistry& registry, HKEY key, const wchar_t* name, int& value)
{
    DWORD read = 0;
    if (registry.GetDWord(key, name, read).success)
        value = static_cast<int>(read);
}
inline void ClearKey(IRegistry& registry, HKEY key)
{
    std::vector<std::wstring> old;
    if (registry.EnumSubKeys(key, old).success)
        for (const std::wstring& name : old)
            registry.DeleteKeyRecursive(key, name.c_str());
    std::vector<std::wstring> values;
    if (registry.EnumValues(key, values).success)
        for (const std::wstring& name : values)
            registry.DeleteValue(key, name.c_str());
}
} // namespace config_viewer_detail

// LoadConfig's "Viewer" key (main_window_config_persistence.cpp:4097-4169): the values present read over 'values'
inline void SalReadViewerConfig(IRegistry& registry, HKEY viewer, ConfigViewerValues& values)
{
    using namespace config_viewer_detail;
    ReadFlag(registry, viewer, L"Forward Direction", values.find.forward);
    ReadFlag(registry, viewer, L"Whole Words", values.find.wholeWords);
    ReadFlag(registry, viewer, L"Case Sensitive", values.find.caseSensitive);
    ReadFlag(registry, viewer, L"Regular Expression", values.find.regular);
    std::wstring text;
    if (registry.GetString(viewer, L"Find Text", text).success)
        values.find.text = text;
    ReadFlag(registry, viewer, L"HEX-mode", values.find.hexMode);
    ReadFlag(registry, viewer, L"EOL CRLF", values.eolCrlf);
    ReadFlag(registry, viewer, L"EOL CR", values.eolCr);
    ReadFlag(registry, viewer, L"EOL LF", values.eolLf);
    ReadFlag(registry, viewer, L"EOL NULL", values.eolNull);
    ReadNumber(registry, viewer, L"Tabelator Size", values.tabSize);
    ReadNumber(registry, viewer, L"Default Mode", values.defViewMode);
    if (values.defViewMode < 0 || values.defViewMode > 2)
        values.defViewMode = 0;
    if (registry.GetString(viewer, L"Text Masks", text).success)
        values.textMasks = text;
    if (registry.GetString(viewer, L"Hex Masks", text).success)
        values.hexMasks = text;
    ReadFlag(registry, viewer, L"Viewer Use Custom Font", values.useCustomFont);
    ViewerFont font;
    if ((registry.GetString(viewer, L"Viewer Font W", text).success && ParseViewerFont(text, font)) ||
        (registry.GetString(viewer, L"Viewer Font", text).success && ParseViewerFont(text, font)))
        values.font = font;
    ReadFlag(registry, viewer, L"Wrap Text", values.wrapText);
    ReadFlag(registry, viewer, L"Auto-Copy Selection", values.autoCopySelection);
    ReadFlag(registry, viewer, L"Go to Offset Is Hex", values.goToOffsetIsHex);
    ReadFlag(registry, viewer, L"Save Window Position", values.savePosition);
    ViewerPlacement p;
    DWORD l = 0, r = 0, t = 0, b = 0, s = 0;
    if (registry.GetDWord(viewer, L"Left", l).success && registry.GetDWord(viewer, L"Right", r).success &&
        registry.GetDWord(viewer, L"Top", t).success && registry.GetDWord(viewer, L"Bottom", b).success &&
        registry.GetDWord(viewer, L"Show", s).success)
    {
        p.left = static_cast<int>(l);
        p.right = static_cast<int>(r);
        p.top = static_cast<int>(t);
        p.bottom = static_cast<int>(b);
        p.show = static_cast<int>(s);
        values.placement = p;
    }
}

// SaveConfig's "Viewer" key (main_window_config_persistence.cpp:2387-2444)
inline void SalWriteViewerConfig(IRegistry& registry, HKEY viewer, const ConfigViewerValues& values)
{
    auto flag = [&](const wchar_t* name, bool on) { registry.SetDWord(viewer, name, on ? 1 : 0); };
    flag(L"Forward Direction", values.find.forward);
    flag(L"Whole Words", values.find.wholeWords);
    flag(L"Case Sensitive", values.find.caseSensitive);
    flag(L"Regular Expression", values.find.regular);
    registry.SetString(viewer, L"Find Text", values.find.text.c_str());
    flag(L"HEX-mode", values.find.hexMode);
    flag(L"EOL CRLF", values.eolCrlf);
    flag(L"EOL CR", values.eolCr);
    flag(L"EOL LF", values.eolLf);
    flag(L"EOL NULL", values.eolNull);
    registry.SetDWord(viewer, L"Tabelator Size", static_cast<DWORD>(values.tabSize));
    registry.SetDWord(viewer, L"Default Mode", static_cast<DWORD>(values.defViewMode));
    registry.SetString(viewer, L"Text Masks", values.textMasks.c_str());
    registry.SetString(viewer, L"Hex Masks", values.hexMasks.c_str());
    flag(L"Viewer Use Custom Font", values.useCustomFont);
    registry.SetString(viewer, L"Viewer Font W", FormatViewerFont(values.font).c_str());
    flag(L"Wrap Text", values.wrapText);
    flag(L"Auto-Copy Selection", values.autoCopySelection);
    flag(L"Go to Offset Is Hex", values.goToOffsetIsHex);
    flag(L"Save Window Position", values.savePosition);
    if (values.placement)
    {
        registry.SetDWord(viewer, L"Left", static_cast<DWORD>(values.placement->left));
        registry.SetDWord(viewer, L"Right", static_cast<DWORD>(values.placement->right));
        registry.SetDWord(viewer, L"Top", static_cast<DWORD>(values.placement->top));
        registry.SetDWord(viewer, L"Bottom", static_cast<DWORD>(values.placement->bottom));
        registry.SetDWord(viewer, L"Show", static_cast<DWORD>(values.placement->show));
    }
}

// "Colors": the viewer's four (LoadRGBF / SaveRGBF: a DWORD, RGBF)
constexpr const wchar_t* ViewerColorNames[ViewerColorsCount] = {L"Viewer Fg Normal", L"Viewer Bk Normal", L"Viewer Fg Selected",
                                                                 L"Viewer Bk Selected"};

inline void SalReadViewerColors(IRegistry& registry, HKEY colors, ConfigViewerValues& values)
{
    for (int i = 0; i < ViewerColorsCount; i++)
    {
        DWORD read = 0;
        if (registry.GetDWord(colors, ViewerColorNames[i], read).success)
            values.colors[static_cast<size_t>(i)] = read;
    }
}

inline void SalWriteViewerColors(IRegistry& registry, HKEY colors, const ConfigViewerValues& values)
{
    for (int i = 0; i < ViewerColorsCount; i++)
        registry.SetDWord(colors, ViewerColorNames[i], values.colors[static_cast<size_t>(i)]);
}

// LoadViewers: "1", "2", ... while each is there; one without its masks, with a '|' in them or without its type is
// left out and the later ones still read; the command, arguments and folder when there. The list read only when the
// key is there (else the defaults stay)
inline std::optional<std::vector<ViewerAssociationItem>> SalReadViewers(IRegistry& registry, HKEY root, const wchar_t* name)
{
    HKEY key = NULL;
    if (!registry.OpenKeyRead(root, name, key).success)
        return std::nullopt;
    std::vector<ViewerAssociationItem> items;
    for (int i = 1;; i++)
    {
        HKEY sub = NULL;
        if (!registry.OpenKeyRead(key, std::to_wstring(i).c_str(), sub).success)
            break;
        ViewerAssociationItem item;
        DWORD type = 0;
        const bool good = registry.GetString(sub, L"Masks", item.masks).success && item.masks.find(L'|') == std::wstring::npos &&
                          registry.GetDWord(sub, L"Type", type).success;
        if (good)
        {
            item.type = static_cast<int>(type);
            if (!registry.GetString(sub, L"Command", item.command).success)
                item.command.clear();
            if (!registry.GetString(sub, L"Arguments", item.arguments).success)
                item.arguments.clear();
            if (!registry.GetString(sub, L"Initial Directory", item.initDir).success)
                item.initDir.clear();
            items.push_back(item);
        }
        registry.CloseKey(sub);
    }
    registry.CloseKey(key);
    return items;
}

// SaveViewers: the key emptied, each line with its masks, the non-empty command, arguments and folder, its type
inline void SalWriteViewers(IRegistry& registry, HKEY root, const wchar_t* name, const std::vector<ViewerAssociationItem>& items)
{
    HKEY key = NULL;
    if (!registry.CreateKey(root, name, key).success)
        return;
    config_viewer_detail::ClearKey(registry, key);
    for (size_t i = 0; i < items.size(); i++)
    {
        HKEY sub = NULL;
        if (!registry.CreateKey(key, std::to_wstring(i + 1).c_str(), sub).success)
            break;
        const ViewerAssociationItem& item = items[i];
        registry.SetString(sub, L"Masks", item.masks.c_str());
        if (!item.command.empty())
            registry.SetString(sub, L"Command", item.command.c_str());
        if (!item.arguments.empty())
            registry.SetString(sub, L"Arguments", item.arguments.c_str());
        if (!item.initDir.empty())
            registry.SetString(sub, L"Initial Directory", item.initDir.c_str());
        registry.SetDWord(sub, L"Type", static_cast<DWORD>(item.type));
        registry.CloseKey(sub);
    }
    registry.CloseKey(key);
}

// LoadEditors: one without its masks left out, the later ones still read
inline std::optional<std::vector<EditorAssociationItem>> SalReadEditors(IRegistry& registry, HKEY root)
{
    HKEY key = NULL;
    if (!registry.OpenKeyRead(root, L"Editors", key).success)
        return std::nullopt;
    std::vector<EditorAssociationItem> items;
    for (int i = 1;; i++)
    {
        HKEY sub = NULL;
        if (!registry.OpenKeyRead(key, std::to_wstring(i).c_str(), sub).success)
            break;
        EditorAssociationItem item;
        const bool good = registry.GetString(sub, L"Masks", item.masks).success;
        if (good)
        {
            if (!registry.GetString(sub, L"Command", item.command).success)
                item.command.clear();
            if (!registry.GetString(sub, L"Arguments", item.arguments).success)
                item.arguments.clear();
            if (!registry.GetString(sub, L"Initial Directory", item.initDir).success)
                item.initDir.clear();
            items.push_back(item);
        }
        registry.CloseKey(sub);
    }
    registry.CloseKey(key);
    return items;
}

// SaveEditors: every field written, empty ones too
inline void SalWriteEditors(IRegistry& registry, HKEY root, const std::vector<EditorAssociationItem>& items)
{
    HKEY key = NULL;
    if (!registry.CreateKey(root, L"Editors", key).success)
        return;
    config_viewer_detail::ClearKey(registry, key);
    for (size_t i = 0; i < items.size(); i++)
    {
        HKEY sub = NULL;
        if (!registry.CreateKey(key, std::to_wstring(i + 1).c_str(), sub).success)
            break;
        registry.SetString(sub, L"Masks", items[i].masks.c_str());
        registry.SetString(sub, L"Command", items[i].command.c_str());
        registry.SetString(sub, L"Arguments", items[i].arguments.c_str());
        registry.SetString(sub, L"Initial Directory", items[i].initDir.c_str());
        registry.CloseKey(sub);
    }
    registry.CloseKey(key);
}
} // namespace sally::viewer
