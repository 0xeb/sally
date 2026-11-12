// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "CommandContext.h"

namespace sally::commands
{
enum Modifier : std::uint16_t
{
    Control = 1,
    Shift = 2,
    Alt = 4,
    Extended = 8,
};

struct Chord
{
    std::uint16_t Key = 0;
    std::uint16_t Modifiers = 0;
    bool Valid() const;
    bool operator==(const Chord& other) const;
    bool operator<(const Chord& other) const;
};

struct Binding
{
    std::wstring Context;
    Chord Key;
    bool operator==(const Binding& other) const;
};
using BindingList = std::vector<Binding>;
using BindingMap = std::map<std::wstring, BindingList>;

struct Action
{
    std::wstring Id;
    std::uint32_t LabelResource = 0;
    std::uint32_t CategoryResource = 0;
    // Owned fallback text is also useful for declarative plugin metadata. Localized
    // search records are produced by the presentation adapter, not cached DLL pointers.
    std::wstring Label;
    std::wstring Category;
    std::vector<std::wstring> Aliases;
    std::vector<std::wstring> Contexts;
    BindingList Defaults;
    bool DefaultsKnown = true;
    std::uint64_t Adapter = 0;
    bool OpensPalette = false; // explicit host service role; adapter values remain unrestricted
    // Host-owned display text; stable ownership identities remain separate.
    std::wstring Provider = L"Sally";
};

bool ValidIdentity(const std::wstring& id);

class CommandCatalog
{
public:
    explicit CommandCatalog(ContextGraph contexts);
    bool Add(Action action);
    const Action* Find(const std::wstring& id) const;
    const std::map<std::wstring, Action>& All() const { return Actions; }
    const ContextGraph& Graph() const { return Contexts; }
    bool Supports(const Action& action, const std::wstring& context) const;

private:
    ContextGraph Contexts;
    using Interval = std::pair<std::size_t, std::size_t>;
    std::map<std::wstring, Interval> Intervals;
    std::map<std::wstring, Action> Actions;
    std::map<std::wstring, std::vector<Interval>> Scopes;
};
}
