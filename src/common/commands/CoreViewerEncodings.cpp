// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CoreViewerEncodings.h"
#include <set>
namespace sally::commands
{
bool ViewerEncodingInput::operator==(const ViewerEncodingInput& other) const
{ return Ordinal == other.Ordinal && Name == other.Name && Table == other.Table; }
const ViewerEncodingAction* ViewerEncodingSnapshot::Find(unsigned ordinal) const
{
    for (const auto& action : Actions) if (action.Input.Ordinal == ordinal) return &action;
    return nullptr;
}
std::shared_ptr<const ViewerEncodingSnapshot> MakeViewerEncodingSnapshot(const std::vector<ViewerEncodingInput>& inputs)
{
    auto result = std::make_shared<ViewerEncodingSnapshot>();
    result->Inputs = inputs;
    std::set<unsigned> ordinals;
    std::set<std::wstring> identities;
    constexpr wchar_t hex[] = L"0123456789abcdef";
    for (const auto& input : inputs)
    {
        if (input.Ordinal > 49 || input.Name.empty() || input.Name.find(L'\0') != std::wstring::npos ||
            !ordinals.insert(input.Ordinal).second) return {};
        ViewerEncodingAction action;
        action.Input = input;
        for (std::size_t i = 0; i < input.Name.size() && input.Name[i] != L'\t'; ++i)
            if (input.Name[i] != L'&') action.Label += input.Name[i];
            else if (i + 1 < input.Name.size() && input.Name[i + 1] == L'&') { action.Label += L'&'; ++i; }
        if (action.Label.empty()) return {};
        action.Id = input.Ordinal ? L"core.viewer.encoding.table." : L"core.viewer.encoding.none";
        if (input.Ordinal)
        {
            // Reversible ASCII identity: no hash collision, locale fold, or
            // menu-position dependence. Length bounds come from the profile codec.
            for (const auto unit : action.Label)
                for (int shift = 12; shift >= 0; shift -= 4) action.Id += hex[(static_cast<unsigned>(unit) >> shift) & 15];
            action.Id += L'.';
            for (const auto byte : input.Table) { action.Id += hex[byte >> 4]; action.Id += hex[byte & 15]; }
        }
        if (!identities.insert(action.Id).second) return {}; // ambiguous aliases must not select an arbitrary ordinal
        result->Actions.push_back(std::move(action));
    }
    return result;
}
std::shared_ptr<CommandCatalog> AddViewerEncodingActions(const CommandCatalog& base, const ViewerEncodingSnapshot& snapshot,
    unsigned firstCommand, unsigned category)
{
    auto result = std::make_shared<CommandCatalog>(base.Graph());
    for (const auto& pair : base.All())
        if (pair.first.compare(0, 21, L"core.viewer.encoding.") && !result->Add(pair.second)) return {};
    for (const auto& row : snapshot.Actions)
    {
        if (row.Input.Ordinal > 49 || firstCommand > 0xffffu - row.Input.Ordinal) return {};
        Action action;
        action.Id = row.Id; action.Label = row.Input.Name; action.CategoryResource = category;
        action.Contexts = {L"core.viewer"}; action.Adapter = firstCommand + row.Input.Ordinal;
        if (!result->Add(std::move(action))) return {};
    }
    return result;
}
}
