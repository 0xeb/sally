// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "command_actions.h"
#include "encoding_actions.h"
#include "filecomp.rh2"
#include <cwchar>
namespace sally::filecomp
{
namespace
{
constexpr ActionDefinition Actions[] = {
    {L"palette", SALLY_ACTION_ADAPTER_PALETTE, PaletteCommand, IDS_ACTION_PALETTE},
    {L"comparison.exit", CM_EXIT, CM_EXIT, IDS_ACTION_CM_EXIT},
    {L"comparison.maximize", CM_MAXIMIZE, CM_MAXIMIZE, IDS_ACTION_CM_MAXIMIZE},
    {L"comparison.horizontal", CM_VIEW_HORIZONTAL, CM_VIEW_HORIZONTAL, IDS_ACTION_CM_VIEW_HORIZONTAL},
    {L"comparison.copy", CM_COPY, CM_COPY, IDS_ACTION_CM_COPY},
    {L"comparison.first", CM_FIRSTDIFF, CM_FIRSTDIFF, IDS_ACTION_CM_FIRSTDIFF},
    {L"comparison.previous", CM_PREVDIFF, CM_PREVDIFF, IDS_ACTION_CM_PREVDIFF},
    {L"comparison.next", CM_NEXTDIFF, CM_NEXTDIFF, IDS_ACTION_CM_NEXTDIFF},
    {L"comparison.last", CM_LASTDIFF, CM_LASTDIFF, IDS_ACTION_CM_LASTDIFF},
    {L"comparison.select-all", CM_SELECTALL, CM_SELECTALL, IDS_ACTION_CM_SELECTALL},
    {L"comparison.compare", CM_COMPARE, CM_COMPARE, IDS_ACTION_CM_COMPARE},
    {L"comparison.recompare", CM_RECOMPARE, CM_RECOMPARE, IDS_ACTION_CM_RECOMPARE},
    {L"comparison.only-differences", CM_ONLYDIFFERENCES, CM_ONLYDIFFERENCES, IDS_ACTION_CM_ONLYDIFFERENCES},
    {L"comparison.configuration", CM_OPTIONS, CM_OPTIONS, IDS_ACTION_CM_OPTIONS},
    {L"comparison.whitespace", CM_SHOWWHITESPACE, CM_SHOWWHITESPACE, IDS_ACTION_CM_SHOWWHITESPACE},
    {L"comparison.caret", CM_SHOWCARET, CM_SHOWCARET, IDS_ACTION_CM_SHOWCARET},
    {L"comparison.focus-differences", CM_CBACTIVATE, CM_CBACTIVATE, IDS_ACTION_CM_CBACTIVATE},
    {L"comparison.switch-pane", CM_SWITCHWINDOW, CM_SWITCHWINDOW, IDS_ACTION_CM_SWITCHWINDOW},
    {L"comparison.help", CM_HELP, CM_HELP, IDS_ACTION_CM_HELP},
    {L"comparison.about", CM_ABOUT, CM_ABOUT, IDS_ACTION_CM_ABOUT},
    {L"comparison.detailed-differences", CM_DETAILDIFF, CM_DETAILDIFF, IDS_ACTION_CM_DETAILDIFF},
    {L"comparison.maximize-first", CM_MAXLEFTVIEW, CM_MAXLEFTVIEW, IDS_ACTION_CM_MAXLEFTVIEW},
    {L"comparison.maximize-second", CM_MAXRIGHTVIEW, CM_MAXRIGHTVIEW, IDS_ACTION_CM_MAXRIGHTVIEW},
    {L"comparison.equal-panes", CM_SAMESIZEVIEW, CM_SAMESIZEVIEW, IDS_ACTION_CM_SAMESIZEVIEW},
    {L"comparison.cycle-forward", CM_CYCLEVIEW, CM_CYCLEVIEW, IDS_ACTION_CM_CYCLEVIEW},
    {L"comparison.cycle-backward", CM_ANTICYCLEVIEW, CM_ANTICYCLEVIEW, IDS_ACTION_CM_ANTICYCLEVIEW},
    {L"comparison.keyboard-help", CM_HELPKEYBOARD, CM_HELPKEYBOARD, IDS_ACTION_CM_HELPKEYBOARD},
    {L"comparison.auto-copy", CM_AUTOCOPY, CM_AUTOCOPY, IDS_ACTION_CM_AUTOCOPY},
    {L"comparison.word-wrap", CM_WORDWRAP, CM_WORDWRAP, IDS_ACTION_CM_WORDWRAP},
};
struct DialogDefinition { const wchar_t* Context; ActionDefinition Action; };
constexpr DialogDefinition Dialogs[] = {
    {L"selection", {L"selection.palette", SALLY_ACTION_ADAPTER_PALETTE, 61000, 13100}},
    {L"advanced", {L"advanced.palette", SALLY_ACTION_ADAPTER_PALETTE, 61000, 13101}},
    {L"configuration.general", {L"configuration.general.palette", SALLY_ACTION_ADAPTER_PALETTE, 61000, 13102}},
    {L"configuration.colors", {L"configuration.colors.palette", SALLY_ACTION_ADAPTER_PALETTE, 61000, 13103}},
    {L"configuration.defaults", {L"configuration.defaults.palette", SALLY_ACTION_ADAPTER_PALETTE, 61000, 13104}},
    {L"selection", {L"selection.browse-first", 104, 104, 13105}},
    {L"selection", {L"selection.browse-second", 105, 105, 13106}},
    {L"selection", {L"selection.advanced", 103, 103, 13107}},
    {L"configuration.general", {L"configuration.font.custom", 624, 624, 13108}},
    {L"configuration.general", {L"configuration.font.automatic", 625, 625, 13109}},
    {L"configuration.colors", {L"configuration.colors.reset", 120, 120, 13110}},
    {L"configuration.colors", {L"configuration.color.0.custom", 62200, 62200, 13111}},
    {L"configuration.colors", {L"configuration.color.0.automatic", 62201, 62201, 13112}},
    {L"configuration.colors", {L"configuration.color.5.custom", 62210, 62210, 13113}},
    {L"configuration.colors", {L"configuration.color.5.automatic", 62211, 62211, 13114}},
    {L"configuration.colors", {L"configuration.color.12.custom", 62224, 62224, 13115}},
    {L"configuration.colors", {L"configuration.color.12.automatic", 62225, 62225, 13116}},
    {L"configuration.colors", {L"configuration.color.19.custom", 62238, 62238, 13117}},
    {L"configuration.colors", {L"configuration.color.19.automatic", 62239, 62239, 13118}},
    {L"configuration.colors", {L"configuration.color.28.custom", 62256, 62256, 13119}},
    {L"configuration.colors", {L"configuration.color.28.automatic", 62257, 62257, 13120}},
    {L"configuration.colors", {L"configuration.color.29.custom", 62258, 62258, 13121}},
    {L"configuration.colors", {L"configuration.color.29.automatic", 62259, 62259, 13122}},
    {L"configuration.colors", {L"configuration.color.1.custom", 62202, 62202, 13123}},
    {L"configuration.colors", {L"configuration.color.1.automatic", 62203, 62203, 13124}},
    {L"configuration.colors", {L"configuration.color.6.custom", 62212, 62212, 13125}},
    {L"configuration.colors", {L"configuration.color.6.automatic", 62213, 62213, 13126}},
    {L"configuration.colors", {L"configuration.color.15.custom", 62230, 62230, 13127}},
    {L"configuration.colors", {L"configuration.color.15.automatic", 62231, 62231, 13128}},
    {L"configuration.colors", {L"configuration.color.22.custom", 62244, 62244, 13129}},
    {L"configuration.colors", {L"configuration.color.22.automatic", 62245, 62245, 13130}},
    {L"configuration.colors", {L"configuration.color.3.custom", 62206, 62206, 13131}},
    {L"configuration.colors", {L"configuration.color.3.automatic", 62207, 62207, 13132}},
    {L"configuration.colors", {L"configuration.color.8.custom", 62216, 62216, 13133}},
    {L"configuration.colors", {L"configuration.color.8.automatic", 62217, 62217, 13134}},
    {L"configuration.colors", {L"configuration.color.17.custom", 62234, 62234, 13135}},
    {L"configuration.colors", {L"configuration.color.17.automatic", 62235, 62235, 13136}},
    {L"configuration.colors", {L"configuration.color.24.custom", 62248, 62248, 13137}},
    {L"configuration.colors", {L"configuration.color.24.automatic", 62249, 62249, 13138}},
    {L"configuration.colors", {L"configuration.color.13.custom", 62226, 62226, 13139}},
    {L"configuration.colors", {L"configuration.color.13.automatic", 62227, 62227, 13140}},
    {L"configuration.colors", {L"configuration.color.20.custom", 62240, 62240, 13141}},
    {L"configuration.colors", {L"configuration.color.20.automatic", 62241, 62241, 13142}},
    {L"configuration.colors", {L"configuration.color.10.custom", 62220, 62220, 13143}},
    {L"configuration.colors", {L"configuration.color.10.automatic", 62221, 62221, 13144}},
    {L"configuration.colors", {L"configuration.color.26.custom", 62252, 62252, 13145}},
    {L"configuration.colors", {L"configuration.color.26.automatic", 62253, 62253, 13146}},
    {L"configuration.colors", {L"configuration.color.2.custom", 62204, 62204, 13147}},
    {L"configuration.colors", {L"configuration.color.2.automatic", 62205, 62205, 13148}},
    {L"configuration.colors", {L"configuration.color.7.custom", 62214, 62214, 13149}},
    {L"configuration.colors", {L"configuration.color.7.automatic", 62215, 62215, 13150}},
    {L"configuration.colors", {L"configuration.color.16.custom", 62232, 62232, 13151}},
    {L"configuration.colors", {L"configuration.color.16.automatic", 62233, 62233, 13152}},
    {L"configuration.colors", {L"configuration.color.23.custom", 62246, 62246, 13153}},
    {L"configuration.colors", {L"configuration.color.23.automatic", 62247, 62247, 13154}},
    {L"configuration.colors", {L"configuration.color.4.custom", 62208, 62208, 13155}},
    {L"configuration.colors", {L"configuration.color.4.automatic", 62209, 62209, 13156}},
    {L"configuration.colors", {L"configuration.color.9.custom", 62218, 62218, 13157}},
    {L"configuration.colors", {L"configuration.color.9.automatic", 62219, 62219, 13158}},
    {L"configuration.colors", {L"configuration.color.18.custom", 62236, 62236, 13159}},
    {L"configuration.colors", {L"configuration.color.18.automatic", 62237, 62237, 13160}},
    {L"configuration.colors", {L"configuration.color.25.custom", 62250, 62250, 13161}},
    {L"configuration.colors", {L"configuration.color.25.automatic", 62251, 62251, 13162}},
    {L"configuration.colors", {L"configuration.color.14.custom", 62228, 62228, 13163}},
    {L"configuration.colors", {L"configuration.color.14.automatic", 62229, 62229, 13164}},
    {L"configuration.colors", {L"configuration.color.21.custom", 62242, 62242, 13165}},
    {L"configuration.colors", {L"configuration.color.21.automatic", 62243, 62243, 13166}},
    {L"configuration.colors", {L"configuration.color.11.custom", 62222, 62222, 13167}},
    {L"configuration.colors", {L"configuration.color.11.automatic", 62223, 62223, 13168}},
    {L"configuration.colors", {L"configuration.color.27.custom", 62254, 62254, 13169}},
    {L"configuration.colors", {L"configuration.color.27.automatic", 62255, 62255, 13170}},
    {L"advanced", {L"advanced.encoding.0.automatic", 62000, 62000, 13171}},
    {L"advanced", {L"advanced.encoding.0.ascii", 62001, 62001, 13172}},
    {L"advanced", {L"advanced.encoding.0.ascii-auto", 62002, 62002, 13173}},
    {L"advanced", {L"advanced.encoding.0.utf8", 62003, 62003, 13174}},
    {L"advanced", {L"advanced.encoding.0.utf16-le", 62004, 62004, 13175}},
    {L"advanced", {L"advanced.encoding.0.utf16-be", 62005, 62005, 13176}},
    {L"advanced", {L"advanced.encoding.0.utf32-le", 62006, 62006, 13177}},
    {L"advanced", {L"advanced.encoding.0.utf32-be", 62007, 62007, 13178}},
    {L"advanced", {L"advanced.encoding.1.automatic", 62008, 62008, 13179}},
    {L"advanced", {L"advanced.encoding.1.ascii", 62009, 62009, 13180}},
    {L"advanced", {L"advanced.encoding.1.ascii-auto", 62010, 62010, 13181}},
    {L"advanced", {L"advanced.encoding.1.utf8", 62011, 62011, 13182}},
    {L"advanced", {L"advanced.encoding.1.utf16-le", 62012, 62012, 13183}},
    {L"advanced", {L"advanced.encoding.1.utf16-be", 62013, 62013, 13184}},
    {L"advanced", {L"advanced.encoding.1.utf32-le", 62014, 62014, 13185}},
    {L"advanced", {L"advanced.encoding.1.utf32-be", 62015, 62015, 13186}},
    {L"configuration.defaults", {L"configuration.defaults.encoding.0.automatic", 62100, 62100, 13187}},
    {L"configuration.defaults", {L"configuration.defaults.encoding.0.ascii", 62101, 62101, 13188}},
    {L"configuration.defaults", {L"configuration.defaults.encoding.0.ascii-auto", 62102, 62102, 13189}},
    {L"configuration.defaults", {L"configuration.defaults.encoding.0.utf8", 62103, 62103, 13190}},
    {L"configuration.defaults", {L"configuration.defaults.encoding.0.utf16-le", 62104, 62104, 13191}},
    {L"configuration.defaults", {L"configuration.defaults.encoding.0.utf16-be", 62105, 62105, 13192}},
    {L"configuration.defaults", {L"configuration.defaults.encoding.0.utf32-le", 62106, 62106, 13193}},
    {L"configuration.defaults", {L"configuration.defaults.encoding.0.utf32-be", 62107, 62107, 13194}},
    {L"configuration.defaults", {L"configuration.defaults.encoding.1.automatic", 62108, 62108, 13195}},
    {L"configuration.defaults", {L"configuration.defaults.encoding.1.ascii", 62109, 62109, 13196}},
    {L"configuration.defaults", {L"configuration.defaults.encoding.1.ascii-auto", 62110, 62110, 13197}},
    {L"configuration.defaults", {L"configuration.defaults.encoding.1.utf8", 62111, 62111, 13198}},
    {L"configuration.defaults", {L"configuration.defaults.encoding.1.utf16-le", 62112, 62112, 13199}},
    {L"configuration.defaults", {L"configuration.defaults.encoding.1.utf16-be", 62113, 62113, 13200}},
    {L"configuration.defaults", {L"configuration.defaults.encoding.1.utf32-le", 62114, 62114, 13201}},
    {L"configuration.defaults", {L"configuration.defaults.encoding.1.utf32-be", 62115, 62115, 13202}},
};

}
const ActionDefinition* ActionForCommand(unsigned command)
{
    if (command == CM_ALTUP) command = CM_PREVDIFF;
    if (command == CM_ALTDOWN) command = CM_NEXTDIFF;
    for (const auto& action : Actions) if (action.Command == command) return &action;
    return nullptr;
}
std::optional<plugin_actions::DialogActionIdentity> ContextCommand(const wchar_t* context, unsigned command)
{
    if (const auto entry = DialogEncodingCatalog().Find(context, command))
        return plugin_actions::DialogActionIdentity{entry->Id.c_str(), entry->Command, entry->Command};
    if (context) for (const auto& entry : Dialogs)
        if (!std::wcscmp(context, entry.Context) && entry.Action.Command == command)
            return plugin_actions::DialogActionIdentity{entry.Action.Id, entry.Action.Adapter, entry.Action.Command};
    const auto action = ActionForCommand(command);
    if (!context || std::wcscmp(context, L"comparison") || !action) return {};
    return plugin_actions::DialogActionIdentity{action->Id, action->Adapter, action->Command};
}
std::optional<plugin_actions::DialogActionIdentity> ContextAdapter(const wchar_t* context, std::uint64_t adapter)
{
    if (adapter >= 40000 && adapter < 60000)
        if (const auto entry = DialogEncodingCatalog().Find(context, static_cast<unsigned>(adapter)))
            return plugin_actions::DialogActionIdentity{entry->Id.c_str(), entry->Command, entry->Command};
    if (context) for (const auto& entry : Dialogs)
        if (!std::wcscmp(context, entry.Context) && entry.Action.Adapter == adapter)
            return plugin_actions::DialogActionIdentity{entry.Action.Id, entry.Action.Adapter, entry.Action.Command};
    if (!context || std::wcscmp(context, L"comparison")) return {};
    for (const auto& action : Actions) if (action.Adapter == adapter)
        return plugin_actions::DialogActionIdentity{action.Id, action.Adapter, action.Command};
    return {};
}
}
