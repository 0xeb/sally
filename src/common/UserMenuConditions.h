// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

class MaskGroup;
struct MaskFolds;

namespace Sally::UserMenuConditions
{

const MaskFolds& HostMaskFolds();

enum class PanelKind
{
    Unknown,
    Disk,
    Archive,
    PluginFS,
};

enum class FocusKind
{
    None,
    File,
    Folder,
    Parent,
};

struct Context
{
    PanelKind Panel = PanelKind::Unknown;
    std::wstring Path;
    FocusKind Focus = FocusKind::None;
    std::wstring FocusName;

    bool operator==(const Context& other) const
    {
        return Panel == other.Panel && Focus == other.Focus && Path == other.Path && FocusName == other.FocusName;
    }
    bool operator!=(const Context& other) const { return !(*this == other); }
};

struct Rule
{
    bool Enabled = false;
    std::wstring FileMask;
    std::wstring FolderMask;

    bool operator==(const Rule& other) const
    {
        return Enabled == other.Enabled && FileMask == other.FileMask && FolderMask == other.FolderMask;
    }
    bool operator!=(const Rule& other) const { return !(*this == other); }
};

enum class RuleField
{
    None,
    FileMask,
    FolderMask,
};

struct RuleError
{
    RuleField Field = RuleField::None;
    int Position = 0;
};

bool IsActive(const Rule& rule);

bool Validate(const Rule& rule, RuleError& error);

std::vector<std::wstring> FolderNames(const std::wstring& path);

class PreparedRule
{
public:
    PreparedRule();
    ~PreparedRule();
    PreparedRule(const PreparedRule& other);
    PreparedRule& operator=(const PreparedRule& other);

    bool Prepare(const Rule& rule, RuleError* error = nullptr);
    const Rule& Source() const { return SourceRule; }

    bool IsVisible(const Context& context) const;

private:
    Rule SourceRule;
    bool Active = false;
    std::unique_ptr<MaskGroup> File;
    std::unique_ptr<MaskGroup> Folder;
};

class RuleCache
{
public:
    RuleCache() = default;
    RuleCache(const RuleCache&) {}
    RuleCache& operator=(const RuleCache&)
    {
        Prepared.reset();
        return *this;
    }

    bool IsVisible(const Rule& rule, const Context& context);

private:
    std::unique_ptr<PreparedRule> Prepared;
};

enum class EntryKind
{
    Command,
    SubmenuBegin,
    SubmenuEnd,
    Separator,
};

struct Entry
{
    EntryKind Kind = EntryKind::Command;
    bool RuleHides = false;
    bool OnToolbar = false;
};

std::vector<bool> MenuEntriesShown(const std::vector<Entry>& entries);

std::vector<size_t> ToolbarEntries(const std::vector<Entry>& entries);

}
