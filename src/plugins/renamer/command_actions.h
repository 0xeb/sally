// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "../shared/actions/DialogActionWindow.h"
#include "../shared/actions/ActionCallGate.h"
struct CVarStrHelpMenuItem;
struct CSalamanderVarStrEntry;
class CGUIMenuPopupAbstract;
namespace sally::renamer_actions
{
inline constexpr unsigned PaletteCommand = 61000;
struct Definition
{
    const wchar_t* Context;
    const wchar_t* Id;
    unsigned Command, Label;
    CVarStrHelpMenuItem* Syntax;
    unsigned Edit;
    bool Variable;
    const CSalamanderVarStrEntry* Variables = nullptr;
    unsigned Expansion = 0;
};
const Definition* Command(const wchar_t*, unsigned);
const Definition* Syntax(unsigned edit, const CVarStrHelpMenuItem*);
const Definition* Definitions(std::size_t& count);
std::optional<plugin_actions::DialogActionIdentity> Lookup(const wchar_t*, unsigned);
std::optional<plugin_actions::DialogActionIdentity> Adapter(const wchar_t*, std::uint64_t);
void RefreshLabels(plugin_actions::DialogActionWindow&, const wchar_t*, CGUIMenuPopupAbstract*);
plugin_actions::ActionCallGate& Calls();
extern plugin_actions::ViewerThreadLifetime Threads;
bool ExpandSyntax(HWND, const Definition&, char*);
}
