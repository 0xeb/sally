// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "dialog_actions.h"
#include "encoding_actions.h"
#include "../shared/actions/DynamicActionPublisher.h"

namespace sally::filecomp
{
bool DialogActions::Initialize(HWND window, const wchar_t* context, const wchar_t* label,
    plugin_actions::DialogActionWindow::Snapshot snapshot,
    plugin_actions::DialogActionWindow::Availability available)
{
    Owner = window; Context = context;
    const auto connection = plugin_actions::GetConnection();
    if (!connection) return true;
    return Window.Initialize(connection, window, context, label, PaletteCommand, ContextCommand, ContextAdapter,
        std::move(snapshot), [this, available](unsigned command) {
            if (Executing() || !ContextCommand(Context, command) || (available && !available(command))) return false;
            if (const auto encoding = DialogEncodingCatalog().Find(Context, command))
            {
                char current[256]; // SDK byte table, never semantic text.
                return SG->GetConversionTable(nullptr, current, encoding->Input.Name.c_str()) &&
                    !memcmp(current, encoding->Input.Table.data(), sizeof(current));
            }
            return true;
        }, [this](unsigned command) {
            if (Executing()) return SALLY_ACTION_UNAVAILABLE;
            struct Invocation
            {
                DialogActions& Self;
                ~Invocation() { Self.Forward = 0; Self.Consumed = false; }
            } invocation{*this};
            Forward = command; Consumed = false;
            SendMessageW(Owner, WM_COMMAND, MAKEWPARAM(command, BN_CLICKED), reinterpret_cast<LPARAM>(GetDlgItem(Owner, command)));
            return SALLY_ACTION_OK;
        });
}
bool DialogActions::Route(unsigned command)
{
    if (!plugin_actions::GetConnection() || !ContextCommand(Context, command)) return false;
    if (Forward == command && !Consumed) { Consumed = true; return false; }
    if (Executing()) return true;
    return Window.Route(command);
}
}

void sally::filecomp::AppendEncodingFields(plugin_actions::ActionState::Fields& fields, const CCompareOptions& options)
{
    for (unsigned file = 0; file < 2; ++file)
    {
        fields.push_back({10010 + file, static_cast<std::uint32_t>(options.Encoding[file]), options.ASCII8InputEncTableName[file]});
        fields.push_back({10012 + file, static_cast<std::uint32_t>(options.Endians[file]), {}});
        fields.push_back({10014 + file, static_cast<std::uint32_t>(options.PerformASCII8InputEnc[file]), {}});
    }
}

namespace sally::filecomp
{
namespace
{
plugin_actions::DynamicActionPublisher AdvancedEncodingPublisher, DefaultEncodingPublisher;
SallyActionTextV1 EncodingText(const std::wstring& text)
{
    return {reinterpret_cast<const std::uint16_t*>(text.data()), static_cast<std::uint32_t>(text.size()), 0};
}
}
bool RefreshEncodingActions(HWND window, DialogActions* actions) noexcept
{
    try
    {
        std::vector<EncodingInput> inputs;
        int index = 0; const wchar_t* name = nullptr; const char* table = nullptr;
        while (SG->EnumConversionTables(window, &index, &name, &table))
            if (name && table)
            {
                EncodingInput input; input.Name = name;
                memcpy(input.Table.data(), table, input.Table.size()); inputs.push_back(std::move(input));
            }
        const auto before = DialogEncodingCatalog().Read();
        const auto snapshot = DialogEncodingCatalog().Replace(inputs);
        if (!snapshot) return false;
        if (!actions) return true;
        if (before->Generation != snapshot->Generation) actions->Window.Invalidate();
        const auto connection = plugin_actions::GetConnection();
        if (!connection) return true;
        if (!actions->Window.Ready()) return false;
        const std::wstring context = actions->ContextValue();
        auto& publisher = context == L"advanced" ? AdvancedEncodingPublisher : DefaultEncodingPublisher;
        std::vector<std::wstring> ids;
        for (const auto& entry : snapshot->Actions) if (entry->Context == context) ids.push_back(entry->Id);
        return publisher.Synchronize(connection->Host, connection->Connection, actions->Window.Token(),
            snapshot->Generation, context.c_str(), ids, [&] {
                std::vector<std::wstring> labels(snapshot->Actions.size());
                std::vector<SallyActionTextV1> contexts(labels.size());
                std::vector<SallyActionMetadataV1> rows(labels.size());
                std::vector<const SallyActionMetadataV1*> pointers;
                for (std::size_t i = 0; i < rows.size(); ++i)
                {
                    const auto& entry = *snapshot->Actions[i];
                    labels[i] = LangStr(entry.File == 0 ? IDS_ACTION_ENCODING_FIRST : IDS_ACTION_ENCODING_SECOND) + L" / ASCII-8 / " + entry.Input.Name;
                    contexts[i] = EncodingText(entry.Context);
                    auto& row = rows[i]; row.Size = sizeof(row); row.Version = SALLY_ACTIONS_ABI_V1;
                    row.Id = EncodingText(entry.Id); row.Adapter = entry.Command; row.Label = EncodingText(labels[i]);
                    row.CategoryResource = IDS_PLUGINNAME; row.Contexts = &contexts[i]; row.ContextCount = 1;
                    pointers.push_back(&row);
                }
                return connection->Host.ReplaceDynamicActions(connection->Connection, pointers.data(), static_cast<std::uint32_t>(pointers.size()));
            }, true);
    }
    catch (...) { return false; }
}
}
