// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "FileChoiceActions.h"
#include "PluginMenuActions.h"
#include <tuple>

namespace sally::commands
{
bool FileChoice::operator==(const FileChoice& other) const
{
    return std::tie(Kind, Id, Label, Handler, ProviderInstance, ProviderGeneration, Provider, NativeCommand) ==
        std::tie(other.Kind, other.Id, other.Label, other.Handler, other.ProviderInstance, other.ProviderGeneration, other.Provider, other.NativeCommand);
}
std::wstring FileChoiceActionId(const std::wstring& id, FileChoiceScope scope)
{
    if (scope != FileChoiceScope::FindResults && scope != FileChoiceScope::MainPanel) return {};
    if (id.rfind(L"core.find.view-with.", 0) != 0 && id.rfind(L"core.find.edit-with.", 0) != 0) return {};
    return scope == FileChoiceScope::FindResults ? id : L"core.main." + id.substr(10);
}
std::wstring InternalViewerChoiceId() { return L"core.find.view-with.internal"; }
std::wstring FileChoiceMenuText(const std::wstring& label)
{
    std::wstring result;
    for (const auto unit : label)
    {
        result += unit;
        if (unit == L'&') result += unit;
    }
    return result;
}
std::wstring PluginViewerChoiceId(const std::wstring& owner)
{
    const auto encoded = PluginOwnerIdentity(owner);
    return encoded.empty() ? std::wstring{} : L"core.find.view-with.plugin." + encoded;
}
std::wstring ExternalFileChoiceId(FileChoiceKind kind, const std::wstring& command,
    const std::wstring& arguments, const std::wstring& directory)
{
    if (command.empty() || (kind != FileChoiceKind::View && kind != FileChoiceKind::Edit)) return {};
    // Length-qualified components keep embedded delimiters unambiguous. The
    // legacy With menus compare all three components case-insensitively too.
    std::wstring value;
    for (const auto* part : {&command, &arguments, &directory})
        value += std::to_wstring(part->size()) + L":" + *part;
    return (kind == FileChoiceKind::View ? L"core.find.view-with.external." : L"core.find.edit-with.external.") + ActionIdentityComponent(value);
}
std::shared_ptr<CommandCatalog> AddFileChoiceActions(const CommandCatalog& base,
    const std::vector<FileChoice>& choices, std::uint32_t viewCommand, std::uint32_t editCommand,
    std::uint32_t viewCategory, std::uint32_t editCategory, FileChoiceScope scope)
{
    auto result = std::make_shared<CommandCatalog>(base.Graph());
    for (const auto& pair : base.All())
        if (!result->Add(pair.second)) return {};
    for (const auto& choice : choices)
    {
        const bool view = choice.Kind == FileChoiceKind::View;
        const auto prefix = view ? L"core.find.view-with." : L"core.find.edit-with.";
        if ((!view && choice.Kind != FileChoiceKind::Edit) || choice.Id.rfind(prefix, 0) != 0 ||
            choice.Label.empty() || choice.Handler == 0xffffffffu) return {};
        Action action;
        action.Id = FileChoiceActionId(choice.Id, scope);
        action.Label = FileChoiceMenuText(choice.Label);
        action.Provider = choice.Provider;
        action.CategoryResource = view ? viewCategory : editCategory;
        action.Contexts = {scope == FileChoiceScope::FindResults ? L"core.find.results" : L"core.main"};
        action.Adapter = FileChoiceAdapter | (view ? viewCommand : editCommand);
        if (!result->Add(std::move(action))) return {};
    }
    return result;
}
}
