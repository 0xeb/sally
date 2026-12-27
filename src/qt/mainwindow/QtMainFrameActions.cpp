// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtMainFrame.h"
#include "QtMainClient.h"
#include "QtBottomToolBar.h"
#include "QtFolderTreePane.h"
#include "QtPanelTabStrip.h"
#include "QtMenuBar.h"
#include "app/QtMainMenuPopups.h"
#include "../dialogs/QtCommandPalette.h"
#include "../dialogs/QtKeyboardEditor.h"
#include "../dialogs/QtActionKeys.h"
#include "../dialogs/QtMessageBox.h"
#include "../controls/QtControlPainter.h"
#include "../platform/QtPluginHost.h"
#ifdef _WIN32
#include "../platform/plugins/QtPluginActions.h"
#endif
#include "../platform/QtPlatformServices.h"
#include "common/ui/CommandRecord.h"
#include "common/ui/CommandPaletteLayout.h"
#include "common/commands/ActionDispatcher.h"
#include "common/commands/CoreActionCatalog.h"
#include "common/commands/CoreFindCatalog.h"
#include "common/commands/CoreViewerCatalog.h"
#include "common/commands/CoreViewerEncodings.h"
#include "common/commands/FileChoiceActions.h"
#include "common/commands/UserMenuActions.h"
#include "common/commands/PluginMenuActions.h"
#include "common/commands/SavedFindActions.h"
#include "../viewer/QtViewerWindow.h"
#include "lang/lang.rh"
#include "common/commands/CoreMenuIdentity.h"
#include "common/commands/TextChordPolicy.h"
#include "common/PathModel.h"
#include "common/ui/MainMenuTemplate.h"
#include <QApplication>
#include <QPointer>
#include <QThread>
#include <QTimer>
#include <QInputMethodEvent>
#include <tuple>

namespace sally::qt
{
    namespace
    {
        using namespace commands;
        struct MenuLabel
        {
            unsigned label, category;
        };
        const std::map<unsigned, MenuLabel>& MainLabels()
        {
            static const auto labels = []
            {
                std::map<unsigned, MenuLabel> result;
                std::vector<unsigned> categories;
                for (const auto& row : MainMenuRows)
                {
                    if (row.type == MainMenuPopupBegin)
                        categories.push_back(static_cast<unsigned>(std::max(0, row.textResId)));
                    else if (row.type == MainMenuPopupEnd && !categories.empty())
                        categories.pop_back();
                    else if (row.type == MainMenuItem && row.textResId > 0 && StableMainMenuId(row.id))
                        result.emplace(row.id, MenuLabel{static_cast<unsigned>(row.textResId), categories.empty() ? 0u : categories.back()});
                }
                return result;
            }();
            return labels;
        }

        unsigned PanelMenuOf(unsigned command)
        {
            static const auto sides = []
            {
                std::map<unsigned, unsigned> result;
                int depth = 0;
                unsigned top = 0;
                for (const auto& row : MainMenuRows)
                {
                    if (row.type == MainMenuPopupBegin)
                    {
                        if (++depth == 2)
                            top = static_cast<unsigned>(std::max(0, row.textResId));
                    }
                    else if (row.type == MainMenuPopupEnd)
                        --depth;
                    else if (row.type == MainMenuItem && row.id != 0)
                    {
                        const auto [at, added] = result.emplace(row.id, top);
                        if (!added && at->second != top)
                            at->second = 0;
                    }
                }
                return result;
            }();
            const auto it = sides.find(command);
            return it != sides.end() && (it->second == IDS_MENU_LEFT || it->second == IDS_MENU_RIGHT) ? it->second : 0;
        }

        std::shared_ptr<CommandCatalog> MainCatalog(const viewer::CodeTableSet& tables, const std::wstring& none)
        {
            const auto base = MakeCoreCatalog();
            if (!base)
                return {};
            auto result = std::make_shared<CommandCatalog>(base->Graph());
            for (const auto& [id, source] : base->All())
            {
                auto action = source;
                AddExtendedKeyAliases(action);
                const auto meta = MainLabels().find(static_cast<unsigned>(action.Adapter));
                if (meta != MainLabels().end() && StableMainMenuId(meta->first) == id)
                {
                    action.LabelResource = meta->second.label;
                    action.CategoryResource = meta->second.category;
                    action.Contexts = {L"core.main"};
                }
                if (!result->Add(std::move(action)))
                    return {};
            }
            for (const auto& [command, label] : MainLabels())
            {
                const auto id = StableMainMenuId(command);
                if (result->Find(id))
                    continue;
                Action action;
                action.Id = id;
                action.Contexts = {L"core.main"};
                action.Adapter = command;
                action.LabelResource = label.label;
                action.CategoryResource = label.category;
                if (!result->Add(std::move(action)))
                    return {};
            }
            std::vector<ViewerEncodingInput> inputs = {{0, none, {}}};
            for (size_t i = 0; i < tables.rows.size() && i < CM_CODING_MAX - CM_CODING_MIN; ++i)
            {
                const auto& row = tables.rows[i];
                if (!row.separator)
                    inputs.push_back({static_cast<unsigned>(i + 1), row.name, row.table});
            }
            const auto snapshot = MakeViewerEncodingSnapshot(inputs);
            return snapshot ? AddViewerEncodingActions(*result, *snapshot, CM_CODING_MIN, IDS_VIEWERCODINGMENU) : nullptr;
        }

        uint32_t GuiOwner() { return QThread::currentThread() == qApp->thread() ? 1u : 0u; }
        struct ScopedEndpoint
        {
            ScopedEndpoint(std::shared_ptr<ActionDispatcher> actions, uint64_t token)
                : actions(std::move(actions)), token(token) {}
            ~ScopedEndpoint()
            {
                if (!actions->Quiesce(token, std::chrono::milliseconds(0)) || !actions->Retire(token))
                    qWarning("Cannot retire a dialog command endpoint");
            }
            std::shared_ptr<ActionDispatcher> actions;
            uint64_t token;
        };
        struct PluginTarget
        {
            std::shared_ptr<const int> instance, connection;
            size_t plugin, item;
            int command;

            bool Current(const QtPluginHost& host, const std::wstring& id, unsigned skill) const
            {
                if (plugin >= host.Plugins().size())
                    return false;
                const auto& owner = host.Plugins()[plugin];
                if (owner.instance != instance || owner.connection != connection || item >= owner.menu.size() ||
                    (owner.loaded && (!owner.hasMenuExt || !connection)))
                    return false;
                const auto& row = owner.menu[item];
                return row.type == plugins::PluginMenuItemType::ItemOrSeparator && !row.name.empty() &&
                       (row.skillLevel & skill) && row.id == command && PluginMenuActionId(owner.dll, command) == id;
            }
        };
        using PluginTargets = std::map<std::wstring, PluginTarget>;

        std::vector<LegacyPluginMenuEntry> PluginEntries(const QtPluginHost& host, PluginTargets& targets)
        {
            std::vector<LegacyPluginMenuEntry> entries;
            const auto& records = host.Plugins();
            std::map<std::wstring, size_t> counts;
            for (const auto& record : records)
                for (const auto& item : record.menu)
                    if (item.type == plugins::PluginMenuItemType::ItemOrSeparator && !item.name.empty())
                        ++counts[PluginMenuActionId(record.dll, item.id)];
            for (size_t p = 0; p < records.size(); ++p)
            {
                const auto& record = records[p];
                if (record.loaded && (!record.connection || !record.hasMenuExt))
                    continue;
                for (size_t i = 0; i < record.menu.size(); ++i)
                {
                    const auto& item = record.menu[i];
                    if (item.type == plugins::PluginMenuItemType::ItemOrSeparator && !item.name.empty())
                    {
                        const auto key = PluginMenuActionId(record.dll, item.id);
                        if (key.empty() || counts.at(key) != 1)
                            continue;
                        targets.emplace(key, PluginTarget{record.instance, record.connection, p, i, item.id});
                        entries.push_back({record.dll, item.id, item.name, record.name, item.declaredHotKey, item.hotKey, item.defaultsKnown});
                    }
                }
            }
            return entries;
        }
        bool IsChoice(const Action& action)
        {
            return (action.Adapter & (FileChoiceAdapter | UserMenuChoiceAdapter)) != 0;
        }

        bool EditableWindowAction(const Action& action)
        {
            if (action.Id.rfind(L"plugin.action.", 0) == 0)
                return true;
            const auto cmd = static_cast<unsigned>(action.Adapter);
            if (action.Contexts.size() != 1)
                return false;
            if (action.Contexts.front() == L"core.find.results" && IsChoice(action))
                return true;
            if (const auto* row = CoreFindDialogCommand(action.Contexts.front(), cmd))
                return row->Id == action.Id;
            if (const auto* row = CoreViewerDialogCommand(action.Contexts.front(), cmd))
                return row->Id == action.Id;
            if (action.Contexts.front() == L"core.viewer")
                return (cmd >= CM_CODING_MIN && cmd <= CM_CODING_MAX && action.Id.rfind(L"core.viewer.encoding.", 0) == 0) ||
                       CoreViewerActionId(cmd) != nullptr;
            if (action.Contexts.front() != L"core.find")
                return false;
            if (action.Adapter == SavedFindActionAdapter)
                return true;
            switch (cmd)
            {
            case CM_FIND_ADD_CURRENT:
            case CM_FIND_USERMENU:
            case CM_FIND_VIEW_WITH:
            case CM_FIND_EDIT_WITH:
            case CM_FIND_MANAGE:
            case CM_COMMAND_PALETTE:
            case CM_HELP_CONTENTS:
            case CM_HELP_INDEX:
            case CM_HELP_SEARCH:
            case CM_FIND_NOW:
            case CM_FIND_IGNORE:
            case CM_FIND_MESSAGES:
            case CM_FIND_DUPLICATES:
            case CM_FIND_INTERSECT:
            case CM_FIND_SUBTRACT:
            case CM_FIND_APPEND:
            case CM_FIND_SAVE_RESULTS:
            case CM_FIND_LOAD_RESULTS:
            case CM_FIND_NAME:
            case CM_FIND_SIZE:
            case CM_FIND_PATH:
            case CM_FIND_TIME:
            case CM_FIND_SELECTALL:
            case CM_FIND_INVERTSEL:
            case CM_FIND_HIDESEL:
            case CM_FIND_HIDE_DUP:
            case CM_FIND_FOCUS:
            case CM_FIND_VIEW:
            case CM_FIND_ALTVIEW:
            case CM_FIND_EDIT:
            case CM_FIND_OPEN:
            case CM_FIND_OPENSEL:
            case CM_FIND_DELETE:
            case CM_FIND_CLIPCUT:
            case CM_FIND_CLIPCOPY:
            case CM_FIND_CLIPCOPYFULLNAME:
            case CM_FIND_CLIPCOPYNAME:
            case CM_FIND_CLIPCOPYFULLPATH:
            case CM_FIND_CLIPCOPYUNCNAME:
            case CM_FIND_PROPERTIES:
            case CM_FIND_SHOWERRORS:
            case CM_FIND_FULLROWSEL:
            case IDC_FIND_ADVANCED:
            case IDC_FIND_LOOKIN_BROWSE:
            case IDC_FIND_REGEXP_BROWSE:
                return true;
            default:
                return false;
            }
        }
        bool EditableMainAction(const Action& action)
        {
            if (action.Id.rfind(L"plugin.menu.", 0) == 0)
                return true;
            if (IsChoice(action))
                return action.Id.rfind(L"core.main.", 0) == 0;
            const auto cmd = static_cast<unsigned>(action.Adapter);
            if (action.Id.rfind(L"core.", 0) != 0 || std::none_of(action.Contexts.begin(), action.Contexts.end(),
                                                                  [](const auto& context)
                                                                  { return context == L"core.main" || context.rfind(L"core.main.", 0) == 0; }))
                return false;
            return cmd != 0;
        }
        BindingMap MainPreset(const CommandCatalog& c, bool shiftHotPaths, const BindingSettings& store)
        {
            auto preset = CorePanelPreset(c, shiftHotPaths);
            const Chord key{'P', Control | Shift};
            const auto occupied = [&](const BindingList& aliases)
            {
                return std::any_of(aliases.begin(), aliases.end(), [&](const Binding& b)
                                   { return b.Key == key &&
                                            (!c.Graph().Contains(b.Context) || c.Graph().Overlaps(b.Context, L"core.main")); });
            };
            for (const auto& [id, aliases] : ResolveLayers(c, preset, store))
                if (id != L"core.command-palette" && occupied(aliases))
                    return preset;
            for (const auto& [id, aliases] : store.Overrides)
                if (!c.Find(id) && occupied(aliases))
                    return preset;
            for (const auto& [id, raw] : store.LegacyPluginBindings)
                if (!store.Overrides.count(id) && DecodeLegacyPluginHotKey(static_cast<uint16_t>(raw)) == key)
                    return preset;
            preset[L"core.command-palette"] = {{L"core.main", key}};
            return preset;
        }
    }

    struct QtMainFrame::PluginCatalog
    {
        std::uint64_t choiceRevision = 0;
        std::uint64_t pluginActions = 0;
        std::map<std::wstring, ConfiguredChoice> choices;
        std::vector<commands::UserMenuChoice> menu;
        std::vector<commands::FileChoice> files;
        std::vector<std::pair<std::shared_ptr<const int>, std::shared_ptr<const int>>> owners;
        std::vector<commands::LegacyPluginMenuEntry> entries;
        PluginTargets targets;
        commands::PluginMenuBindingMigration bindings;

        bool Current(const QtPluginHost* host) const
        {
            if (!host)
                return owners.empty();
            const auto& records = host->Plugins();
            if (records.size() != owners.size())
                return false;
            for (size_t i = 0; i < records.size(); ++i)
                if (records[i].instance != owners[i].first || records[i].connection != owners[i].second)
                    return false;
            return true;
        }

        commands::PluginMenuBindingMigration Prepare(const commands::CommandCatalog& catalog,
                                                     const commands::BindingMap& preset, const commands::BindingSettings& store) const
        {
            return commands::PreparePluginMenuBindings(catalog, preset, store, entries, [&](commands::Chord key)
                                                       { return QtActionReserved(catalog, preset, {L"core.main.panel", key}); });
        }
    };

    const commands::BindingSettings& QtMainFrame::AppliedBindings() const
    {
        static const commands::BindingSettings empty;
        return bindingSettings_ ? *bindingSettings_ : empty;
    }

    void QtMainFrame::SetBindingProfile(const commands::BindingSettings& settings, bool readable,
                                        std::function<bool(const commands::BindingSettings&)> writer)
    {
        bindingSettings_ = std::make_shared<commands::BindingSettings>(settings);
        bindingWriter_ = std::move(writer);
        bindingsReadable_ = readable;
        actions_.reset();
        qApp->installEventFilter(this);
        if (readable && !settings.Overrides.empty() && !EnsureActions())
            bindingsReadable_ = false;
        if (!bindingsReadable_ && spec_.client.catalog)
        {
            const auto* message = spec_.client.catalog->FindStringPointer(IDS_ACTION_LOAD_ERROR);
            if (message)
                qWarning("%s", qPrintable(QString::fromStdWString(*message)));
        }
    }

    bool QtMainFrame::EnsureActions()
    {
        const auto& find = mainClient_ ? mainClient_->FindSettings() : spec_.client.memory.find;
        const auto* providers = mainClient_ ? mainClient_->PluginHost() : nullptr;
#ifdef _WIN32
        const std::uint64_t pluginActions = QtPluginActionRevision();
#else
        constexpr std::uint64_t pluginActions = 0;
#endif
        if (actions_ && presetRevision_ == find.revision && pluginCatalog_->choiceRevision == choiceRevision_ &&
            pluginCatalog_->pluginActions == pluginActions && pluginCatalog_->Current(providers))
            return true;
        if (!bindingsReadable_)
            return false;
        const auto* none = spec_.client.catalog ? spec_.client.catalog->FindStringPointer(IDS_VIEWERNONECODING) : nullptr;
        if (!none)
            return false;
        auto catalog = MainCatalog(QtCodeTables(*spec_.client.catalog), *none);
        if (catalog && !find.presets.empty())
        {
            std::vector<commands::SavedFindAction> rows;
            for (const auto& item : find.presets)
                rows.push_back({commands::SavedFindActionId(item.ActionDefinition()), item.ItemName, item.AutoLoad != 0});
            catalog = commands::AddSavedFindActions(*catalog, rows, IDS_FFMENU_FIND_NOW);
        }
        auto plugins = std::make_shared<PluginCatalog>();
        plugins->choiceRevision = choiceRevision_;
        plugins->pluginActions = pluginActions;
        if (catalog && mainClient_)
        {
            using namespace commands;
            plugins->files = mainClient_->FileChoices();
            for (const auto& file : plugins->files)
            {
                const bool edit = file.Kind == FileChoiceKind::Edit;
                const unsigned findCommand = edit ? CM_FIND_EDIT_WITH : CM_FIND_VIEW_WITH;
                const unsigned mainCommand = edit ? CM_EDIT_WITH : CM_VIEW_WITH;
                plugins->choices.emplace(file.Id, ConfiguredChoice{findCommand, static_cast<int>(file.Handler)});
                plugins->choices.emplace(FileChoiceActionId(file.Id, FileChoiceScope::MainPanel),
                                         ConfiguredChoice{mainCommand, static_cast<int>(file.Handler)});
            }
            for (size_t i = 0; i < UserMenuItems().size() && i < CM_USERMENU_MAX - CM_USERMENU_MIN; ++i)
            {
                const auto& item = UserMenuItems()[i];
                auto& choice = plugins->menu.emplace_back();
                if (item.type != UserMenuItemType::Item || item.command.empty())
                    continue;
                choice.Label = item.name;
                choice.Command = item.command;
                choice.Arguments = item.arguments;
                choice.Directory = item.initDir;
                choice.ThroughShell = item.throughShell;
                choice.CloseShell = item.closeShell;
                choice.UseWindow = item.useWindow;
                choice.Id = UserMenuChoiceId(choice);
                plugins->choices.emplace(choice.Id, ConfiguredChoice{CM_FIND_USERMENU, static_cast<int>(i)});
                plugins->choices.emplace(UserMenuChoiceId(choice, UserMenuScope::MainPanel), ConfiguredChoice{CM_USERMENU, static_cast<int>(i)});
            }
            if (!plugins->files.empty())
            {
                catalog = AddFileChoiceActions(*catalog, plugins->files, CM_FIND_VIEW_WITH, CM_FIND_EDIT_WITH, IDS_FFMENU_FILES_VIEWWITH, IDS_FFMENU_FILES_EDITWITH);
                if (catalog)
                    catalog = AddFileChoiceActions(*catalog, plugins->files, CM_VIEW_WITH, CM_EDIT_WITH, IDS_FFMENU_FILES_VIEWWITH, IDS_FFMENU_FILES_EDITWITH, FileChoiceScope::MainPanel);
            }
            if (catalog && !plugins->menu.empty())
            {
                catalog = AddUserMenuActions(*catalog, plugins->menu, CM_FIND_USERMENU, IDS_FFMENU_FILES_USERMENU);
                if (catalog)
                    catalog = AddUserMenuActions(*catalog, plugins->menu, CM_USERMENU, IDS_TBTT_USERMENU, UserMenuScope::MainPanel);
            }
        }
        if (providers)
        {
            for (const auto& record : providers->Plugins())
                plugins->owners.emplace_back(record.instance, record.connection);
            plugins->entries = PluginEntries(*providers, plugins->targets);
            if (catalog && !plugins->entries.empty())
                catalog = commands::AddPluginMenuActions(*catalog, plugins->entries);
#ifdef _WIN32
            std::vector<QtPluginActionOwner> owners;
            for (const auto& record : providers->Plugins())
                owners.push_back({record.dll, providers->FullPath(record.dll), record.name});
            auto sources = QtPluginActionSources(owners);
            for (auto& source : sources)
                source.Metadata.Actions.erase(
                    std::remove_if(source.Metadata.Actions.begin(), source.Metadata.Actions.end(), [&](const commands::PluginResourceAction& row) {
                        return row.MenuCommand && !plugins->targets.count(commands::PluginMenuActionId(source.OwnerKey, *row.MenuCommand));
                    }),
                    source.Metadata.Actions.end());
            if (catalog && !sources.empty())
                if (auto with = commands::AddPluginResourceActions(*catalog, sources))
                    catalog = std::move(with);
#endif
        }
        if (!catalog)
            return false;
#ifdef _WIN32
        auto host = QtActionDispatcher(catalog);
#else
        auto host = std::make_shared<commands::ActionDispatcher>(catalog);
#endif
        auto preset = MainPreset(*catalog, spec_.client.panels.shiftForHotPaths, AppliedBindings());
        plugins->bindings = plugins->Prepare(*catalog, preset, AppliedBindings());
        if (!(plugins->bindings.Store == AppliedBindings()))
        {
            preset = MainPreset(*catalog, spec_.client.panels.shiftForHotPaths, plugins->bindings.Store);
            plugins->bindings = plugins->Prepare(*catalog, preset, plugins->bindings.Store);
        }
        if (!host->Publish(catalog, preset, plugins->bindings.Runtime, commands::LegacyPluginRetiredBindings(*catalog, plugins->bindings.Store)))
            return false;
        bindingSettings_ = std::make_shared<commands::BindingSettings>(plugins->bindings.Store);
        pluginCatalog_ = std::move(plugins);
        actions_ = std::move(host);
        hintGeneration_ = 0;
        presetRevision_ = find.revision;
#ifdef _WIN32
        QtPluginBindingsChanged();
#endif
        return true;
    }

    bool QtMainFrame::HasPluginMenuAction(const std::wstring& id) const { return pluginCatalog_ && pluginCatalog_->targets.count(id) != 0; }

    std::wstring QtMainFrame::ActionContext() const
    {
        if (mainClient_->EditMode())
            return L"core.main.command-line";
        const auto* panel = mainClient_->LeftPanelActive() ? mainClient_->LeftPanel() : mainClient_->RightPanel();
        if (panel->TreePane() && panel->TabStrip()->tabs.ActiveTab().Role == tabs::TabRole::Tree)
            return panel->TreePane()->IsSearching() ? L"core.main.panel.tree.typing" : L"core.main.panel.tree.browse";
        return panel->ItemsBox()->QuickSearching() ? L"core.main.panel.typing" : L"core.main.panel.browse";
    }

    std::wstring QtMainFrame::ShortcutText(const std::wstring& id, const std::wstring& context) const
    {
        return actions_->Read()->ShortcutText(id, context, QtActionChordText);
    }

    void QtMainFrame::ApplyMenuShortcuts(std::vector<QtMenuPopupRow>& rows) const
    {
        if (mainClient_ && spec_.client.catalog)
            for (auto& row : rows)
                if (row.id == CM_TAB_TREE && !row.submenu)
                {
                    const int panel = mainClient_->ActivePanel();
                    const auto& tabs = (panel ? mainClient_->RightPanel() : mainClient_->LeftPanel())->TabStrip()->tabs;
                    if (const std::wstring* text = spec_.client.catalog->FindStringPointer(mainClient_->TreeToggleLabel(panel, tabs.Active())))
                        row.text = text->substr(0, text->find(L'\t')) + (row.text.find(L'\t') != std::wstring::npos ? row.text.substr(row.text.find(L'\t')) : L"");
                }
        if (!actions_ || !mainClient_)
            return;
        for (auto& row : rows)
        {
            if (row.submenu)
            {
                ApplyMenuShortcuts(row.children);
                continue;
            }
            const auto* stable = commands::StableMainMenuId(row.id);
            std::wstring id = stable ? stable : L"";
            if (row.id >= CM_USERMENU_MIN && row.id - CM_USERMENU_MIN < pluginCatalog_->menu.size())
                id = commands::UserMenuChoiceId(pluginCatalog_->menu[row.id - CM_USERMENU_MIN], commands::UserMenuScope::MainPanel);
            if (id.empty())
                continue;
            row.text.resize(std::min(row.text.size(), row.text.find(L'\t')));
            auto hint = ShortcutText(id, ActionContext());
            if (!hint.empty())
                row.text += L"\t" + hint;
        }
    }

    std::optional<std::wstring> QtMainFrame::ChangedShortcut(unsigned command)
    {
        if (!actions_ || AppliedBindings().Overrides.empty() || !mainClient_)
            return {};
        const auto catalog = actions_->Read()->Catalogue;
        const auto context = ActionContext();
        for (const auto& [id, overrides] : AppliedBindings().Overrides)
            if (auto action = catalog->Find(id); action && action->Adapter == command && catalog->Supports(*action, context))
                return ShortcutText(id, context);
        return {};
    }

    void QtMainFrame::RefreshBindingHints()
    {
        if (!actions_ || !mainClient_)
            return;
        auto* bar = mainClient_->BottomToolBar();
        if (!bar || (!hintBar_ && AppliedBindings().Overrides.empty()))
            return;
        const auto g = actions_->Read();
        const auto context = ActionContext();
        if (hintBar_ == bar && hintGeneration_ == g->Bindings->Generation && hintContext_ == context)
            return;
        hintBar_ = bar;
        hintGeneration_ = g->Bindings->Generation;
        hintContext_ = context;
        QtBottomToolBar::BindingHints hints;
        const uint16_t mods[] = {0, commands::Alt, commands::Control, commands::Shift, commands::Control | commands::Shift, commands::Alt | commands::Shift};
        for (int row = 0; row < static_cast<int>(BottomBarState::Menu); ++row)
            for (int i = 0; i < 12; ++i)
            {
                const auto key = commands::Chord{static_cast<uint16_t>(0x70 + i), mods[row]};
                const auto resolution = g->Bindings->Resolve(g->Catalogue->Graph(), context, key);
                if (resolution.Kind == commands::ResolutionKind::Unhandled)
                    continue;
                if (resolution.Kind == commands::ResolutionKind::Suppressed)
                {
                    hints[{row, i}] = {};
                    continue;
                }
                if (!AppliedBindings().Overrides.count(resolution.ActionId))
                    continue;
                const auto* a = g->Catalogue->Find(resolution.ActionId);
                if (!a)
                    continue;
                auto& hint = hints[{row, i}];
                hint.command = static_cast<unsigned>(a->Adapter);
                if (pluginCatalog_->targets.count(a->Id) || IsChoice(*a))
                    hint.namedAction = a->Id;
                const auto* text = a->Label.empty() ? spec_.client.catalog->FindStringPointer(a->LabelResource) : nullptr;
                hint.description = commands::DisplayActionText(text ? *text : a->Label);
                hint.shortcut = ShortcutText(a->Id, context);
                if (!hint.namedAction.empty())
                {
                    hint.label = hint.description;
                    continue;
                }
                const auto& labels = spec_.client.bottomBar.rows;
                for (size_t r = 0; r < labels.size() && r < static_cast<size_t>(BottomBarState::Menu) && hint.label.empty(); ++r)
                    for (int k = 0; k < 12 && k < static_cast<int>(labels[r].size()); ++k)
                        if (BottomBarKeyRecord(static_cast<BottomBarState>(r), k).id == hint.command && !labels[r][k].empty())
                        {
                            hint.label = labels[r][k];
                            break;
                        }
                if (hint.label.empty())
                    hint.label = hint.description;
            }
        bar->SetBindingHints(std::move(hints), [this](const QtBottomToolBar::BindingHint& hint)
                             {
            if (hint.namedAction.empty())
                return hint.command && mainClient_->MenuCommandEnabled(hint.command, true);
            if (pluginCatalog_->choices.count(hint.namedAction))
                return ChoiceEnabled(hint.command);
            const auto it = pluginCatalog_->targets.find(hint.namedAction);
            auto* host = mainClient_->PluginHost();
            if (!host || it == pluginCatalog_->targets.end() || !mainClient_->TreeAllowsCommand(CM_LAST_PLUGIN_CMD) ||
                !it->second.Current(*host, hint.namedAction, MainMenuSkillFromConfig(spec_.skillLevel)))
                return false;
            const auto& target = it->second;
            const auto& item = host->Plugins()[target.plugin].menu[target.item];
            return item.callGetState || plugins::PluginMenuItemEnabledByMasks(PluginMaskFor(target.plugin, PluginEventMask()),
                                                                              item.stateOr, item.stateAnd); }, [this](const QtBottomToolBar::BindingHint& hint)
                             {
            if (!hint.namedAction.empty())
                DispatchMainAction(hint.namedAction);
            else
                dispatchMenu_(hint.command); });
    }

    bool QtMainFrame::eventFilter(QObject* watched, QEvent* event)
    {
#if defined(Q_OS_MACOS)
        if (event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyPress)
        {
            const auto* key = static_cast<QKeyEvent*>(event);
            if ((key->key() == Qt::Key_Tab || key->key() == Qt::Key_Backtab) && (key->modifiers() & Qt::ControlModifier) &&
                event->spontaneous())
            {
                auto* widget = qobject_cast<QWidget*>(watched);
                QWidget* focus = QApplication::focusWidget();
                if (event->type() == QEvent::KeyPress)
                {
                    if (key->timestamp() == macTabPress_)
                        return true;
                }
                else if (key->timestamp() != macTabPress_ && widget != nullptr && widget->window() == this &&
                         widget == (focus != nullptr ? focus : this))
                {
                    macTabPress_ = key->timestamp();
                    auto* press = new QKeyEvent(QEvent::KeyPress, key->key(), key->modifiers(), key->nativeScanCode(),
                                                key->nativeVirtualKey(), key->nativeModifiers(), key->text(), key->isAutoRepeat(),
                                                key->count(), key->device());
                    press->setTimestamp(key->timestamp());
                    QCoreApplication::postEvent(widget, press);
                }
            }
        }
#endif
        if (event->type() == QEvent::InputMethod)
        {
            auto* widget = qobject_cast<QWidget*>(watched);
            if (widget && widget->window() == this)
                composingWidget_ = static_cast<QInputMethodEvent*>(event)->preeditString().isEmpty() ? nullptr : widget;
            return false;
        }
        if (event->type() == QEvent::FocusOut && watched == composingWidget_)
            composingWidget_.clear();
        if ((event->type() != QEvent::ShortcutOverride && event->type() != QEvent::KeyPress) || !mainClient_ ||
            QApplication::activeModalWidget() || QApplication::activePopupWidget())
            return false;
        auto* widget = qobject_cast<QWidget*>(watched);
        if (!widget || widget->window() != this || !menuBar_ || menuBar_->InMenuLoop() || menuBar_->OpenedPopup() ||
            composingWidget_ || helpMode_ || QWidget::mouseGrabber() || mainClient_->SwitchingTabs() ||
            (mainClient_->LeftPanelActive() ? mainClient_->LeftPanel() : mainClient_->RightPanel())->ItemsBox()->QuickRenaming() ||
            replayingKey_ || !EnsureActions())
            return false;
        auto& key = *static_cast<QKeyEvent*>(event);
        const auto chord = QtActionChord(key);
        if (!chord.Valid())
            return false;
        const auto context = ActionContext();
        const auto generation = actions_->Read();
        const auto& catalog = *generation->Catalogue;
        const bool tree = context.rfind(L"core.main.panel.tree.", 0) == 0;
        if (tree && context == L"core.main.panel.tree.typing" && !(chord.Modifiers & (commands::Control | commands::Alt)) &&
            commands::TextOwnsChord(chord) &&
            ((chord.Key >= L'0' && chord.Key <= L'Z') || chord.Key == VK_SPACE || (chord.Key >= VK_NUMPAD0 && chord.Key <= VK_DIVIDE) ||
             (chord.Key >= VK_OEM_1 && chord.Key <= VK_OEM_102)))
            return false;
        const auto resolution = generation->Bindings->Resolve(catalog.Graph(), context, chord);
        if (resolution.Kind == commands::ResolutionKind::Unhandled)
        {
            const bool retired = tree && std::any_of(catalog.All().begin(), catalog.All().end(), [&](const auto& entry) {
                return std::any_of(entry.second.Defaults.begin(), entry.second.Defaults.end(), [&](const commands::Binding& binding) {
                    return binding.Key == chord && catalog.Graph().IsWithin(context, binding.Context);
                });
            });
            if (!retired)
                return false;
            event->accept();
            return true;
        }
        if (resolution.Kind == commands::ResolutionKind::Resolved && !tree && !AppliedBindings().Overrides.count(resolution.ActionId) &&
            !pluginCatalog_->targets.count(resolution.ActionId))
            return false;
        if (tree && resolution.Kind == commands::ResolutionKind::Resolved && NativePathFlavor() != PathFlavor::Windows)
            if (const auto* bound = catalog.Find(resolution.ActionId);
                bound && bound->Adapter >= CM_PANEL_DRIVE_FIRST && bound->Adapter <= CM_PANEL_DRIVE_LAST)
                return false;
        if (resolution.Kind == commands::ResolutionKind::Resolved)
        {
            const auto* action = catalog.Find(resolution.ActionId);
            if (!action || !EditableMainAction(*action))
                return false;
        }
        if (context == L"core.main.command-line" && commands::TextOwnsChord(chord, true))
            return false;
        if (event->type() == QEvent::ShortcutOverride)
        {
            event->accept();
            return true;
        }

        event->accept();
        if (resolution.Kind == commands::ResolutionKind::Suppressed)
            return true;
        const auto* action = catalog.Find(resolution.ActionId);
        if (!action)
            return true;
        const unsigned command = static_cast<unsigned>(action->Adapter);
        if (pluginCatalog_->targets.count(action->Id) || IsChoice(*action))
            DispatchMainAction(action->Id);
        else if (command == CM_COMMAND_PALETTE)
            OpenCommandPalette();
        else if (command == CM_UNDO)
        {
            if (!key.isAutoRepeat())
                mainClient_->ExecuteUndo(mainClient_->CurrentUndoTarget());
        }
        else
        {
            bool known = false;
            const bool enabled = UnlistedCommandEnabled(command, known);
            if (known ? enabled : mainClient_->MenuCommandEnabled(command, true))
                dispatchMenu_(command);
        }
        return true;
    }

    bool QtMainFrame::PanelKeyCommand(unsigned id)
    {
        if (id == CM_PANEL_TREE_SCROLL_UP || id == CM_PANEL_TREE_SCROLL_DOWN)
        {
            bool known = false;
            if (UnlistedCommandEnabled(id, known))
            {
                auto* panel = mainClient_->LeftPanelActive() ? mainClient_->LeftPanel() : mainClient_->RightPanel();
                if (auto* tree = panel->TreePane())
                    tree->ScrollVertical(id == CM_PANEL_TREE_SCROLL_UP ? PaneScroll::LineUp : PaneScroll::LineDown);
            }
            return true;
        }
        const std::pair<unsigned, Qt::Key> keys[] = {
            {CM_PANEL_SEARCH_FINISH, Qt::Key_Escape}, {CM_PANEL_SEARCH_PREVIOUS, Qt::Key_Up}, {CM_PANEL_SEARCH_NEXT, Qt::Key_Down},
            {CM_PANEL_SEARCH_FIRST, Qt::Key_Home}, {CM_PANEL_SEARCH_LAST, Qt::Key_End}, {CM_PANEL_SEARCH_PAGEUP, Qt::Key_PageUp},
            {CM_PANEL_SEARCH_PAGEDOWN, Qt::Key_PageDown}, {CM_PANEL_SEARCH_ERASE, Qt::Key_Backspace}, {CM_PANEL_SEARCH_LEFT, Qt::Key_Left},
            {CM_PANEL_SEARCH_COMPLETE, Qt::Key_Right}, {CM_PANEL_TREE_EXPAND, Qt::Key_Right}, {CM_PANEL_TREE_COLLAPSE, Qt::Key_Left}};
        for (const auto& [command, key] : keys)
        {
            if (command != id)
                continue;
            bool known = false;
            QWidget* target = QApplication::focusWidget();
            if (target != nullptr && target->window() == this && UnlistedCommandEnabled(id, known))
            {
                const QPointer<QtMainFrame> self(this);
                QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier);
                replayingKey_ = true;
                QApplication::sendEvent(target, &event);
                if (self)
                    replayingKey_ = false;
            }
            return true;
        }
        return false;
    }

    bool QtMainFrame::UnlistedCommandEnabled(unsigned id, bool& known) const
    {
        known = true;
        const std::wstring context = ActionContext();
        const bool typing = context.size() > 7 && context.compare(context.size() - 7, 7, L".typing") == 0;
        if (id >= CM_PANEL_SEARCH_FINISH && id <= CM_PANEL_SEARCH_COMPLETE)
            return typing;
        if (id == CM_PANEL_TREE_EXPAND || id == CM_PANEL_TREE_COLLAPSE)
            return context == L"core.main.panel.tree.browse";
        if (id == CM_PANEL_TREE_SCROLL_UP || id == CM_PANEL_TREE_SCROLL_DOWN)
            return (context == L"core.main.panel.tree.browse" || context == L"core.main.panel.tree.typing") &&
                mainClient_->MenuCommandEnabled(id, true);
        if (id >= CM_HOTPATH_GO_FIRST && id <= CM_HOTPATH_SET_FREE)
            return spec_.client.liveListing && mainClient_->MenuCommandEnabled(id, true);
        if (id >= CM_PANEL_DRIVE_FIRST && id <= CM_PANEL_DRIVE_LAST)
            return NativePathFlavor() == PathFlavor::Windows && mainClient_->MenuCommandEnabled(id, true);
        if ((id >= CM_COMMAND_INSERT_NAME && id <= CM_COMMAND_INSERT_ACTIVE_SHORT_PATH) ||
            (id >= CM_TAB_PARTNER && id <= CM_TAB_SYNC_RETURN))
            return mainClient_->MenuCommandEnabled(id, true);
        switch (id)
        {
        case CM_OPEN:
        case CM_ACTIVEROOTDIR:
        case CM_ACTIVEPARENTDIR:
        case CM_PANEL_ENTER:
        case CM_CONTEXTMENU:
        case CM_ACTIVE_AS_OTHER:
        case CM_PANEL_DOCUMENTS:
        case CM_PANEL_NETWORK:
        case CM_HELP_CONTEXT:
        case CM_OPENHOTPATHS:
        case CM_ACTIVEREFRESH:
        case CM_DIRMENU:
        case CM_ACTIVEZOOMPANEL:
        case CM_FULLSCREEN:
        case CM_CHANGEFILTER:
        case CM_MINIMIZE:
        case CM_ACTIVEBACK:
        case CM_ACTIVEFORWARD:
        case CM_ACTIVEINVERTSELALL:
        case CM_EDITLINE:
        case CM_TOGGLEHIDDENFILES:
        case CM_TOGGLEELASTICSMART:
            return mainClient_->MenuCommandEnabled(id, true);
        default:
            known = false;
            return false;
        }
    }

    std::wstring QtMainFrame::MainActionLabel(const commands::Action& action, std::wstring label) const
    {
        const unsigned id = static_cast<unsigned>(action.Adapter);
        if (id >= CM_HOTPATH_GO_FIRST && id <= CM_HOTPATH_SET_LAST)
            return label + L" " + std::to_wstring((id - CM_HOTPATH_GO_FIRST) % (CM_HOTPATH_GO_LAST - CM_HOTPATH_GO_FIRST + 1) + 1);
        if (id >= CM_PANEL_DRIVE_FIRST && id <= CM_PANEL_DRIVE_LAST)
            return label + L" " + static_cast<wchar_t>(L'A' + id - CM_PANEL_DRIVE_FIRST) + L":";
        if (action.Id.rfind(L"core.main.", 0) == 0 || action.Id.rfind(L"core.", 0) == 0)
            if (const unsigned side = PanelMenuOf(id))
                if (const std::wstring* name = spec_.client.catalog->FindStringPointer(side))
                    return commands::DisplayActionText(*name) + L" \u2014 " + label;
        return label;
    }

    bool QtMainFrame::NamedActionOwnsKey(uint16_t key) const
    {
        if (!actions_)
            return false;
        const auto catalog = actions_->Read()->Catalogue;
        for (const auto& [id, bindings] : AppliedBindings().Overrides)
        {
            if (pluginCatalog_->targets.count(id))
                continue;
            for (const auto& b : bindings)
                if (QtLegacyHotKey(b.Key) == key && catalog->Graph().Overlaps(b.Context, L"core.main"))
                    return true;
        }
        return false;
    }

    bool QtMainFrame::CommitBindings(const commands::BindingSettings& changes, bool save)
    {
        const auto catalog = actions_->Read()->Catalogue;
        const auto preset = MainPreset(*catalog, spec_.client.panels.shiftForHotPaths, changes);
        auto prepared = pluginCatalog_->Prepare(*catalog, preset, changes);
        if (!commands::IsPluginBindingRepair(pluginCatalog_->bindings, prepared))
            return false;
        const auto retired = commands::LegacyPluginRetiredBindings(*catalog, prepared.Store);
        const auto next = std::make_shared<commands::BindingSettings>(prepared.Store);
        const bool ok = save ? bindingWriter_ && actions_->PublishWithWriter(catalog, preset, prepared.Runtime, retired,
                                                                             [&]
                                                                             { return bindingWriter_(*next); })
                             : actions_->Publish(catalog, preset, prepared.Runtime, retired);
        if (ok)
        {
            bindingSettings_ = next;
            pluginCatalog_->bindings = std::move(prepared);
            RefreshBindingHints();
#ifdef _WIN32
            QtPluginBindingsChanged();
#endif
        }
        return ok;
    }

    uint16_t QtMainFrame::PluginKey(const std::wstring& owner, int command)
    {
        if (!EnsureActions())
            return 0;
        const auto generation = actions_->Read();
        return commands::EffectivePluginHotKey(*generation->Catalogue, *generation->Bindings, owner, command);
    }

    bool QtMainFrame::EditPluginKeys(const std::wstring& owner, const std::vector<std::pair<int, uint16_t>>& changes, bool reset)
    {
        if (!EnsureActions())
            return false;
        const auto generation = actions_->Read();
        const auto& catalog = *generation->Catalogue;
        auto next = AppliedBindings();
        if (reset)
            for (const auto& entry : pluginCatalog_->entries)
                if (entry.OwnerKey == owner)
                {
                    if (!entry.DefaultsKnown)
                        return false;
                    next.Overrides.erase(commands::PluginMenuActionId(owner, entry.Command));
                }
        const auto preset = MainPreset(catalog, spec_.client.panels.shiftForHotPaths, next);
        auto effective = generation->Bindings;
        if (reset && !changes.empty())
        {
            const auto defaults = pluginCatalog_->Prepare(catalog, preset, next);
            commands::BindingService service;
            if (!service.Publish(catalog, preset, defaults.Runtime))
                return false;
            effective = service.Read();
        }
        if (!commands::EditPluginPanelAliases(catalog, *effective, preset, owner, changes, next))
            return false;
        return CommitBindings(next, false);
    }

    bool QtMainFrame::PluginHotKey(std::uint32_t hotKey)
    {
        if (!mainClient_ || !mainClient_->PluginHost() || !EnsureActions() || composingWidget_ || mainClient_->EditMode())
            return false;
        const auto g = actions_->Read();
        const auto key = commands::DecodeLegacyPluginHotKey(static_cast<uint16_t>(hotKey));
        const auto resolved = g->Bindings->Resolve(g->Catalogue->Graph(), ActionContext(), key);
        if (resolved.Kind == commands::ResolutionKind::Suppressed)
            return true;
        if (resolved.Kind != commands::ResolutionKind::Resolved || !pluginCatalog_->targets.count(resolved.ActionId))
            return false;
        DispatchMainAction(resolved.ActionId);
        return true;
    }

    bool QtMainFrame::ShellShortcutConflicts(size_t slot)
    {
        if (!mainClient_ || !mainClient_->PluginHost() || !EnsureActions())
            return false;
        const auto g = actions_->Read();
        const auto& graph = g->Catalogue->Graph();
        for (const bool extended : {false, true})
        {
            const auto key = commands::DecodeLegacyPluginHotKey(Sally::ShellProfiles::ShortcutHotKey(slot, extended));
            if (!key.Valid())
                continue;
            const auto resolved = g->Bindings->Resolve(graph, L"core.main.panel", key);
            if (resolved.Kind == commands::ResolutionKind::Resolved && pluginCatalog_->targets.count(resolved.ActionId))
                return true;
            for (const auto& [id, aliases] : g->Bindings->Effective)
                if (id.compare(0, 12, L"plugin.menu.") == 0)
                    for (const auto& binding : aliases)
                        if (binding.Key == key && graph.Overlaps(binding.Context, L"core.main.panel"))
                            return true;
        }
        return false;
    }

    void QtMainFrame::OpenKeyboardEditor(QWidget* owner, const std::wstring& action, std::vector<commands::Chord> reserved,
                                         std::function<void()> closed)
    {
        if (!spec_.client.catalog)
        {
            if (closed)
                closed();
            return;
        }
        if (!EnsureActions())
        {
            const auto* error = spec_.client.catalog->FindStringPointer(IDS_ACTION_LOAD_ERROR);
            if (error)
                QtMessageBox::Start({}, *error, QtSystemIcon::Exclamation, QtControls(), owner);
            if (closed)
                closed();
            return;
        }
        const auto catalog = actions_->Read()->Catalogue;
        auto preset = MainPreset(*catalog, spec_.client.panels.shiftForHotPaths, AppliedBindings());
        auto commit = [this, catalog](const commands::BindingSettings& changes, bool save)
        {
            if (!EnsureActions() || actions_->Read()->Catalogue != catalog)
                return false;
            return CommitBindings(changes, save);
        };
        const auto supported = [](const commands::Action& a)
        { return EditableMainAction(a) || EditableWindowAction(a); };
        auto* dialog = new QtKeyboardEditor(*spec_.client.catalog, catalog, std::move(preset), AppliedBindings(), action, std::move(commit), supported, spec_.dialogFont, owner);
        for (size_t slot = 0; mainClient_ && slot < Sally::ShellProfiles::Shortcuts().size(); ++slot)
            if (mainClient_->ShellShortcutAssigned(slot))
                for (const bool extended : {false, true})
                    reserved.push_back(commands::DecodeLegacyPluginHotKey(Sally::ShellProfiles::ShortcutHotKey(slot, extended)));
        dialog->SetReservedChords(std::move(reserved));
        dialog->SetLabels([this](const commands::Action& a, std::wstring label) { return MainActionLabel(a, std::move(label)); });
        qApp->installEventFilter(this);
        dialog->Open([dialog, closed](int)
                     {
                         dialog->deleteLater();
                         if (closed)
                             closed();
                     });
    }

    std::wstring QtMainFrame::SavedFindHint(const std::wstring& id, const std::wstring& context)
    {
        return !AppliedBindings().Overrides.empty() && EnsureActions() ? ShortcutText(id, context) : std::wstring();
    }

    std::optional<QtMainFrame::ConfiguredChoice> QtMainFrame::FindChoice(const std::wstring& id)
    {
        if (!EnsureActions() || id.rfind(L"core.find.", 0) != 0)
            return {};
        const auto it = pluginCatalog_->choices.find(id);
        if (it == pluginCatalog_->choices.end())
            return {};
        return it->second;
    }

    std::vector<QtMenuPopupRow> QtMainFrame::FindChoiceRows(unsigned command, std::vector<std::wstring>& ids)
    {
        std::vector<QtMenuPopupRow> rows;
        if (!EnsureActions())
            return rows;
        const auto bind = [&](QtMenuPopupRow& row, const std::wstring& id)
        {
            ids.push_back(id);
            row.id = static_cast<unsigned>(ids.size());
            row.unavailable = id.empty();
            const auto hint = ShortcutText(id, L"core.find.results");
            if (!hint.empty())
                row.text += L"\t" + hint;
        };
        if (command == CM_FIND_USERMENU)
        {
            rows = UserMenuPopupRows(false);
            const auto assign = [&](auto&& visit, auto& items) -> void
            {
                for (auto& row : items)
                    if (row.submenu)
                        visit(visit, row.children);
                    else if (row.id >= CM_USERMENU_MIN && row.id - CM_USERMENU_MIN < pluginCatalog_->menu.size())
                    {
                        row.text.resize(std::min(row.text.size(), row.text.find(L'\t')));
                        bind(row, pluginCatalog_->menu[row.id - CM_USERMENU_MIN].Id);
                    }
            };
            assign(assign, rows);
            return rows;
        }
        for (const auto& file : pluginCatalog_->files)
            if ((file.Kind == commands::FileChoiceKind::Edit) == (command == CM_FIND_EDIT_WITH))
            {
                auto& row = rows.emplace_back();
                row.text = commands::FileChoiceMenuText(file.Label);
                bind(row, file.Id);
            }
        if (!rows.empty())
            AssignHotKeys(rows);
        else
        {
            auto& row = rows.emplace_back();
            row.unavailable = true;
            spec_.client.catalog->FindString(command == CM_FIND_EDIT_WITH ? IDS_EDITWITH_EMPTY : IDS_VIEWWITH_EMPTY, row.text);
        }
        return rows;
    }

    std::optional<unsigned> QtMainFrame::WindowShortcut(const std::wstring& context, const QKeyEvent& key, bool editing, std::wstring* saved)
    {
        if (AppliedBindings().Overrides.empty() || !EnsureActions() || QApplication::activePopupWidget())
            return {};
        const auto chord = QtActionChord(key);
        if (!chord.Valid() || (editing && commands::TextOwnsChord(chord)))
            return {};
        const auto generation = actions_->Read();
        const auto resolution = generation->Bindings->Resolve(generation->Catalogue->Graph(), context, chord);
        if (resolution.Kind == commands::ResolutionKind::Suppressed)
            return 0;
        if (resolution.Kind != commands::ResolutionKind::Resolved || !AppliedBindings().Overrides.count(resolution.ActionId))
            return {};
        const auto* action = generation->Catalogue->Find(resolution.ActionId);
        if (!action || !EditableWindowAction(*action))
            return {};
        if (action->Adapter == commands::SavedFindActionAdapter || IsChoice(*action))
        {
            if (saved)
                *saved = action->Id;
            return 0;
        }
        return static_cast<unsigned>(action->Adapter);
    }

    void QtMainFrame::WindowShortcutHints(const std::wstring& context, std::vector<QtMenuPopupRow>& rows)
    {
        if (AppliedBindings().Overrides.empty() || !EnsureActions())
            return;
        const auto generation = actions_->Read();
        for (auto& row : rows)
        {
            if (row.submenu)
                WindowShortcutHints(context, row.children);
            else if (row.id)
                for (const auto& [id, overrides] : AppliedBindings().Overrides)
                {
                    const auto* action = generation->Catalogue->Find(id);
                    if (!action || action->Adapter != row.id || !generation->Catalogue->Supports(*action, context) || !EditableWindowAction(*action))
                        continue;
                    row.text.resize(std::min(row.text.size(), row.text.find(L'\t')));
                    const auto hint = ShortcutText(id, context);
                    if (!hint.empty())
                        row.text += L"\t" + hint;
                    break;
                }
        }
    }

    void QtMainFrame::OpenWindowPalette(QWidget* owner, const std::wstring& context, std::function<bool()> current,
                                        std::function<bool(unsigned)> enabled, std::function<void(unsigned)> execute,
                                        std::function<bool(const std::wstring&, bool)> saved)
    {
        using namespace commands;
        auto* modal = QApplication::activeModalWidget();
        if (!owner || !spec_.client.catalog || (modal && modal != owner))
            return;
        const auto text = [language = spec_.client.catalog](unsigned id)
        {
            const auto* value = language->FindStringPointer(id);
            return value ? *value : std::wstring();
        };
        if (!EnsureActions())
        {
            QtMessageBox::Start(text(IDS_ERRORTITLE), text(IDS_ACTION_LOAD_ERROR), QtSystemIcon::Exclamation, QtControls(), owner);
            return;
        }
        const QPointer<QWidget> target(owner);
        const auto actions = actions_;
        const auto generation = actions->Read();
        const auto valid = [self = QPointer<QtMainFrame>(this), target, current = std::move(current), generation]
        { return self && target && target->isVisible() && current() && self->EnsureActions() && self->actions_->Read() == generation; };
        EndpointCallbacks endpoint;
        endpoint.OwnerThread = GuiOwner();
        endpoint.Validate = [valid](const Origin&)
        { return valid(); };
        const auto query = [enabled, text, saved](const Action& action, const Origin&)
        {
            const bool available = (action.Adapter == SavedFindActionAdapter || IsChoice(action)) ? saved && saved(action.Id, false)
                                                                                                  : !action.OpensPalette && EditableWindowAction(action) && enabled(static_cast<unsigned>(action.Adapter));
            return Availability{available, false, available ? std::wstring() : text(IDS_ACTION_UNAVAILABLE)};
        };
        endpoint.Query = query;
        endpoint.Execute = [execute, saved](const Action& action, const Origin&)
        {
            if (action.Adapter == SavedFindActionAdapter || IsChoice(action))
                return saved && saved(action.Id, true);
            execute(static_cast<unsigned>(action.Adapter));
            return true;
        };
        auto origin = actions->Register(std::move(endpoint), context);
        if (!origin.Endpoint)
        {
            QtMessageBox::Start(text(IDS_ERRORTITLE), text(IDS_ACTION_LOAD_ERROR), QtSystemIcon::Exclamation, QtControls(), owner);
            return;
        }
        origin.Source = ActionSource::Palette;
        std::vector<SearchRecord> records;
        std::vector<std::wstring> hints;
        for (const auto& [id, action] : generation->Catalogue->All())
        {
            if (action.OpensPalette || !generation->Catalogue->Supports(action, context))
                continue;
            const auto label = action.Label.empty() ? text(action.LabelResource) : action.Label;
            if (label.empty())
                continue;
            const auto availability = query(action, origin);
            records.push_back({id, action.Adapter == SavedFindActionAdapter ? label : DisplayActionText(label), action.Category.empty() ? text(action.CategoryResource) : action.Category,
                               action.Aliases, availability.Enabled, availability.Reason, action.Provider});
            hints.push_back(ShortcutText(id, context));
        }
        auto* palette = new QtCommandPalette(*spec_.client.catalog, std::move(records), std::move(hints), paletteRecents_, owner);
        const QPointer<QtMainFrame> frame(this);
        const auto lifetime = std::make_shared<ScopedEndpoint>(actions, origin.Endpoint);
        QObject::connect(this, &QObject::destroyed, palette, &QWidget::close);
        palette->Open([frame, target, palette, valid, lifetime, origin, text](int answer)
                      {
            const auto id = palette->Chosen();
            palette->deleteLater();
            if (!frame || !target || id.empty())
                return;
            if (answer == ui::PaletteEdit && valid())
            {
                frame->OpenKeyboardEditor(target, id);
                return;
            }
            const auto result = answer == 1 ? lifetime->actions->Submit({id, origin}, GuiOwner()) : DispatchResult::StaleOrigin;
            if (!frame || !target)
                return;
            if (result == DispatchResult::Executed)
            {
                auto& recent = frame->paletteRecents_;
                recent.erase(std::remove(recent.begin(), recent.end(), id), recent.end());
                recent.insert(recent.begin(), id);
                if (recent.size() > 12) recent.resize(12);
            }
            else
                QtMessageBox::Start(text(IDS_ERRORTITLE), text(result == DispatchResult::StaleOrigin ? IDS_ACTION_STALE : IDS_ACTION_UNAVAILABLE),
                                    QtSystemIcon::Exclamation, QtControls(), target); });
    }

    int QtMainFrame::ShownUserMenuItem(const std::wstring& id) const
    {
        const std::vector<bool> shown = UserMenuItemsShown(UserMenuItems(), mainClient_->UserMenuContext());
        for (size_t i = 0; i < pluginCatalog_->menu.size() && i < shown.size(); i++)
            if (shown[i] && !pluginCatalog_->menu[i].Id.empty() &&
                commands::UserMenuChoiceId(pluginCatalog_->menu[i], commands::UserMenuScope::MainPanel) == id)
                return static_cast<int>(i);
        return -1;
    }

    bool QtMainFrame::ChoiceEnabled(unsigned command, const PaneEnablerFacts* facts) const
    {
        const int active = mainClient_->ActivePanel();
        if (mainClient_->IsPluginFsPanel(active))
            return false;
        if (command == CM_USERMENU)
            return !mainClient_->IsArchivePanel(active) && mainClient_->TreeAllowsCommand(command);
        return mainClient_->MenuCommandEnabled(command == CM_EDIT_WITH ? CM_EDIT : CM_VIEW, true, facts);
    }

    void QtMainFrame::OpenCommandPalette()
    {
        DispatchMainAction({});
    }

    void QtMainFrame::DispatchMainAction(const std::wstring& shortcutAction)
    {
        using namespace commands;
        if (!mainClient_ || !menuBar_ || !spec_.client.catalog || QApplication::activeModalWidget() || mainClient_->SwitchingTabs())
            return;
        auto text = [this](unsigned id)
        {
            const auto* value = spec_.client.catalog->FindStringPointer(id);
            return value ? *value : std::wstring();
        };
        if (!EnsureActions())
        {
            QtMessageBox::Start(text(IDS_ERRORTITLE), text(IDS_ACTION_LOAD_ERROR), QtSystemIcon::Exclamation, QtControls(), this);
            return;
        }
        const auto base = actions_->Read();
        auto actions = actions_;
        auto plugins = std::make_shared<PluginTargets>(pluginCatalog_->targets);
        std::wstring lastCommand;
        if (const auto* host = mainClient_->PluginHost())
        {
            const auto& last = host->LastCommand();
            lastCommand = PluginMenuActionId(last.dll, last.id);
        }
        const auto generation = actions->Read();
        auto panelAt = [this](int side)
        { return side ? mainClient_->RightPanel() : mainClient_->LeftPanel(); };
        auto* panel = panelAt(mainClient_->ActivePanel());
        const auto context = ActionContext();
        const int invoking = mainClient_->ActivePanel();
        using ObjectKey = decltype(QtFileObjectKey(std::wstring{}));
        using Subject = std::tuple<std::wstring, PaneRowKind, ObjectKey>;
        struct Target
        {
            uint32_t tab = 0;
            uint64_t lifetime = 0;
            std::wstring path, tabLocation;
            std::shared_ptr<const QtPaneGeneration> unidentifiedListing;
            std::pair<uint64_t, uint64_t> treeCursor{};
            std::optional<Subject> caret;
            std::vector<Subject> selection;
        };
        auto targets = [this, panelAt]
        {
            std::array<Target, 2> snapshot;
            for (int side : {0, 1})
            {
                auto* panel = panelAt(side);
                const auto& tab = panel->TabStrip()->tabs.ActiveTab();
                auto& target = snapshot[side];
                target.tab = tab.Id;
                target.lifetime = tab.Lifetime;
                target.path = mainClient_->GeneralPath(side);
                target.tabLocation = tabs::FullLocation(tab, PathSeparator(NativePathFlavor()));
                if (tab.Role == tabs::TabRole::Tree && panel->TreePane())
                {
                    const auto path = panel->TreePane()->ActionPath(false);
                    target.treeCursor = panel->TreePane()->ActionCursor();
                    target.caret = Subject{path, PaneRowKind::Dir, QtFileObjectKey(path)};
                    continue;
                }
                const auto* box = panel->ItemsBox();
                for (int i = 0; i < box->Model().RowCount(); ++i)
                {
                    if (i != box->Caret() && !box->Selected(i))
                        continue;
                    const auto& row = box->Model().Row(i);
                    Subject item{row.name, row.kind, {}};
                    if (tab.Kind == tabs::LocationKind::Disk && spec_.client.liveListing && row.kind != PaneRowKind::UpDir)
                    {
                        std::get<2>(item) = QtFileObjectKey(PathJoin(NativePathFlavor(), target.path, row.name));
                        if (!std::get<2>(item))
                            target.unidentifiedListing = box->Model().GenerationPointer();
                    }
                    if (i == box->Caret())
                        target.caret = item;
                    if (box->Selected(i))
                        target.selection.push_back(std::move(item));
                }
            }
            return snapshot;
        };
        const auto before = targets();
        const QPointer<QtMainFrame> self(this);
        auto valid = [this, self, invoking, targets, before, base, revision = choiceRevision_]
        {
            if (!self || !self->isVisible() || !actions_ || actions_->Read() != base || revision != choiceRevision_ ||
                mainClient_->ActivePanel() != invoking || mainClient_->SwitchingTabs())
                return false;
            const auto now = targets();
            for (int i : {0, 1})
                if (now[i].tab != before[i].tab || now[i].lifetime != before[i].lifetime || now[i].path != before[i].path ||
                    now[i].tabLocation != before[i].tabLocation || now[i].unidentifiedListing != before[i].unidentifiedListing ||
                    now[i].treeCursor != before[i].treeCursor || now[i].caret != before[i].caret ||
                    now[i].selection != before[i].selection)
                    return false;
            return true;
        };
        auto known = std::make_shared<std::map<unsigned, bool>>();
        auto visit = [&](auto&& recurse, const std::vector<QtMenuPopupRow>& rows) -> void
        {
            for (const auto& row : rows)
                if (row.submenu)
                    recurse(recurse, row.children);
                else if (row.id && !row.separator)
                    known->emplace(row.id, !row.unavailable);
        };
        for (const auto& rows : spec_.menuBar.popups)
            visit(visit, rows);
        for (const auto& button : MainToolBarButtonCommands)
            if (button.id == CM_ACTIVENAME || button.id == CM_ACTIVEEXT || button.id == CM_ACTIVETIME || button.id == CM_ACTIVESIZE)
                known->emplace(button.id, true);
        const QPointer<QWidget> undoTarget(mainClient_->CurrentUndoTarget());
        const auto query = [this, self, known, text, undoTarget, plugins, lastCommand](const Action& action, const PaneEnablerFacts* facts)
        {
            const bool repeat = action.Adapter == CM_LAST_PLUGIN_CMD;
            const auto& pluginId = repeat ? lastCommand : action.Id;
            if (const auto it = plugins->find(pluginId); it != plugins->end())
            {
                const auto& target = it->second;
                auto* host = mainClient_->PluginHost();
                const auto skill = MainMenuSkillFromConfig(spec_.skillLevel);
                if (host && !host->InPlugin() && target.Current(*host, pluginId, skill) && mainClient_->TreeAllowsCommand(CM_LAST_PLUGIN_CMD))
                {
                    const auto& owner = host->Plugins()[target.plugin];
                    const auto& last = host->LastCommand();
                    if (!repeat || (owner.loaded && PluginMenuActionId(last.dll, last.id) == lastCommand))
                    {
                        if (!owner.loaded && owner.menu[target.item].callGetState)
                            return Availability{true, false, {}};
                        const auto mask = PluginMaskFor(target.plugin, PluginEventMask());
                        const auto state = host->MenuItemState(target.plugin, target.item, mask);
                        if (!self || !self->isVisible())
                            return Availability{};
                        if ((state & plugins::MenuItemStateEnabled) && !(state & plugins::MenuItemStateHidden) &&
                            mainClient_->PluginHost() == host && target.Current(*host, pluginId, skill))
                            return Availability{true, (state & plugins::MenuItemStateChecked) != 0, {}};
                    }
                }
                return Availability{false, false, text(IDS_ACTION_UNAVAILABLE)};
            }
            const unsigned cmd = static_cast<unsigned>(action.Adapter);
            const auto found = known->find(cmd);
            bool enabled = !repeat && cmd != CM_COMMAND_PALETTE && found != known->end();
            if (cmd == CM_USERMENU || cmd == CM_VIEW_WITH || cmd == CM_EDIT_WITH)
                enabled = ChoiceEnabled(cmd, facts) && (cmd != CM_USERMENU || !IsChoice(action) || ShownUserMenuItem(action.Id) >= 0);
            else if (enabled)
            {
                if (cmd == CM_UNDO)
                    enabled = mainClient_->CanUndo(undoTarget.data());
                else
                    enabled = spec_.client.liveListing ? mainClient_->MenuCommandEnabled(cmd, found->second, facts) : found->second;
            }
            else if (!repeat && found == known->end() && spec_.client.liveListing)
            {
                bool unlisted = false;
                enabled = UnlistedCommandEnabled(cmd, unlisted);
            }
            return Availability{enabled, false, enabled ? std::wstring() : text(IDS_ACTION_UNAVAILABLE)};
        };
        EndpointCallbacks endpoint;
        endpoint.OwnerThread = GuiOwner();
        endpoint.Validate = [valid](const Origin&)
        { return valid(); };
        endpoint.Query = [query](const Action& action, const Origin&)
        { return query(action, nullptr); };
        endpoint.Execute = [this, undoTarget, plugins, lastCommand, valid, query](const Action& action, const Origin&)
        {
            const auto& pluginId = action.Adapter == CM_LAST_PLUGIN_CMD ? lastCommand : action.Id;
            if (const auto it = plugins->find(pluginId); it != plugins->end())
            {
                auto* host = mainClient_->PluginHost();
                auto& target = it->second;
                if (!host || !target.Current(*host, pluginId, MainMenuSkillFromConfig(spec_.skillLevel)))
                    return false;
                if (!host->Plugins()[target.plugin].loaded)
                {
                    if (!host->Test(target.plugin) || !valid() || host != mainClient_->PluginHost())
                        return false;
                    PluginTargets refreshed;
                    PluginEntries(*host, refreshed);
                    const auto live = refreshed.find(pluginId);
                    if (live == refreshed.end() || live->second.instance != target.instance || !host->Plugins()[live->second.plugin].loaded)
                        return false;
                    target = live->second;
                    if (!query(action, nullptr).Enabled || !valid())
                        return false;
                }
                return RunPluginCommand(target.plugin, target.command);
            }
            if (IsChoice(action))
            {
                const auto found = pluginCatalog_->choices.find(action.Id);
                if (found == pluginCatalog_->choices.end() || !pluginCatalog_->Current(mainClient_->PluginHost()))
                    return false;
                const auto choice = found->second;
                if (choice.command == CM_USERMENU)
                {
                    const int item = ShownUserMenuItem(action.Id);
                    if (item < 0)
                        return false;
                    mainClient_->RunUserMenuItem(item);
                }
                else
                    mainClient_->ViewOrEdit(mainClient_->ActivePanel(), choice.command == CM_EDIT_WITH, 0, choice.index);
                return true;
            }
            if (action.Adapter == CM_UNDO)
                mainClient_->ExecuteUndo(undoTarget.data());
            else
                dispatchMenu_(static_cast<unsigned>(action.Adapter));
            return true;
        };
        auto origin = actions->Register(std::move(endpoint), context);
        if (!origin.Endpoint)
        {
            ShowError(text(IDS_ERRORTITLE), text(IDS_ACTION_LOAD_ERROR));
            return;
        }
        const auto lifetime = std::make_shared<ScopedEndpoint>(actions, origin.Endpoint);
        if (!shortcutAction.empty())
        {
            origin.Source = ActionSource::Keyboard;
            QTimer::singleShot(0, this, [lifetime, origin, shortcutAction]
                               {
                const auto result = lifetime->actions->Submit({shortcutAction, origin}, GuiOwner());
                if (result != DispatchResult::Executed && result != DispatchResult::Unavailable)
                    qWarning("Plugin shortcut rejected: %d", static_cast<int>(result)); });
            return;
        }
        origin.Source = ActionSource::Palette;
        std::vector<SearchRecord> records;
        std::vector<std::wstring> shortcuts;
        const auto facts = mainClient_->EnablerFacts();
        for (const auto& [id, action] : generation->Catalogue->All())
        {
            if (!generation->Catalogue->Supports(action, context))
                continue;
            const bool resource = action.Label.empty();
            const auto label = resource ? text(action.LabelResource) : action.Label;
            if (label.empty() || (resource && label.find(L"%") != std::wstring::npos))
                continue;
            const auto available = query(action, &facts);
            if (!self || !self->isVisible())
                return;
            auto name = MainActionLabel(action, DisplayActionText(label));
            auto aliases = action.Aliases;
            if (id == L"core.tabs.tree")
            {
                const auto current = DisplayActionText(text(mainClient_->TreeToggleLabel(invoking, panel->TabStrip()->tabs.Active())));
                if (name != current)
                {
                    aliases.push_back(std::move(name));
                    name = current;
                }
            }
            records.push_back({id, std::move(name), action.Category.empty() ? text(action.CategoryResource) : action.Category, std::move(aliases), available.Enabled,
                               available.Reason, action.Provider});
            shortcuts.push_back(ShortcutText(id, context));
        }
        auto* dialog = new QtCommandPalette(*spec_.client.catalog, std::move(records), std::move(shortcuts), paletteRecents_, this);
        dialog->Open([this, self, dialog, lifetime, origin, valid](int answer)
                     {
            const auto id = dialog->Chosen();
            dialog->deleteLater();
            if(answer==ui::PaletteEdit)
            {
                if(valid()) OpenKeyboardEditor(this,id);
                else if(const auto* reason=spec_.client.catalog->FindStringPointer(IDS_ACTION_STALE))
                    QtMessageBox::Start({},*reason,QtSystemIcon::Exclamation,QtControls(),this);
                return;
            }
            if (answer != 1 || id.empty())
                return;
            QTimer::singleShot(0, this, [this, self, lifetime, origin, id] {
                const auto result = lifetime->actions->Submit({id, origin}, GuiOwner());
                if (!self || !self->isVisible())
                    return;
                if (result == DispatchResult::Executed)
                {
                    paletteRecents_.erase(std::remove(paletteRecents_.begin(), paletteRecents_.end(), id), paletteRecents_.end());
                    paletteRecents_.insert(paletteRecents_.begin(), id);
                    if (paletteRecents_.size() > 12) paletteRecents_.resize(12);
                }
                else if (const auto* reason = spec_.client.catalog->FindStringPointer(result == DispatchResult::StaleOrigin ? IDS_ACTION_STALE : IDS_ACTION_UNAVAILABLE))
                {
                    const auto* title = spec_.client.catalog->FindStringPointer(IDS_ERRORTITLE);
                    QtMessageBox::Start(title ? *title : L"", *reason, QtSystemIcon::Exclamation, QtControls(), this);
                }
            }); });
    }
}
