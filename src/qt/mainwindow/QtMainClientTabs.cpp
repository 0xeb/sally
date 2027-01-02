// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtMainClient.h"
#include "QtPanelTabStrip.h"
#include "QtFolderTreePane.h"
#include "QtSyncErrorPane.h"
#include "common/PaneDelete.h"
#include "common/PlatformCapabilities.h"
#include "common/PanelTabPairs.h"
#include "../controls/QtControlPainter.h"
#include "../dialogs/QtDialogControls.h"
#include "../dialogs/QtMessageBox.h"
#include "../platform/QtPlatformServices.h"
#include "common/lang/LanguageCatalog.h"
#include "lang/lang.rh"
#include "resource.rh2"
#include "panel_item_commands.h"
#include "texts.rh2"
#include <QPainter>
#include <QApplication>
#include <QClipboard>
#include <QTimer>
#include <chrono>
#include <utility>

namespace sally::qt
{
    using namespace tabs;

    namespace
    {
        QColor ToColor(SalRgb c) { return QColor(c.R, c.G, c.B); }
        QColor FromColorRef(uint32_t c) { return QColor(c & 255, (c >> 8) & 255, (c >> 16) & 255); }

        PanelLocation Location(const TabRecord& tab) { return {tab.Kind, tab.Primary, tab.Secondary}; }
        bool CanFollow(const TabRecord& receiver, const PanelLocation& destination)
        {
            if (receiver.Role == TabRole::Tree)
                return destination.Kind == LocationKind::Disk && tree::IsLocalTreeLocation(destination.Primary);
            return receiver.Kind != LocationKind::PluginFS && destination.Kind != LocationKind::PluginFS;
        }
        uint64_t LinkTime()
        {
            return std::chrono::duration_cast<std::chrono::milliseconds>(
                       std::chrono::steady_clock::now().time_since_epoch()).count();
        }

        class TabColorDialog final : public QtDialogHost
        {
        public:
            TabColorDialog(const SalLangDialog& layout, const TabRecord& tab, QWidget* parent)
                : QtDialogHost(layout, QtControls(), parent), tab_(tab), dark_(Painter().Colors().dark)
            {
                setObjectName(QStringLiteral("tabColorDialog"));
                setWindowTitle(windowTitle() + QStringLiteral(" \u2013 ") + QString::fromStdWString(DisplayTitle(tab)));
                if (auto* radio = dynamic_cast<QtDialogCheck*>(Control(dark_ ? IDC_TAB_COLOR_DARK : IDC_TAB_COLOR_LIGHT)))
                    CheckRadio(radio);
                for (int i = 0; i < kTabColorCount; ++i)
                    if (auto* button = ReplaceControl<QtDialogPushButton>(IDC_TAB_COLOR_FIRST + i))
                        button->SetSkin([this, button, color = static_cast<TabColor>(i)](QImage& image, bool focused)
                                        { PaintSwatch(image, *button, color, focused); });
                SetFocusToId(IDC_TAB_COLOR_FIRST + static_cast<int>(tab.ColorFor(dark_)));
                KeepOwnFocus();
            }
            void Clicked(uint32_t id) override
            {
                if (id == IDC_TAB_COLOR_LIGHT || id == IDC_TAB_COLOR_DARK)
                {
                    dark_ = id == IDC_TAB_COLOR_DARK;
                    update();
                }
            }
            void Command(uint32_t id) override
            {
                if (id == 1 || (id >= IDC_TAB_COLOR_FIRST && id <= IDC_TAB_COLOR_LAST))
                {
                    if (ColorFromDialogCommand(id, FocusedId(), IDC_TAB_COLOR_FIRST, 1, chosen_))
                        End(1);
                    return;
                }
                QtDialogHost::Command(id);
            }
            TabColor Chosen() const { return chosen_; }
            bool Dark() const { return dark_; }

        private:
            void PaintSwatch(QImage& image, QtDialogControl& button, TabColor color, bool focused)
            {
                const QRect r = button.Rect();
                const auto& ui = Painter().Colors();
                const QColor ink = ToColor(ui.text);
                const int textHeight = Text().Metrics().height + 2;
                const QRect chip = r.adjusted(4, 4, -4, -textHeight - 4);
                TabColorShades shades{};
                const bool colored = ShadesFor(color, dark_, shades);
                {
                    QPainter p(&image);
                    p.fillRect(r, ToColor(ui.face));
                    p.fillRect(chip, colored ? FromColorRef(shades.Tint) : dark_ ? QColor(30, 30, 31)
                                                                                 : ToColor(ui.window));
                    p.setPen(QColor(128, 128, 128));
                    p.drawRect(chip.adjusted(0, 0, -1, -1));
                    if (tab_.ColorFor(dark_) == color)
                    {
                        p.setPen(colored ? FromColorRef(shades.Line) : ink);
                        p.drawRect(r.adjusted(0, 0, -1, -1));
                        p.drawRect(r.adjusted(1, 1, -2, -2));
                    }
                }
                const auto label = AccessibleLabelText(button.Text());
                Text().DrawPlain(image, r.left() + (r.width() - Text().PlainWidth(label)) / 2,
                                 r.bottom() - textHeight - 1, label, ink);
                if (focused && KeyboardCues())
                    Painter().FocusRect(image, r.adjusted(2, 2, -2, -2));
            }
            TabRecord tab_;
            bool dark_;
            TabColor chosen_ = TabColor::Default;
        };
    }

    QtTabSession QtMainClient::TabSession(int panel)
    {
        if (closingTabs_[panel])
            return *closingTabs_[panel];
        if (spec_.tabSessions[panel].preserveStored)
            return spec_.tabSessions[panel];
        if (listed_[panel] && !pending_[panel].active && !failureBox_[panel] && !TabBusy(panel))
            CaptureTab(panel);
        const auto& set = (panel == 0 ? left_ : right_)->TabStrip()->tabs;
        return {set.Records(), set.Active(), false};
    }

    bool QtMainClient::TabBusy(int panel) const
    {
        return launchingTab_[panel] || recoveringTab_[panel] ||
               (activationProbe_[panel] && listers_[panel] && *activationProbe_[panel] == listers_[panel]->Latest()) ||
               (pending_[panel].active && pending_[panel].change.tabDestination.has_value());
    }

    void QtMainClient::FreezeClosingTabs(bool freeze)
    {
        if (!freeze)
            closingActivePanel_.reset();
        else if (!closingActivePanel_)
            closingActivePanel_ = ActivePanel();
        for (int panel = 0; panel < 2; ++panel)
            if (!freeze)
                closingTabs_[panel].reset();
            else if (!closingTabs_[panel])
                closingTabs_[panel] = TabSession(panel);
    }

    void QtMainClient::RestoreStartupTabs()
    {
        ReconcileTabLinks();
        for (int panel = 0; panel < 2; ++panel)
        {
            if (!startupTab_[panel] || !listers_[panel])
                continue;
            activationDemand_[panel] = tabLinks_.Due(Endpoint(panel, *startupTab_[panel]), LinkTime());
            auto restore = [this, panel] {
                if (!startupTab_[panel])
                    return;
                const auto tab = *startupTab_[panel];
                startupTab_[panel].reset();
                if (tab.Kind == LocationKind::Archive && tab.PairKey && tab.PendingLocation &&
                    tab.PendingLocation->Kind == LocationKind::Disk)
                {
                    ActivateTab(panel, (panel ? right_ : left_)->TabStrip()->tabs, 0, {}, {}, true);
                    return;
                }
                PathChange change;
                change.focusName = tab.FocusedName;
                change.top = tab.TopIndex;
                change.tabSelection = tab.SelectedNames;
                change.prepareTab = [this, panel, tab] { ApplyTabSettings(panel, tab); };
                if (tab.Role == TabRole::Tree || tab.PairKey)
                    change.finishTab = [this, panel](bool ok) {
                        if (ok)
                        {
                            PresentTree(panel);
                            QTimer::singleShot(0, this, [this, panel] { ApplyLinkedLocation(panel, true); });
                        }
                    };
                const auto path = FullLocation(tab, PathSeparator(NativePathFlavor()));
                change.tabDestination = path;
                ChangePath(panel, path, change);
            };
            if (reading_[panel].active || pending_[panel].active)
                heldCommands_[panel].push_back(std::move(restore));
            else
                restore();
        }
    }

    void QtMainClient::BindTabStrip(int panel)
    {
        auto* owner = panel == 0 ? left_ : right_;
        auto* strip = owner->TabStrip();
        const auto& saved = spec_.tabSessions[panel];
        strip->errorTitle = [this, panel](const TabRecord& tab) {
            const auto* state = tabLinks_.Find(Endpoint(panel, tab));
            if (!state || !state->HasFailedListing())
                return std::wstring();
            TabRecord requested;
            requested.Primary = state->Desired->Primary;
            return PaneFormatOne(Text(IDS_SYNC_FAILED_TITLE), DisplayTitle(requested));
        };
        strip->linkState = [this, panel](const TabRecord& tab) { return tabLinks_.RelationshipState(Endpoint(panel, tab)); };
        if (!saved.records.empty() && !saved.preserveStored)
        {
            auto records = saved.records;
            auto at = saved.active;
            bool restore = spec_.restoreTabLocation[panel];
            if (!restore && at < records.size() && (records[at].Role != TabRole::Browser || records[at].PairKey))
            {
                if (records.size() < PanelTabSet::kMaxTabs)
                    records.insert(records.begin() + ++at, TabRecord{});
                else
                {
                    const auto free = std::find_if(records.begin(), records.end(), [](const auto& tab) {
                        return tab.Role == TabRole::Browser && !tab.PairKey && !tab.Locked;
                    });
                    if (free != records.end())
                    {
                        at = static_cast<size_t>(free - records.begin());
                        *free = {};
                    }
                    else
                    {
                        restore = true;
                        QTimer::singleShot(0, this, [this, strip] { ShowError(IDS_INFOTITLE, strip->limitTip); });
                    }
                }
            }
            strip->tabs.Replace(std::move(records), at);
            if (restore)
                startupTab_[panel] = strip->tabs.ActiveTab();
        }
        if (!startupTab_[panel])
            strip->tabs.ActiveTab().Primary = panel && spec_.rightDirectoryLine.textAssigned ? spec_.rightDirectoryLine.text : spec_.directoryLine.text;
        strip->newLabel = NewTabButtonLabel(Text(IDS_MENU_TAB_NEW));
        strip->focusPanel = [this, panel] { FocusPanel(panel == 0); };
        const auto label = Text(IDS_MENU_TAB_NEW);
        const auto shortcut = label.find(L'\t');
        strip->newTip = strip->newLabel + (shortcut == std::wstring::npos ? L"" : L" (" + label.substr(shortcut + 1) + L")");
        strip->limitTip = Text(IDS_TAB_LIMIT);
        if (const auto arg = strip->limitTip.find(L"%d"); arg != std::wstring::npos)
            strip->limitTip.replace(arg, 2, std::to_wstring(PanelTabSet::kMaxTabs));
        strip->activate = [this, panel, strip](uint32_t id)
        {
            FocusPanel(panel == 0);
            if (WaitForRead(panel, [strip, id]
                            { strip->activate(id); }))
                return;
            const auto index = strip->tabs.IndexOf(id);
            if (index == PanelTabSet::npos || index == strip->tabs.Active() || !listers_[panel] || failureBox_[panel])
                return;
            CaptureTab(panel);
            auto next = strip->tabs;
            next.Activate(index);
            ActivateTab(panel, std::move(next));
        };
        strip->command = [this, panel](unsigned cmd, uint32_t id)
        { TabCommand(panel, cmd, id); };
        strip->menu = [this, panel](uint32_t id, QPoint at, bool overflow)
        { TabMenu(panel, id, at, overflow); };
        strip->sortMenu = [this, panel, strip](uint32_t id, const QPoint& global) {
            if (!openDropMenu_ || SwitchingTabs() || strip->tabs.ActiveTab().Id != id)
                return;
            const auto& tab = strip->tabs.ActiveTab();
            if (tab.Role != TabRole::Tree)
                return;
            const auto life = tab.Lifetime;
            const bool date = tab.SortType == stTime;
            const bool descending = tab.ReverseSort != (date && configPanels_.sortNewerOnTop);
            std::vector<QtMenuPopupRow> rows;
            auto add = [&](unsigned command, unsigned text, bool checked, bool disabled = false) {
                auto& row = rows.emplace_back();
                row.id = command;
                row.text = Text(text);
                row.checked = checked;
                row.unavailable = disabled;
                row.radio = true;
            };
            add(1, IDS_COLUMN_NAME_NAME, !date);
            add(2, IDS_TREE_SORT_DATE, date);
            rows.emplace_back().separator = true;
            add(3, date ? IDS_TREE_SORT_OLDEST : IDS_TREE_SORT_AZ, !descending);
            add(4, date ? IDS_TREE_SORT_NEWEST : IDS_TREE_SORT_ZA, descending);
            rows.emplace_back().separator = true;
            add(5, IDS_TREE_SORT_SIZE, false, true);
            openDropMenu_(rows, QRect(global, QSize(1, 1)), false, [this, panel, strip, id, life](unsigned choice) {
                auto& current = strip->tabs.ActiveTab();
                if (!choice || choice > 4 || current.Id != id || current.Lifetime != life || current.Role != TabRole::Tree)
                    return;
                if (choice <= 2 && current.SortType != (choice == 2 ? stTime : stName))
                {
                    current.SortType = choice == 2 ? stTime : stName;
                    current.ReverseSort = false;
                }
                if (choice >= 3)
                    current.ReverseSort = (choice == 4) != (current.SortType == stTime && configPanels_.sortNewerOnTop);
                PresentTree(panel);
                strip->Refresh();
            });
        };
        strip->moveToGap = [this, owner, panel](uint32_t id, size_t gap)
        {
            auto& set = owner->TabStrip()->tabs;
            if (!pending_[panel].active && set.MoveToGap(set.IndexOf(id), gap) != PanelTabSet::npos)
                owner->RefreshTabStrip(alwaysShowTabs_);
        };
        owner->RefreshTabStrip(alwaysShowTabs_);
    }

    void QtMainClient::CaptureTab(int panel)
    {
        if (startupTab_[panel] || closingTabs_[panel])
            return;
        auto* owner = panel == 0 ? left_ : right_;
        auto* box = owner->ItemsBox();
        auto& tab = owner->TabStrip()->tabs.ActiveTab();
        if (tab.Role == TabRole::Tree)
        {
            if (auto* tree = owner->TreePane(); tree && tree->Shows(tab))
                tree->Capture(tab);
            return;
        }
        tab.Kind = archive_[panel] ? LocationKind::Archive : pluginFs_[panel] ? LocationKind::PluginFS
                                                                              : LocationKind::Disk;
        tab.Primary = archive_[panel] ? archive_[panel]->file : pluginFs_[panel] ? pluginFs_[panel]->fsName
                                                                                 : livePaths_[panel];
        tab.Secondary = archive_[panel] ? archive_[panel]->inner : pluginFs_[panel] ? pluginFs_[panel]->userPart
                                                                                    : L"";
        tab.ObserveFilesSettings(!listers_[panel]->Options().filesOnly, box->ViewTemplate(), static_cast<int>(box->Sort().type),
                                 box->Sort().reverse, filters_[panel].enabled, filters_[panel].masks.c_str());
        tab.ViewTemplate = box->ViewTemplate();
        tab.SortType = static_cast<int>(box->Sort().type);
        tab.ReverseSort = box->Sort().reverse;
        tab.FilterEnabled = filters_[panel].enabled;
        tab.Filter = filters_[panel].masks;
        const int caret = box->Caret();
        tab.FocusedName = caret >= 0 && caret < box->Model().RowCount() ? box->Model().Row(caret).name : L"";
        tab.TopIndex = box->TopIndex();
        tab.SelectedNames.clear();
        for (const auto& pair : box->SelectedNames())
            tab.SelectedNames.push_back(pair.second);
        tab.Dormant = false;
    }

    void QtMainClient::ApplyTabSettings(int panel, const TabRecord& tab)
    {
        auto* box = (panel == 0 ? left_ : right_)->ItemsBox();
        if (box->ViewTemplate() != tab.ViewTemplate)
            box->SetViewTemplate(tab.ViewTemplate);
        auto sort = box->Sort();
        if (sort.type != static_cast<CSortType>(tab.SortType) || sort.reverse != tab.ReverseSort)
        {
            sort.type = static_cast<CSortType>(tab.SortType);
            sort.reverse = tab.ReverseSort;
            SetPanelSort(panel, sort);
        }
        filters_[panel] = {tab.FilterEnabled, tab.Filter};
        auto options = listers_[panel]->Options().filter;
        options.mask = PaneFilterMask(filters_[panel]);
        listers_[panel]->SetFilterOptions(options);
        listers_[panel]->SetFilesOnly(!tab.ShowFolders);
    }

    void QtMainClient::PresentTree(int panel)
    {
        auto* owner = panel ? right_ : left_;
        const auto& tab = owner->TabStrip()->tabs.ActiveTab();
        if (tab.Role != TabRole::Tree)
        {
            owner->HideTreePane();
            return;
        }

        auto* view = owner->ShowTreePane();
        owner->TabStrip()->newerOnTop = configPanels_.sortNewerOnTop;
        const bool date = tab.SortType == stTime;
        const bool descending = tab.ReverseSort != (date && configPanels_.sortNewerOnTop);
        owner->TabStrip()->sortDescription = Text(date ? IDS_TREE_SORT_MODIFIED : IDS_COLUMN_NAME_NAME) +
                                              (descending ? L" \u2193" : L" \u2191");
        if (!view->Shows(tab))
        {
            view->retryLabel = QString::fromStdWString(AccessibleLabelText(Text(IDS_TREE_RETRY)));
            view->pressAction = spec_.accessible.press;
            view->typingPolicy = spec_.tabPreferences.typingFollow;
            view->routeText = [this, view](const std::wstring& text, bool alt) {
                if (alt && !configPanels_.quickSearchEnterAlt)
                    return false;
                const bool redirect = configPanels_.quickSearchEnterAlt && !spec_.runPolicies.noRun &&
                                      (!commandLine_ || commandLine_->isEnabled());
                if (PaneQuickSearchRoute(redirect, false, alt, view->IsSearching(), text, true) == PaneTypedKeyRoute::CommandLine)
                {
                    EditLine();
                    if (commandLine_)
                        commandLine_->Insert(text);
                }
                else
                    view->SearchText(text);
                return true;
            };
            view->setAccessibleName(QString::fromStdWString(NewTabButtonLabel(Text(IDS_TREE_TOGGLE))));
            view->panelKey = [this](QKeyEvent* key) { return PanelKey(key); };
            view->startDrag = [this, panel](const std::wstring& folder, Qt::MouseButton button) { StartDrag(panel, button, folder); };
            view->dragOver = [this, panel](QDropEvent* event, const std::wstring& folder, bool drop) { PanelDragOver(panel, event, -1, drop, &folder); };
            view->contextMenu = [this, panel](const QPoint& global) {
                if (!SwitchingTabs() && !build_ && !modalRename_)
                    TreeContextMenu(panel, global);
            };
            view->dragEnded = [this] { QTimer::singleShot(0, this, [this] { ResumeTreeFollows(); }); };
            view->validationContext = [this, panel, owner, view] {
                tree::TreeSelectionValidation::Context context;
                const auto& active = owner->TabStrip()->tabs.ActiveTab();
                context.Visible = active.Role == TabRole::Tree && view->Shows(active) && view->isVisible() && !TreeFollowHeld() && !pending_[panel].active;
                const auto endpoint = Endpoint(panel, active);
                if (const auto* state = tabLinks_.Find(endpoint))
                {
                    context.NewerDemand = state->Desired.has_value();
                    context.Generation = state->Generation;
                }
                if (const auto* link = tabLinks_.LinkFor(endpoint))
                {
                    context.Link = link->Key;
                    context.Lifetime = link->Lifetime;
                    context.Sequence = link->Sequence;
                }
                return context;
            };
            view->held = [this] { return modalRename_ || QApplication::activeModalWidget() != nullptr; };
            view->validationError = [owner](const std::wstring& reason) { owner->StatusLine()->SetText(reason, true); };
            view->selected = [this, panel](const auto& path, const auto& intent) { FollowTree(panel, path, intent); };
            view->error = [this](DWORD code) { ShowError(IDS_ERRORCHANGINGDIR, QtPlatformErrorText(code)); };
            view->activated = [this, panel] { FocusPanel(panel == 0); };
            view->toggle = [this, panel] { ToggleFolderTree(panel); };
            view->Open(tab, configPanels_.hideHiddenSystem);
        }
        view->SetSort({date ? tree::SortKey::Modified : tree::SortKey::Name, descending});
        if (ActivePanel() == panel)
            view->setFocus(Qt::OtherFocusReason);
    }

    bool QtMainClient::TreeActive() const
    {
        const auto* panel = LeftActive() ? left_ : right_;
        return panel->TabStrip()->tabs.ActiveTab().Role == TabRole::Tree;
    }

    std::wstring QtMainClient::TreeActionFolder()
    {
        auto* pane = (LeftActive() ? left_ : right_)->TreePane();
        return TreeActive() && pane != nullptr ? pane->ActionPath(true) : std::wstring();
    }

    std::wstring QtMainClient::TreeFolderPath() const
    {
        auto* pane = (LeftActive() ? left_ : right_)->TreePane();
        return pane != nullptr ? pane->ActionPath(false) : std::wstring();
    }

    bool QtMainClient::IsTreeFolderCommand(unsigned id)
    {
        return id == CM_CLIPCOPY || id == CM_CLIPCUT || id == CM_CLIPCOPYNAME || id == CM_CLIPCOPYFULLNAME || id == CM_CLIPCOPYFULLPATH ||
               id == CM_CLIPCOPYUNCNAME || id == CM_OPEN_IN_OTHER_PANEL || id == CM_OPEN_IN_OTHER_PANEL_ACT ||
               id == CM_COPYFILES || id == CM_MOVEFILES || id == CM_CREATEDIR || id == CM_RENAMEFILE ||
               id == CM_CHANGEATTR || id == CM_DELETEFILES || id == CM_CHANGECASE || id == CM_CONVERTFILES || id == CM_PACK ||
               id == CM_EMAILFILES || id == CM_FILELIST || id == CM_OCCUPIEDSPACE || id == CM_PROPERTIES ||
               id == CM_COMPRESS || id == CM_UNCOMPRESS || id == CM_ENCRYPT || id == CM_DECRYPT || id == CM_CONTEXTMENU ||
               id == CM_AFOCUSSHORTCUT ||
               (id == CM_SEC_PERMISSIONS && CurrentPlatformCapabilities().supportsNtfsPermissions);
    }

    bool QtMainClient::TreePathCommand(unsigned id)
    {
        return !RequiresPanelItems(id) && !UnsupportedTreeSortCommand(id) && !PanelSubjectCommand(id) && id != CM_COMPAREDIRS;
    }

    bool QtMainClient::TreeAllowsCommand(unsigned id) const
    {
        if (!TreeActive() && !LinkedListingUnavailable(ActivePanel()))
            return true;
        if (LinkedListingUnavailable(ActivePanel()) && (id == CM_ACTIVEREFRESH || id == CM_LEFTREFRESH || id == CM_RIGHTREFRESH))
            return true;
        if (TreeActive() && (IsTreeFolderCommand(id) || id == CM_OPEN || id == CM_PANEL_ENTER))
            return true;
        if (id >= CML_LEFT && id <= CML_LAST)
            return true;
        return (id >= CM_TAB_NEW && id <= CM_TAB_SYNC_RETURN) ||
               (id >= CM_HELP_CONTENTS && id <= CM_HELP_CHECKNEWVERSION) ||
               id == CM_REPORTBUG || id == CM_HELP_SUPPORT || id == CM_TASKLIST || id == CM_FORUM ||
               id == CM_MENU || id == CM_COMMAND_PALETTE || id == CM_EXIT || id == CM_SAVECONFIG || id == CM_CONFIGURATION || id == CM_SWAPPANELS ||
               (id >= CM_PANEL_DRIVE_FIRST && id <= CM_PANEL_NETWORK) ||
               (id >= CM_COMMAND_INSERT_NAME && id <= CM_COMMAND_INSERT_ACTIVE_SHORT_PATH) ||
               (id >= CM_PANEL_SEARCH_FINISH && id <= CM_PANEL_TREE_COLLAPSE) ||
               (id >= CM_HOTPATH_GO_FIRST && id <= CM_HOTPATH_SET_FREE) ||
               id == CM_EDITLINE || id == CM_TOGGLEHIDDENFILES || id == CM_HELP_CONTEXT || id == CM_OPENHOTPATHS ||
               id == CM_ACTIVEZOOMPANEL || id == CM_FULLSCREEN || id == CM_MINIMIZE || id == CM_SWAPPANELS ||
               id == CM_DEFAULT_SHELL || id == CM_WT_REFRESH_PROFILES ||
               (TreeActive() ? TreePathCommand(id) : !RequiresReadableListing(id));
    }

    std::optional<QtMainClient::TreeSubject> QtMainClient::TreeActionSubject(int side, unsigned command)
    {
        auto* panel = side ? right_ : left_;
        auto* view = panel->TreePane();
        if (!view || !view->Shows(panel->TabStrip()->tabs.ActiveTab()) || TreeFollowHeld())
            return {};
        const auto path = view->ActionPath(true);
        if (path.empty())
            return {};
        auto subject = tree::DescribeFolderSubject(path);
        if (subject.root && !RootSubjectCommandAllowed(command))
        {
            ShowError(IDS_INFOTITLE, Text(IDS_TREE_ROOTOP));
            return {};
        }
        FileInfo info;
        const auto result = QtPlatformFileSystem().GetFileInfo(path.c_str(), info);
        if (!result.success || !(info.attributes & FILE_ATTRIBUTE_DIRECTORY))
        {
            ShowError(IDS_ERRORCHANGINGDIR, QtPlatformErrorText(result.success ? ERROR_DIRECTORY : result.errorCode));
            return {};
        }
        TreeSubject value{std::move(subject), Endpoint(side, panel->TabStrip()->tabs.ActiveTab()), view->ActionCursor(), std::move(info), {}, {}};
        if (command == CM_RENAMEFILE || command == CM_CREATEDIR || command == CM_DELETEFILES || command == CM_CHANGEATTR)
        {
            const auto read = QtOpenDirectoryIdentity(path, value.directoryHandle, value.identity);
            if (!read.success)
            {
                ShowError(IDS_ERRORTITLE, QtPlatformErrorText(read.errorCode));
                return {};
            }
        }
        return value;
    }

    bool QtMainClient::TreeSubjectCurrent(int side, const TreeSubject& subject) const
    {
        const auto* panel = side ? right_ : left_;
        const auto& active = panel->TabStrip()->tabs.ActiveTab();
        const auto* view = panel->TreePane();
        if (active.Role != TabRole::Tree || Endpoint(side, active) != subject.endpoint || !view || !view->Shows(active) ||
            view->ActionCursor() != subject.cursor || view->CursorPath() != subject.path)
            return false;
        if (!subject.directoryHandle) return true;
        std::shared_ptr<void> handle;
        HandleInformation now;
        return QtOpenDirectoryIdentity(subject.path, handle, now).success && now.fileIndex == subject.identity.fileIndex &&
               now.volumeSerialNumber == subject.identity.volumeSerialNumber &&
               (now.attributes & FILE_ATTRIBUTE_REPARSE_POINT) == (subject.identity.attributes & FILE_ATTRIBUTE_REPARSE_POINT);
    }

    std::optional<QtMainClient::OperationItems> QtMainClient::TreeItem(int side, unsigned command, bool& inTree)
    {
        inTree = (side ? right_ : left_)->TabStrip()->tabs.ActiveTab().Role == TabRole::Tree;
        return inTree ? CaptureOperationItems(side, command) : std::nullopt;
    }

    std::optional<QtMainClient::OperationItems> QtMainClient::CaptureOperationItems(int side, unsigned command)
    {
        OperationItems items;
        auto* panel = side ? right_ : left_;
        if (LinkedListingUnavailable(side))
            return {};
        if (panel->TabStrip()->tabs.ActiveTab().Role == TabRole::Tree)
        {
            items.tree = TreeActionSubject(side, command);
            if (!items.tree || items.tree->root)
                return {};
            items.parent = items.tree->parent;
            items.names.push_back(items.tree->name);
            items.isFolder.push_back(true);
            items.dirs = 1;
            items.attributes = items.tree->info.attributes;
            items.lastWrite = items.tree->info.lastWriteTime;
            return items;
        }
        items.parent = livePaths_[side];
        StoreOldSelection(side);
        auto* box = panel->ItemsBox();
        const auto& model = box->Model();
        auto add = [&](int index) {
            const auto& row = model.Row(index);
            if (items.names.empty())
            {
                items.attributes = row.attributes;
                items.lastWrite = row.lastWrite;
            }
            else
                items.differing |= items.attributes ^ row.attributes;
            (row.kind == PaneRowKind::File ? items.files : items.dirs)++;
            items.names.push_back(row.name);
            items.isFolder.push_back(row.kind != PaneRowKind::File);
        };
        for (int i = 0; i < model.RowCount(); ++i)
            if (box->Selected(i) && model.Row(i).kind != PaneRowKind::UpDir)
                add(i);
        if (items.names.empty())
        {
            const int caret = box->Caret();
            if (caret < 0 || caret >= model.RowCount() || model.Row(caret).kind == PaneRowKind::UpDir)
                return {};
            add(caret);
            items.temporary = caret;
            box->SetRowSelected(caret, true);
        }
        return items;
    }

    void QtMainClient::ReconcileTreeEdit(int side, const tree::FolderSubject& subject, const std::wstring& newPath, std::optional<PanelEndpoint> creation)
    {
        const bool created = creation.has_value();
        for (int panel = 0; panel < 2; ++panel)
        {
            auto* owner = panel ? right_ : left_;
            auto& set = owner->TabStrip()->tabs;
            auto* view = owner->TreePane();
            if (view && view->Shows(set.ActiveTab()))
                view->Capture(set.ActiveTab());
            for (size_t i = 0; i < set.Count(); ++i)
            {
                auto& tab = set.At(i);
                if (tab.Role != TabRole::Tree) continue;
                const auto before = Location(tab);
                const bool creator = created && side == panel && Endpoint(panel, tab) == *creation && tab.Primary == subject.path;
                const auto relocated = created ? (creator && spec_.tabPreferences.selectNewFolder ? newPath : tab.Primary) :
                                                 tree::RelocatedPath(tab.Primary, subject.path, newPath);
                const auto id = Endpoint(panel, tab);
                const auto* state = tabLinks_.Find(id);
                const bool pending = state && state->Desired;
                const bool changed = before.Primary != relocated;
                if (changed && pending)
                {
                    if (state->Accepted.Kind != LocationKind::Disk ||
                        (state->Accepted.Primary != before.Primary && !(i == set.Active() && view && view->SameFolder(state->Accepted.Primary, before.Primary))) ||
                        !tabLinks_.RebaseAccepted(id, state->Accepted, {LocationKind::Disk, relocated, {}}))
                    {
                        owner->StatusLine()->SetText(before.Primary + L": " + Text(IDS_TREE_UNAVAILABLE), true);
                        continue;
                    }
                }
                if (!created)
                {
                    for (auto& path : tab.ExpandedFolders) path = tree::RelocatedPath(path, subject.path, newPath);
                    tab.TreeTopFolder = tree::RelocatedPath(tab.TreeTopFolder, subject.path, newPath);
                }
                tab.Primary = relocated;
                if (i != set.Active() || !view || !view->Shows(tab))
                {
                    if (changed && state && !pending)
                        CommitLinkedLocation(panel, tab.Id);
                    continue;
                }
                if (changed)
                {
                    view->Open(tab, configPanels_.hideHiddenSystem);
                    PresentTree(panel);
                    if (!pending || creator)
                        FollowTree(panel, tab.Primary, view->validationContext());
                }
                else
                {
                    if (creator)
                    {
                        view->RevealFolder(newPath);
                        view->RevealFolder(tab.Primary);
                    }
                    view->FolderChanged(created ? tree::Parent(newPath) : subject.parent);
                }
            }
            owner->RefreshTabStrip(alwaysShowTabs_);
        }
    }

    bool QtMainClient::LinkedListingUnavailable(int side) const
    {
        const auto& active = (side ? right_ : left_)->TabStrip()->tabs.ActiveTab();
        const auto* state = active.PairKey ? tabLinks_.Find(Endpoint(side, active)) : nullptr;
        return state && state->HasFailedListing();
    }

    void QtMainClient::RefreshLinkedAvailability(int side)
    {
        auto* panel = side ? right_ : left_;
        const auto& tab = panel->TabStrip()->tabs.ActiveTab();
        const auto endpoint = Endpoint(side, tab);
        const auto* state = tab.PairKey ? tabLinks_.Find(endpoint) : nullptr;
        const auto* link = tabLinks_.LinkFor(endpoint);
        if (state && link && state->HasFailedListing())
        {
            TabRecord desired;
            desired.Primary = state->Desired->Primary;
            auto reason = state->ReadError ? QtPlatformErrorText(state->ReadError) :
                Text(state->Failure == SynchronizationFailure::NoMemory ? IDS_TREE_LOWMEM :
                     state->Failure == SynchronizationFailure::Rejected ? IDS_SYNC_REASON_REJECTED : IDS_SYNC_REASON_UNAVAILABLE);
            if (state->State == SynchronizationState::Following)
                reason = PaneFormatOne(Text(IDS_TREE_LOADING), desired.Primary);
            while (!reason.empty() && (reason.back() == L'\r' || reason.back() == L'\n'))
                reason.pop_back();
            const SynchronizationRequest frame{endpoint, link->Key, link->Lifetime, link->Sequence, state->Generation, *state->Desired};
            QtSyncErrorText text{PaneFormatOne(Text(IDS_SYNC_FAILED_HEADING), DisplayTitle(desired)), desired.Primary, reason,
                                 Text(IDS_TREE_RETRY), PaneFormatOne(Text(IDS_SYNC_RETURN_FOLDER), DisplayTitle(tab)),
                                 Text(IDS_SYNC_RETURN), PaneFormatOne(Text(IDS_SYNC_RETURN_FOLDER), state->Accepted.Primary)};
            const bool focus = ActivePanel() == side && window()->isActiveWindow() && !editMode_ && !TreeFollowHeld() &&
                               (!panel->SyncErrorPane() || panel->SyncErrorPane()->isHidden());
            auto* pane = panel->ShowSyncError();
            pane->activated = [this, side] { if (ActivePanel() != side) FocusPanel(side == 0); };
            pane->recover = [this, side, panel, frame](bool retry) {
                auto act = [this, side, panel, frame, retry] {
                    if (tabLinks_.Current(frame) && Endpoint(side, panel->TabStrip()->tabs.ActiveTab()) == frame.Receiver)
                        TabCommand(side, retry ? CM_TAB_SYNC_RETRY : CM_TAB_SYNC_RETURN, frame.Receiver.Tab);
                };
                if (!WaitForRead(side, act))
                    act();
            };
            pane->Present(std::move(text), TabCommandEnabled(side, CM_TAB_SYNC_RETRY, panel->TabStrip()->tabs.Active()));
            ShowLinePath(side);
            panel->StatusLine()->SetText(reason, true);
            if (focus)
                pane->FocusAction();
        }
        else if (auto* pane = panel->SyncErrorPane(); pane && !pane->isHidden())
        {
            const bool focus = pane->isAncestorOf(QApplication::focusWidget());
            panel->HideSyncError();
            ShowLinePath(side);
            if (focus && ActivePanel() == side && window()->isActiveWindow())
                Activated();
        }
        left_->TabStrip()->Refresh();
        right_->TabStrip()->Refresh();
    }

    bool QtMainClient::TreeDragProtected() const
    {
        return dragSource_ >= 0 || (left_->TreePane() && left_->TreePane()->TrackingDrop()) ||
               (right_->TreePane() && right_->TreePane()->TrackingDrop());
    }

    bool QtMainClient::TreeFollowHeld() const
    {
        return TreeDragProtected() || modalRename_ || count_ || build_ || ConnectingShare() || undoInProgress_ || closingTabs_[0] || closingTabs_[1] ||
               failureBox_[0] || failureBox_[1] || QApplication::activeModalWidget();
    }

    void QtMainClient::ResumeTreeFollows()
    {
        if (TreeFollowHeld())
            return;
        for (auto& pending : deferredTreeFollow_)
            if (pending)
            {
                auto follow = std::move(pending);
                pending = {};
                follow();
            }
        ApplyLinkedLocation(0);
        ApplyLinkedLocation(1);
    }

    void QtMainClient::ReconcileTabLinks()
    {
        std::vector<PanelEndpoint> endpoints;
        PanelTabPairs pairs(left_->TabStrip()->tabs, right_->TabStrip()->tabs);
        for (int side = 0; side < 2; ++side)
            for (const auto& tab : pairs.Panel(side).Records())
                if (tab.PairKey)
                {
                    const auto id = Endpoint(side, tab);
                    endpoints.push_back(id);
                    if (const auto* link = tabLinks_.LinkFor(id); link && link->Key != tab.PairKey)
                        tabLinks_.Disconnect(id);
                    if (tabLinks_.Register(id, tab.Role == TabRole::Tree ? PanelPresentation::Tree : PanelPresentation::Files,
                                           Location(tab)) != PanelSynchronization::Result::Ok)
                    {
                        qWarning("Could not register a tab synchronization endpoint");
                        continue;
                    }
                    tabLinks_.SetVisible(id, pairs.Panel(side).ActiveTab().Id == tab.Id);
                }
        for (auto id : linkedEndpoints_)
            if (std::find(endpoints.begin(), endpoints.end(), id) == endpoints.end())
                tabLinks_.Remove(id);
        linkedEndpoints_ = std::move(endpoints);
        for (size_t i = 0; i < pairs.Panel(0).Count(); ++i)
        {
            const auto& left = pairs.Panel(0).At(i);
            if (!left.PairKey || tabLinks_.LinkFor(Endpoint(0, left)))
                continue;
            const auto* right = pairs.Resolve(pairs.Mate(pairs.Handle(0, i)));
            if (!right)
                continue;
            if (tabLinks_.Connect(Endpoint(0, left), Endpoint(1, *right), LinkTime(), left.SyncMarker, left.PairKey, false)
                != PanelSynchronization::Result::Ok)
            {
                qWarning("Could not restore a tab synchronization relationship");
                continue;
            }
            for (const auto side : {0, 1})
            {
                const auto& tab = side ? *right : left;
                if (tab.PendingLocation)
                {
                    const auto& peer = side ? left : *right;
                    const auto ep = Endpoint(side, tab);
                    tabLinks_.RestoreDesired(ep, *tab.PendingLocation, LinkTime(), CanFollow(tab, *tab.PendingLocation));
                    if (!CoherentRestoredDemand(Location(tab), *tab.PendingLocation, Location(peer), peer.PendingLocation))
                    {
                        const auto* link = tabLinks_.LinkFor(ep);
                        const auto* state = tabLinks_.Find(ep);
                        tabLinks_.Fail({ep, link->Key, link->Lifetime, link->Sequence, state->Generation, *tab.PendingLocation},
                                       SynchronizationFailure::ConflictingRestore);
                    }
                }
            }
        }
    }

    void QtMainClient::CommitLinkedLocation(int side, uint32_t tabId)
    {
        ReconcileTabLinks();
        auto& set = (side ? right_ : left_)->TabStrip()->tabs;
        const auto at = tabId ? set.IndexOf(tabId) : set.Active();
        if (at == PanelTabSet::npos) return;
        auto& tab = set.At(at);
        const auto id = Endpoint(side, tab);
        const auto mate = tabLinks_.Partner(id);
        if (!mate)
            return;
        auto& other = (side ? left_ : right_)->TabStrip()->tabs;
        const auto index = other.IndexOf(mate->Tab);
        if (index == PanelTabSet::npos || other.At(index).Lifetime != mate->Incarnation)
            return;
        auto& peer = other.At(index);
        const bool compatible = CanFollow(peer, Location(tab));
        if (tabLinks_.Committed(id, Location(tab), LinkTime(), compatible))
        {
            tab.PendingLocation.reset();
            peer.PendingLocation = tabLinks_.Find(*mate)->Desired;
            RefreshLinkedAvailability(side);
            RefreshLinkedAvailability(1 - side);
            if (peer.PendingLocation && index == other.Active() && compatible)
                QTimer::singleShot(0, this, [this, side] { ApplyLinkedLocation(1 - side); });
        }
    }

    bool QtMainClient::CurrentLinkRequest(int side, const SynchronizationRequest& request) const
    {
        const auto* panel = side ? right_ : left_;
        return tabLinks_.Current(request) && Endpoint(side, panel->TabStrip()->tabs.ActiveTab()) == request.Receiver &&
               !TreeFollowHeld();
    }

    void QtMainClient::ApplyLinkedLocation(int side, bool activating)
    {
        auto* panel = side ? right_ : left_;
        auto& tab = panel->TabStrip()->tabs.ActiveTab();
        if (!tab.PendingLocation || !tab.PairKey || startupTab_[side] || TreeFollowHeld() || pending_[side].active || TabBusy(side))
            return;
        const auto id = Endpoint(side, tab);
        const auto request = tabLinks_.Due(id, LinkTime());
        if (!request || !CanFollow(tab, request->Location))
            return;
        const auto retry = std::exchange(interactiveRetry_[side], {});
        const bool interactive = retry && retry->Receiver == id && tabLinks_.Current(*retry) && retry->Generation == request->Generation;
        if (tab.Role != TabRole::Tree && (request->Location.Kind != LocationKind::Disk || archive_[side] || pluginFs_[side]) && !interactive)
        {
            tabLinks_.Fail(*request, SynchronizationFailure::InteractionRequired);
            RefreshLinkedAvailability(side);
            panel->TabStrip()->Refresh();
            return;
        }
        if (activating)
            activationDemand_[side] = request;
        const auto& entry = activationDemand_[side];
        activating = entry && entry->Receiver == id && tabLinks_.Current(*entry);
        auto apply = [this, panel, side, request = *request, activating](DWORD code, std::shared_ptr<const QtPaneGeneration> listing = {}) {
            if (!CurrentLinkRequest(side, request) || pending_[side].active)
                return;
            if (code)
            {
                tabLinks_.Fail(request, code == ERROR_NOT_ENOUGH_MEMORY ? SynchronizationFailure::NoMemory : SynchronizationFailure::Unavailable,
                               activating ? 0 : code);
                RefreshLinkedAvailability(side);
                if (!LinkedListingUnavailable(side))
                    ShowError(IDS_ERRORCHANGINGDIR, QtPlatformErrorText(code));
                return;
            }
            PathChange change;
            change.preparedListing = std::move(listing);
            change.linkRequest = request;
            const auto& location = request.Location;
            const auto path = location.Kind == LocationKind::Archive
                                  ? ArchiveLocationPath(location.Primary, location.Secondary, PathSeparator(NativePathFlavor()))
                                  : location.Primary;
            change.tabDestination = path;
            change.rejectTabPath = [this, side, request, activating](DWORD code) {
                if (tabLinks_.Fail(request, SynchronizationFailure::Unavailable, activating ? 0 : code))
                {
                    RefreshLinkedAvailability(side);
                    if (!LinkedListingUnavailable(side))
                        ShowError(IDS_ERRORCHANGINGDIR, QtPlatformErrorText(code));
                }
            };
            change.finishTab = [this, panel, side, request](bool ok) {
                auto& current = panel->TabStrip()->tabs.ActiveTab();
                if (Endpoint(side, current) != request.Receiver || !tabLinks_.Current(request))
                    return;
                const PanelLocation actual = archive_[side] ? PanelLocation{LocationKind::Archive, archive_[side]->file, archive_[side]->inner}
                                                           : PanelLocation{LocationKind::Disk, livePaths_[side], {}};
                if (ok && SameNavigationLocation(actual, request.Location) && tabLinks_.Acknowledge(request))
                {
                    current.PendingLocation.reset();
                    current.Kind = actual.Kind;
                    current.Primary = actual.Primary;
                    current.Secondary = actual.Secondary;
                    if (panel->TreePane() && panel->TreePane()->Shows(current))
                        panel->TreePane()->RevealFolder(current.Primary);
                    panel->RefreshTabStrip(alwaysShowTabs_);
                }
                else
                    tabLinks_.Fail(request, SynchronizationFailure::Unavailable);
                RefreshLinkedAvailability(side);
            };
            ChangePath(side, path, change);
        };
        if (request->Location.Kind == LocationKind::Archive)
            apply(ERROR_SUCCESS);
        else if (tab.Role == TabRole::Tree && panel->TreePane() && panel->TreePane()->Shows(tab))
            panel->TreePane()->ValidateFolder(request->Location.Primary, std::move(apply));
        else
        {
            if (reading_[side].active || !listers_[side])
                return;
            const auto& active = linkedReads_[side];
            if (active && active->request.Receiver == id && active->revision == listers_[side]->Latest() && tabLinks_.Current(active->request))
                return;
            const auto revision = listers_[side]->Request(request->Location.Primary,
                [this, side, apply = std::move(apply)](std::shared_ptr<const QtPaneGeneration> rows) {
                    linkedReads_[side].reset();
                    if (rows->rows.status != DiskListingStatus::Complete)
                        apply(rows->rows.osError ? rows->rows.osError : ERROR_CANCELLED);
                    else
                        apply(ERROR_SUCCESS, std::move(rows));
                }, !QtPlatformPathsEqual(livePaths_[side], request->Location.Primary));
            linkedReads_[side] = LinkedRead{*request, revision};
        }
    }

    void QtMainClient::FollowTree(int panel, const std::wstring& folder, tree::TreeSelectionValidation::Context intent)
    {
        auto* owner = panel ? right_ : left_;
        PanelTabPairs pairs(left_->TabStrip()->tabs, right_->TabStrip()->tabs);
        const auto treeTab = pairs.Handle(panel, owner->TabStrip()->tabs.Active());
        if (owner->TabStrip()->tabs.ActiveTab().Role != TabRole::Tree)
            return;
        auto currentIntent = [owner, treeTab, intent, folder] {
            const auto& active = owner->TabStrip()->tabs.ActiveTab();
            auto* pane = owner->TreePane();
            if (active.Id != treeTab.Id || active.Lifetime != treeTab.Lifetime || !pane || !pane->Shows(active) || pane->CursorPath() != folder)
                return false;
            auto now = pane->validationContext();
            now.Visible = intent.Visible;
            return now == intent;
        };
        if (!currentIntent())
            return;
        auto retry = [this, panel, treeTab, folder, intent] {
            auto* pane = panel ? right_ : left_;
            const auto& active = pane->TabStrip()->tabs.ActiveTab();
            if (active.Id == treeTab.Id && active.Lifetime == treeTab.Lifetime && pane->TreePane() &&
                pane->TreePane()->Shows(active) && pane->TreePane()->CursorPath() == folder)
                FollowTree(panel, folder, intent);
        };
        if (TreeFollowHeld())
        {
            deferredTreeFollow_[panel] = std::move(retry);
            return;
        }
        if (WaitForRead(panel, retry))
            return;
        PathChange move;
        move.tabDestination = folder;
        move.noHistory = true;
        move.rejectTabPath = [this](DWORD code) { ShowError(IDS_ERRORCHANGINGDIR, QtPlatformErrorText(code)); };
        move.finishTab = [this, panel, owner, folder, currentIntent](bool ok) {
            auto& current = owner->TabStrip()->tabs.ActiveTab();
            if (!ok || !currentIntent())
                return;
            current.Primary = livePaths_[panel];
            owner->RefreshTabStrip(alwaysShowTabs_);
            if (current.Primary == folder)
                CommitLinkedLocation(panel);
        };
        ChangePath(panel, folder, move);
    }

    bool QtMainClient::TreeShown(int panel) const
    {
        const auto* owner = panel ? right_ : left_;
        const auto* view = owner->TreePane();
        return IsTreePanel(panel) && view != nullptr && view->Shows(owner->TabStrip()->tabs.ActiveTab());
    }

    bool QtMainClient::TreeChangePath(int panel, const std::wstring& asked, const PathChange& change)
    {
        if (change.tabDestination || change.linkRequest || change.pairingDestination || change.isRefresh || change.swapped ||
            change.internalMove || !TreeShown(panel))
            return false;
        std::wstring fsName;
        if (ChangeDirIsPluginPath(asked, &fsName))
        {
            OpenOrdinaryTab(panel, {tabs::LocationKind::PluginFS, fsName, asked.substr(asked.find(L':') + 1)});
            return true;
        }
        const auto isFolder = [](const std::wstring& path, FileResult* result = nullptr) {
            FileInfo info;
            const FileResult read = QtPlatformFileSystem().GetFileInfo(path.c_str(), info);
            if (result != nullptr)
                *result = read;
            return read.success && (info.attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        };
        FileResult read;
        std::wstring path = asked;
        bool folder = isFolder(path, &read);
        if (!folder && archiverHost_)
            if (const auto split = SplitArchive(path))
            {
                OpenOrdinaryTab(panel, {tabs::LocationKind::Archive, split->archive, split->inner});
                return true;
            }
        if (!tree::IsLocalTreeLocation(path))
        {
            OpenOrdinaryTab(panel, {tabs::LocationKind::Disk, path, {}});
            return true;
        }
        while (!folder && change.silentCut && read.success == false && PathErrorCutsToParent(read.errorCode))
        {
            const auto up = tree::Parent(path);
            if (up.empty() || up == path)
                break;
            path = up;
            folder = isFolder(path, &read);
        }
        if (!folder)
        {
            if (!change.silentCut)
                ShowError(IDS_ERRORCHANGINGDIR, QtPlatformErrorText(read.success ? ERROR_DIRECTORY : read.errorCode));
            return true;
        }
        path = tree::Normalize(path);
        CancelPanelsUI();
        (panel ? right_ : left_)->TreePane()->EndTyping();
        (panel ? right_ : left_)->TreePane()->ValidateFolder(path, [this, panel, path, record = !change.fromHistory](DWORD code) {
            if (!TreeShown(panel))
                return;
            if (code != ERROR_SUCCESS)
            {
                (panel ? right_ : left_)->TreePane()->Refollow();
                ShowError(IDS_ERRORCHANGINGDIR, QtPlatformErrorText(code));
                return;
            }
            (panel ? right_ : left_)->TreePane()->NavigateTo(path);
            if (record)
            {
                auto entry = std::make_unique<PathHistoryEntry>();
                entry->path = path;
                history_[panel].Add(std::move(entry), [](const PathHistoryEntry& a, const PathHistoryEntry& b) {
                    return QtPlatformPathsEqual(a.path, b.path);
                });
                if (historyChanged_)
                    historyChanged_();
            }
        });
        return true;
    }

    void QtMainClient::OpenOrdinaryTab(int panel, const tabs::PanelLocation& where)
    {
        auto* owner = panel ? right_ : left_;
        if (SwitchingTabs())
            return;
        if (owner->TabStrip()->tabs.IsFull())
        {
            QtMessageBox::Start(Text(IDS_INFOTITLE), owner->TabStrip()->limitTip, QtSystemIcon::Asterisk, QtControls(), window());
            return;
        }
        CaptureTab(panel);
        auto next = owner->TabStrip()->tabs;
        TabRecord record;
        record.Kind = where.Kind;
        record.Primary = where.Primary;
        record.Secondary = where.Secondary;
        record.ViewTemplate = next.ActiveTab().ViewTemplate;
        const auto inserted = next.InsertAfterActive(std::move(record), spec_.tabPreferences.openAtEnd, PanelTabSet::InsertMode::New);
        if (inserted == PanelTabSet::npos)
            return;
        next.Activate(inserted);
        ActivateTab(panel, std::move(next));
    }

    void QtMainClient::SortTree(int panel, int sortType)
    {
        auto* owner = panel ? right_ : left_;
        auto& tab = owner->TabStrip()->tabs.ActiveTab();
        if (tab.Role != TabRole::Tree)
            return;
        tab.ReverseSort = tab.SortType == sortType ? !tab.ReverseSort : false;
        tab.SortType = sortType;
        PresentTree(panel);
        owner->TabStrip()->Refresh();
    }

    bool QtMainClient::TreeCommand(unsigned id)
    {
        int sortPanel = -1, sortType = stName;
        switch (id)
        {
        case CM_ACTIVENAME: sortPanel = ActivePanel(); break;
        case CM_LEFTNAME: sortPanel = 0; break;
        case CM_RIGHTNAME: sortPanel = 1; break;
        case CM_ACTIVETIME: sortPanel = ActivePanel(); sortType = stTime; break;
        case CM_LEFTTIME: sortPanel = 0; sortType = stTime; break;
        case CM_RIGHTTIME: sortPanel = 1; sortType = stTime; break;
        default: break;
        }
        if (sortPanel >= 0)
        {
            if (!TreeShown(sortPanel))
                return false;
            SortTree(sortPanel, sortType);
            return true;
        }
        int side = -1;
        switch (id)
        {
        case CM_LEFTEXT: case CM_LEFTSIZE: case CM_LEFTATTR: case CM_LPARENTDIR: case CM_LROOTDIR: case CM_LBACK:
        case CM_LFORWARD: case CM_LEFT_AS_OTHER:
            side = 0;
            break;
        case CM_RIGHTEXT: case CM_RIGHTSIZE: case CM_RIGHTATTR: case CM_RPARENTDIR: case CM_RROOTDIR: case CM_RBACK:
        case CM_RFORWARD: case CM_RIGHT_AS_OTHER:
            side = 1;
            break;
        default:
            break;
        }
        if (side >= 0 && TreeShown(side))
        {
            auto* pane = (side ? right_ : left_)->TreePane();
            if (UnsupportedTreeSortCommand(id))
                return true;
            if (id == CM_LPARENTDIR || id == CM_RPARENTDIR)
            {
                const auto parent = tree::Parent(pane->ActionPath());
                pane->EndTyping();
                if (!parent.empty())
                    TreeChangePath(side, parent, PathChange());
                return true;
            }
            pane->EndTyping();
            return false;
        }
        if (!TreeActive())
            return false;
        const int panel = ActivePanel();
        auto* view = (panel ? right_ : left_)->TreePane();
        if (view == nullptr)
            return false;
        switch (id)
        {
        case CM_OPEN:
        case CM_PANEL_ENTER:
        case CM_PANEL_TREE_EXPAND:
            view->ExpandOrEnter();
            return true;
        case CM_PANEL_TREE_COLLAPSE:
            view->CollapseOrParent();
            return true;
        case CM_CLIPPASTE:
            ClipboardPaste(panel, view->ActionPath(true));
            return true;
        case CM_CLIPPASTELINKS:
            PasteShortcut(panel, view->ActionPath(true));
            return true;
        case CM_ACTIVEPARENTDIR:
        {
            const auto parent = tree::Parent(view->ActionPath());
            view->EndTyping();
            if (!parent.empty())
                TreeChangePath(panel, parent, PathChange());
            return true;
        }
        case CM_ACTIVEROOTDIR:
        case CM_ACTIVEBACK:
        case CM_ACTIVEFORWARD:
        case CM_ACTIVE_CHANGEDIR:
        case CM_ACTIVE_AS_OTHER:
            view->EndTyping();
            return false;
        case CM_AFOCUSSHORTCUT:
        {
            const auto subject = TreeActionSubject(panel, id);
            if (!subject)
                return true;
            std::wstring target;
            const QtLinkTarget link = QtPlatformLinkTarget(subject->path, target);
            if (link == QtLinkTarget::Link || link == QtLinkTarget::Junction)
                ChangeDirTo(panel, target, false, target);
            else if (link == QtLinkTarget::MountPoint)
                ShowError(IDS_ERRORTITLE, PaneFormatOne(Text(IDS_DIRLINK_MOUNT_POINT), subject->path));
            return true;
        }
        default:
            return false;
        }
    }

    void QtMainClient::ToggleFolderTree(int panel, bool validated)
    {
        if (!listers_[0] || !listers_[1] || SwitchingTabs() || pending_[0].active || pending_[1].active ||
            failureBox_[0] || failureBox_[1])
            return;
        CaptureTab(0);
        CaptureTab(1);
        std::array<PanelTabSet, 2> staged{left_->TabStrip()->tabs, right_->TabStrip()->tabs};
        PanelTabPairs pairs(staged[0], staged[1]);
        const auto origin = pairs.Handle(panel, staged[panel].Active());
        const auto exit = pairs.PlanTreeExit(origin);
        if (exit)
        {
            const int side = exit.Tree.Panel;
            auto* owner = side ? right_ : left_;
            auto* opposite = side ? left_ : right_;
            if (auto* view = owner->TreePane(); view && view->Shows(*pairs.Resolve(exit.Tree)))
            {
                if (!validated)
                {
                    view->ValidateExit([this, panel, origin] {
                        const auto& active = (panel ? right_ : left_)->TabStrip()->tabs.ActiveTab();
                        if (active.Id == origin.Id && active.Lifetime == origin.Lifetime && !TreeFollowHeld())
                            ToggleFolderTree(panel, true);
                    });
                    return;
                }
                const auto cursor = view->CursorPath();
                if (cursor != livePaths_[side])
                {
                    PathChange visit;
                    visit.tabDestination = cursor;
                    visit.rejectTabPath = [this](DWORD code) { ShowError(IDS_ERRORCHANGINGDIR, QtPlatformErrorText(code)); };
                    visit.finishTab = [this, side, panel, cursor, treeTab = exit.Tree](bool listed) {
                        if (!listed || livePaths_[side] != cursor)
                            return;
                        auto* owner = side ? right_ : left_;
                        owner->TabStrip()->tabs.ActiveTab().Primary = cursor;
                        QTimer::singleShot(0, this, [this, owner, panel, cursor, treeTab] {
                            const auto& active = owner->TabStrip()->tabs.ActiveTab();
                            if (active.Id == treeTab.Id && active.Lifetime == treeTab.Lifetime && owner->TreePane() &&
                                owner->TreePane()->Shows(active) && owner->TreePane()->CursorPath() == cursor)
                                ToggleFolderTree(panel, true);
                        });
                    };
                    ChangePath(side, cursor, visit);
                    return;
                }
            }
            if (pairs.LeaveTree(exit.Tree) != PairResult::Ok)
            {
                ShowError(IDS_ERRORTITLE, Text(IDS_TREE_LOWMEM));
                return;
            }
            owner->TabStrip()->tabs = std::move(staged[side]);
            PresentTree(side);
            if (owner->TabStrip()->tabs.ActiveTab().Id == exit.Tree.Id)
            {
                ApplyTabSettings(side, owner->TabStrip()->tabs.ActiveTab());
                RefreshPanel(side);
            }
            owner->RefreshTabStrip(alwaysShowTabs_);
            auto& other = opposite->TabStrip()->tabs;
            other = std::move(staged[1 - side]);
            bool switchedOpposite = false;
            if (exit.CleanupCompanion)
            {
                auto next = other;
                const auto at = next.IndexOf(exit.Companion.Id);
                const auto back = next.IndexOf(exit.ReturnTab.Id);
                if (at != next.Active() || back != PanelTabSet::npos)
                {
                    if (at == next.Active())
                        next.Activate(back);
                    next.Close(at);
                    ActivateTab(1 - side, std::move(next));
                    switchedOpposite = true;
                }
            }
            if (!switchedOpposite && listers_[1 - side] && other.ActiveTab().Role == TabRole::Browser &&
                listers_[1 - side]->Options().filesOnly == other.ActiveTab().ShowFolders)
            {
                ApplyTabSettings(1 - side, other.ActiveTab());
                RefreshPanel(1 - side);
            }
            opposite->RefreshTabStrip(alwaysShowTabs_);
            return;
        }
        const auto& tab = staged[panel].ActiveTab();
        if (tab.Kind != LocationKind::Disk || !tree::IsLocalTreeLocation(tab.Primary))
        {
            ShowError(IDS_ERRORTITLE, Text(IDS_TREE_UNAVAILABLE));
            return;
        }
        const auto result = pairs.Convert(origin, nullptr, spec_.tabPreferences.showFoldersInCompanion);
        if (result != PairResult::Ok)
        {
            ShowError(IDS_ERRORTITLE, result == PairResult::Full ? (panel ? left_ : right_)->TabStrip()->limitTip
                                                               : Text(IDS_TREE_UNAVAILABLE));
            return;
        }
        ActivateTab(1 - panel, std::move(staged[1 - panel]), 0,
                    [this, panel, converted = std::move(staged[panel])]() mutable {
                        auto* owner = panel ? right_ : left_;
                        owner->TabStrip()->tabs = std::move(converted);
                        owner->RefreshTabStrip(alwaysShowTabs_);
                        PresentTree(panel);
                    });
    }

    void QtMainClient::ActivateTab(int panel, PanelTabSet next, uint32_t copyHistoryFrom, std::function<void()> committed,
                                   std::shared_ptr<const QtPaneGeneration> prepared, bool restoreActive)
    {
        auto* owner = panel == 0 ? left_ : right_;
        auto* strip = owner->TabStrip();
        const auto source = strip->tabs.ActiveTab();

        const auto target = next.ActiveTab();
        const auto ep = Endpoint(panel, target);
        const auto* state = tabLinks_.Find(ep);
        const auto* link = tabLinks_.LinkFor(ep);
        if (!prepared && (source.Id != target.Id || restoreActive) && target.Kind == LocationKind::Archive && target.PairKey && state && link &&
            state->State == SynchronizationState::Following && state->Desired && state->Desired->Kind == LocationKind::Disk)
        {
            const SynchronizationRequest demand{ep, link->Key, link->Lifetime, link->Sequence, state->Generation, *state->Desired};
            auto options = listers_[panel]->Options();
            options.filesOnly = !target.ShowFolders;
            options.sort.type = static_cast<CSortType>(target.SortType);
            options.sort.reverse = target.ReverseSort;
            options.filter.mask = PaneFilterMask({target.FilterEnabled, target.Filter});
            activationProbe_[panel] = listers_[panel]->Request(demand.Location.Primary,
                [this, panel, strip, source, demand, next = std::move(next), copyHistoryFrom, committed = std::move(committed), restoreActive]
                (std::shared_ptr<const QtPaneGeneration> rows) mutable {
                    activationProbe_[panel].reset();
                    if (Endpoint(panel, strip->tabs.ActiveTab()) != Endpoint(panel, source) || !tabLinks_.Current(demand))
                        return;
                    if (rows->rows.status != DiskListingStatus::Complete)
                    {
                        tabLinks_.Fail(demand, SynchronizationFailure::Unavailable);
                        rows.reset();
                    }
                    else
                    {
                        auto& restored = next.ActiveTab();
                        restored.Kind = LocationKind::Disk;
                        restored.Primary = demand.Location.Primary;
                        restored.Secondary.clear();
                    }
                    ActivateTab(panel, std::move(next), copyHistoryFrom, std::move(committed), std::move(rows), restoreActive);
                }, true, std::move(options));
            return;
        }
        auto commit = [this, owner, strip, panel, sourceId = source.Id, targetId = target.Id, next = std::move(next),
                       copyHistoryFrom, committed = std::move(committed)]() mutable
        {
            auto& parked = tabHistories_[panel];
            if (sourceId != targetId)
            {
                parked[sourceId] = std::move(history_[panel]);
                history_[panel] = PaneHistory<PathHistoryEntry>();
                if (auto it = parked.find(targetId); it != parked.end())
                {
                    history_[panel] = std::move(it->second);
                    parked.erase(it);
                }
                else if (auto fromIt = parked.find(copyHistoryFrom); fromIt != parked.end())
                {
                    auto& from = fromIt->second;
                    for (int i = 0; i < from.Count(); ++i)
                        history_[panel].Add(std::make_unique<PathHistoryEntry>(from.At(i)),
                                            [](const auto&, const auto&)
                                            { return false; });
                    history_[panel].SetForwardIndex(from.ForwardIndex());
                }
                topIndexMemory_[panel]->Clear();
                next.RecordCommittedActivation();
            }
            for (auto it = parked.begin(); it != parked.end();)
                it = next.IndexOf(it->first) == PanelTabSet::npos ? parked.erase(it) : std::next(it);
            PanelTabPairs live(left_->TabStrip()->tabs, right_->TabStrip()->tabs);
            bool unlinked = false;
            for (size_t i = 0; i < strip->tabs.Count(); ++i)
                if (strip->tabs.At(i).PairKey && next.IndexOf(strip->tabs.At(i).Id) == PanelTabSet::npos)
                {
                    live.Unlink(live.Handle(panel, i));
                    unlinked = true;
                }
            strip->tabs = std::move(next);
            if (unlinked)
            {
                (panel ? left_ : right_)->RefreshTabStrip(alwaysShowTabs_);
                PresentTree(1 - panel);
            }
            owner->RefreshTabStrip(alwaysShowTabs_);
            PresentTree(panel);
            if (committed)
                committed();
            if (strip->tabs.ActiveTab().PairKey || unlinked)
            {
                ReconcileTabLinks();
                auto& active = strip->tabs.ActiveTab();
                if (auto due = tabLinks_.Due(Endpoint(panel, active), LinkTime());
                    due && SameNavigationLocation(due->Location, Location(active)) && livePaths_[panel] == active.Primary)
                {
                    if (tabLinks_.Acknowledge(*due))
                        active.PendingLocation.reset();
                }
                else if (active.PendingLocation)
                    QTimer::singleShot(0, this, [this, panel] { ApplyLinkedLocation(panel, true); });
            }
            RefreshLinkedAvailability(panel);
            if (unlinked)
            {
                auto* otherPanel = panel ? left_ : right_;
                const auto& otherActive = otherPanel->TabStrip()->tabs.ActiveTab();
                const bool wasFailed = otherPanel->SyncErrorPane() && !otherPanel->SyncErrorPane()->isHidden();
                const bool foldersRestored = listers_[1 - panel] && otherActive.Role == TabRole::Browser &&
                    listers_[1 - panel]->Options().filesOnly == otherActive.ShowFolders;
                RefreshLinkedAvailability(1 - panel);
                if (foldersRestored)
                    ApplyTabSettings(1 - panel, otherActive);
                if (wasFailed || foldersRestored)
                    RefreshPanel(1 - panel);
            }
            if (historyChanged_)
                historyChanged_();
        };
        if (source.Id == target.Id && !restoreActive)
        {
            commit();
            return;
        }
        PathChange change;
        change.preparedListing = std::move(prepared);
        if (change.preparedListing && state && state->Desired && link)
        {
            const SynchronizationRequest demand{ep, link->Key, link->Lifetime, link->Sequence, state->Generation, *state->Desired};
            change.stillValid = [this, demand, strip, source, panel] {
                return tabLinks_.Current(demand) && Endpoint(panel, strip->tabs.ActiveTab()) == Endpoint(panel, source);
            };
        }
        change.top = target.TopIndex;
        change.focusName = target.FocusedName;
        change.prepareTab = [this, panel, target]
        { ApplyTabSettings(panel, target); };
        change.finishTab = [this, panel, source, commit = std::move(commit)](bool listed) mutable
        {
            if (listed)
                commit();
            else
                ApplyTabSettings(panel, source);
        };
        change.tabSelection = target.SelectedNames;
        const auto path = FullLocation(target, PathSeparator(NativePathFlavor()));
        change.tabDestination = path;
        ChangePath(panel, path, change);
    }

    void QtMainClient::SetShowTabs(bool show)
    {
        alwaysShowTabs_=show;
        left_->RefreshTabStrip(show);
        right_->RefreshTabStrip(show);
    }

    void QtMainClient::ApplyTabPreferences(const tabs::Preferences& prefs)
    {
        if(spec_.tabPreferences.showFoldersInCompanion!=prefs.showFoldersInCompanion)
        {
            tabs::PanelTabPairs pairs(left_->TabStrip()->tabs,right_->TabStrip()->tabs);
            const auto changed=pairs.SetTreeFilesShowFolders(prefs.showFoldersInCompanion);
            for(int i:{0,1}) if(changed[i] && listers_[i])
            {
                listers_[i]->SetFilesOnly(!prefs.showFoldersInCompanion);
                if(!LinkedListingUnavailable(i)) RefreshPanel(i);
            }
        }
        spec_.tabPreferences = prefs;
        for (auto* panel : {left_, right_})
            if (auto* view = panel->TreePane()) view->typingPolicy = prefs.typingFollow;
    }

    unsigned QtMainClient::TreeToggleLabel(int panel, size_t at) const
    {
        PanelTabPairs pairs(left_->TabStrip()->tabs, right_->TabStrip()->tabs);
        return pairs.PlanTreeExit(pairs.Handle(panel, at)) ? IDS_TREE_RETURN_FILES : IDS_TREE_TOGGLE;
    }

    bool QtMainClient::TabCommandEnabled(int panel, unsigned cmd, size_t at) const
    {
        auto* owner = panel == 0 ? left_ : right_;
        const auto& set = owner->TabStrip()->tabs;
        if (!listers_[panel] || failureBox_[panel] || at >= set.Count())
            return false;
        switch (cmd)
        {
        case CM_TAB_NEW:
        case CM_TAB_DUPLICATE:
        {
            const auto& tab = set.At(at);
            const auto* sync = tab.PairKey ? tabLinks_.Find(Endpoint(panel, tab)) : nullptr;
            return !(sync && sync->HasFailedListing()) && (cmd != CM_TAB_NEW || !LinkedListingUnavailable(panel)) &&
                   (cmd != CM_TAB_DUPLICATE || tab.Role != TabRole::OwnedFiles);
        }
        case CM_TAB_OPENFOCUSED:
        {
            const auto* box = owner->ItemsBox();
            if (set.At(at).Role == TabRole::Tree)
                return !set.IsFull() && at == set.Active() && owner->TreePane() != nullptr && !owner->TreePane()->ActionPath(false).empty();
            return !set.IsFull() && at == set.Active() && !pluginFs_[panel] && !archive_[panel] && box->Caret() >= 0 &&
                   box->Caret() < box->Model().RowCount() && box->Model().Row(box->Caret()).kind == PaneRowKind::Dir;
        }
        case CM_TAB_CLOSE:
            return set.Count() > 1 && !set.At(at).Locked;
        case CM_TAB_CLOSEOTHERS:
            return std::any_of(set.Records().begin(), set.Records().end(),
                               [&](const auto& tab)
                               { return tab.Id != set.At(at).Id && !tab.Locked; });
        case CM_TAB_REOPEN:
            return set.CanReopen() && !set.IsFull();
        case CM_TAB_NEXT:
        case CM_TAB_PREV:
            return set.Count() > 1;
        case CM_TAB_MOVELEFT:
            return at > 0;
        case CM_TAB_MOVERIGHT:
            return at + 1 < set.Count();
        case CM_TAB_TOGGLEBAR:
        case CM_TAB_LOCK:
        case CM_TAB_RENAME:
        case CM_TAB_COLOR:
            return true;
        case CM_TAB_SHOWFOLDERS:
            return set.At(at).Role == TabRole::Browser && set.At(at).Kind != LocationKind::Archive;
        case CM_TAB_TREE:
            return (set.At(at).Role == TabRole::Tree || set.At(at).TreeModeCompanion ||
                    (set.At(at).Kind == LocationKind::Disk && tree::IsLocalTreeLocation(set.At(at).Primary)));
        case CM_TAB_PARTNER:
        case CM_TAB_SYNC_MARKER:
        case CM_TAB_SYNC_STOP:
            return set.At(at).PairKey != 0;
        case CM_TAB_SYNCHRONIZE:
            return set.At(at).Kind != LocationKind::PluginFS;
        case CM_TAB_SYNC_RETRY:
        case CM_TAB_SYNC_RETURN:
        {
            const auto* state = tabLinks_.Find(Endpoint(panel, set.At(at)));
            return state && at == set.Active() && (cmd == CM_TAB_SYNC_RETURN ? state->HasFailedListing() :
                             state->Desired && (state->State == SynchronizationState::Unavailable ||
                             (state->State == SynchronizationState::Paused && state->Failure != SynchronizationFailure::Incompatible &&
                              state->Failure != SynchronizationFailure::ConflictingRestore)));
        }
        default:
            return false;
        }
    }

    void QtMainClient::TabCommand(int panel, unsigned cmd, uint32_t id)
    {
        if (TreeDragProtected())
            return;
        if (WaitForRead(panel, [this, panel, cmd, id]
                        { TabCommand(panel, cmd, id); }))
            return;
        auto* owner = panel == 0 ? left_ : right_;
        auto& set = owner->TabStrip()->tabs;
        const auto at = set.IndexOf(id);
        if (!TabCommandEnabled(panel, cmd, at))
            return;
        if (set.IsFull() && (cmd == CM_TAB_NEW || cmd == CM_TAB_DUPLICATE || cmd == CM_TAB_OPENFOCUSED))
        {
            QtMessageBox::Start(Text(IDS_INFOTITLE), owner->TabStrip()->limitTip, QtSystemIcon::Asterisk, QtControls(), window());
            return;
        }
        if (cmd == CM_TAB_TREE)
        {
            if (at != set.Active())
            {
                owner->TabStrip()->activate(id);
                if (set.ActiveTab().Id == id)
                    QTimer::singleShot(0, this, [this, panel, id] { TabCommand(panel, CM_TAB_TREE, id); });
                return;
            }
            ToggleFolderTree(panel);
            return;
        }
        if (cmd == CM_TAB_PARTNER)
        {
            PanelTabPairs pairs(left_->TabStrip()->tabs, right_->TabStrip()->tabs);
            const auto mate = pairs.Mate(pairs.Handle(panel, at));
            if (mate)
                (mate.Panel ? right_ : left_)->TabStrip()->activate(mate.Id);
            return;
        }
        if (cmd == CM_TAB_SYNCHRONIZE || cmd == CM_TAB_SYNC_MARKER)
        {
            auto* strip = owner->TabStrip();
            TabMenu(panel, id, strip->mapToGlobal(QPoint(0, strip->height())), false, cmd);
            return;
        }
        if (cmd == CM_TAB_SYNC_STOP || cmd == CM_TAB_SYNC_RETRY || cmd == CM_TAB_SYNC_RETURN)
        {
            ReconcileTabLinks();
            PanelTabPairs pairs(left_->TabStrip()->tabs, right_->TabStrip()->tabs);
            const auto source = Endpoint(panel, set.At(at));
            if (cmd == CM_TAB_SYNC_STOP)
            {
                pairs.Unlink(pairs.Handle(panel, at));
                ReconcileTabLinks();
                for (int side : {0, 1})
                {
                    auto* targetPanel = side ? right_ : left_;
                    const auto& activeTab = targetPanel->TabStrip()->tabs.ActiveTab();
                    targetPanel->RefreshTabStrip(alwaysShowTabs_);
                    RefreshLinkedAvailability(side);
                    PresentTree(side);
                    if (listers_[side] && activeTab.Role == TabRole::Browser &&
                        listers_[side]->Options().filesOnly == activeTab.ShowFolders)
                    {
                        ApplyTabSettings(side, activeTab);
                        RefreshPanel(side);
                    }
                }
            }
            else if (cmd == CM_TAB_SYNC_RETRY)
            {
                FocusPanel(panel == 0);
                if (ActivePanel() != panel || !tabLinks_.Retry(source, LinkTime()))
                    return;
                interactiveRetry_[panel] = tabLinks_.Due(source, LinkTime());
                RefreshLinkedAvailability(panel);
                ApplyLinkedLocation(panel);
            }
            else if (cmd == CM_TAB_SYNC_RETURN && tabLinks_.ReturnToAccepted(source, LinkTime()))
            {
                set.At(at).PendingLocation.reset();
                RefreshLinkedAvailability(panel);
                if (at == set.Active())
                    RefreshPanel(panel);
                const auto mate = pairs.Mate(pairs.Handle(panel, at));
                if (const auto partner = tabLinks_.Partner(source); partner && mate)
                    if (const auto* peer = tabLinks_.Find(*partner))
                        pairs.Panel(mate.Panel).At(pairs.Panel(mate.Panel).IndexOf(mate.Id)).PendingLocation = peer->Desired;
                ApplyLinkedLocation(1 - panel);
            }
            return;
        }
        CaptureTab(panel);
        auto next = set;
        switch (cmd)
        {
        case CM_TAB_SHOWFOLDERS:
        {
            auto& tab = set.At(at);
            tab.AdoptTreeCompanion();
            tab.ShowFolders = !tab.ShowFolders;
            if (at == set.Active())
            {
                listers_[panel]->SetFilesOnly(!tab.ShowFolders);
                RefreshPanel(panel);
            }
            return;
        }
        case CM_TAB_RENAME:
        {
            const auto* layout = spec_.catalog ? spec_.catalog->FindDialog(IDD_COPYMOVEDIALOG) : nullptr;
            if (!layout)
                return;
            auto automatic = set.At(at);
            automatic.Title.clear();
            auto* dialog = new QtDialogHost(*layout, QtControls(), window());
            dialog->setObjectName(QStringLiteral("tabRenameDialog"));
            dialog->SetHelpId(CM_TAB_RENAME);
            dialog->setWindowTitle(QString::fromStdWString(Text(IDS_TAB_RENAME_TITLE)));
            dialog->Control(IDS_SUBJECT)->SetText(Text(IDS_TAB_RENAME_PROMPT));
            auto* edit = dynamic_cast<QtDialogEdit*>(dialog->Control(IDE_PATH));
            if (!edit)
            {
                delete dialog;
                return;
            }
            edit->SetText(DisplayTitle(set.At(at)));
            dialog->Open([this, owner, dialog, edit, id, natural = DisplayTitle(automatic)](int answer)
                         {
                auto& tabs = owner->TabStrip()->tabs;
                const auto i = tabs.IndexOf(id);
                if (answer == 1 && i != PanelTabSet::npos)
                {
                    tabs.Rename(i, edit->Text());
                    if (tabs.At(i).Title == natural)
                        tabs.Rename(i, {});
                    owner->RefreshTabStrip(alwaysShowTabs_);
                }
                dialog->deleteLater(); });
            edit->SetEditSelection(0, -1);
            return;
        }
        case CM_TAB_COLOR:
        {
            const auto* layout = spec_.catalog ? spec_.catalog->FindDialog(IDD_TAB_COLOR) : nullptr;
            if (!layout)
                return;
            auto* dialog = new TabColorDialog(*layout, set.At(at), window());
            dialog->Open([this, owner, dialog, id](int answer)
                         {
                auto& tabs = owner->TabStrip()->tabs;
                if (answer == 1 && tabs.SetColor(tabs.IndexOf(id), dialog->Dark(), dialog->Chosen()))
                    owner->RefreshTabStrip(alwaysShowTabs_);
                dialog->deleteLater(); });
            return;
        }
        case CM_TAB_NEW:
        case CM_TAB_DUPLICATE:
        case CM_TAB_OPENFOCUSED:
        {
            const bool duplicate = cmd == CM_TAB_DUPLICATE;
            if (duplicate && at != set.Active())
                next.Activate(at);
            auto record = next.ActiveTab();
            if (!duplicate)
            {
                if (cmd == CM_TAB_NEW || cmd == CM_TAB_OPENFOCUSED)
                    record.ShowFolders = true;
                record.Title.clear();
                record.SelectedNames.clear();
                ClearColors(record);
            }
            if (cmd == CM_TAB_OPENFOCUSED && record.Role == TabRole::Tree)
            {
                record = TabRecord{};
                record.Primary = owner->TreePane()->ActionPath(true);
                record.ViewTemplate = next.ActiveTab().ViewTemplate;
            }
            else if (cmd == CM_TAB_OPENFOCUSED)
            {
                const auto* box = owner->ItemsBox();
                record.Primary = PathJoin(NativePathFlavor(), record.Primary, box->Model().Row(box->Caret()).name);
                record.FocusedName.clear();
                record.TopIndex = 0;
            }
            const auto inserted = next.InsertAfterActive(std::move(record), spec_.tabPreferences.openAtEnd,
                                                         duplicate ? PanelTabSet::InsertMode::Duplicate : PanelTabSet::InsertMode::New);
            if (inserted != PanelTabSet::npos)
            {
                next.Activate(inserted);
                ActivateTab(panel, std::move(next), duplicate ? id : 0);
            }
            return;
        }
        case CM_TAB_CLOSE:
            next.Close(at);
            break;
        case CM_TAB_CLOSEOTHERS:
            next.CloseOthers(at);
            break;
        case CM_TAB_REOPEN:
            next.Activate(next.ReopenClosed());
            break;
        case CM_TAB_NEXT:
            next.Activate(next.NextIndex());
            break;
        case CM_TAB_PREV:
            next.Activate(next.PrevIndex());
            break;
        case CM_TAB_MOVELEFT:
            next.Move(at, at - 1);
            break;
        case CM_TAB_MOVERIGHT:
            next.Move(at, at + 1);
            break;
        case CM_TAB_LOCK:
            next.SetLocked(at, !next.At(at).Locked);
            break;
        case CM_TAB_TOGGLEBAR:
            SetShowTabs(!alwaysShowTabs_);
            return;
        default:
            return;
        }
        ActivateTab(panel, std::move(next));
    }

    void QtMainClient::TabMenu(int panel, uint32_t id, const QPoint& global, bool overflow, unsigned submenu)
    {
        if (!openDropMenu_)
            return;
        auto* strip = (panel == 0 ? left_ : right_)->TabStrip();
        const auto& set = strip->tabs;
        const size_t at = set.IndexOf(id);
        if (at == PanelTabSet::npos)
            return;
        constexpr unsigned peerBase = 0x10000, markerBase = 0x10100;
        std::vector<TabHandle> targets;
        const auto source = TabHandle{panel, id, set.At(at).Lifetime};
        std::vector<QtMenuPopupRow> rows;
        if (overflow)
        {
            for (const auto& tab : set.Records())
            {
                auto& row = rows.emplace_back();
                row.id = tab.Id;
                for (const auto ch : DisplayTitle(tab))
                {
                    if (ch == L'&')
                        row.text.push_back(ch);
                    row.text.push_back(ch);
                }
                row.checked = tab.Id == set.ActiveTab().Id;
            }
        }
        else
        {
            auto add = [&](unsigned cmd, unsigned label, bool checked = false)
            {
                auto& row = rows.emplace_back();
                row.id = cmd;
                row.text = Text(label);
                row.unavailable = !TabCommandEnabled(panel, cmd, at);
                row.checked = checked;
            };
            const auto& tab = set.At(at);
            add(CM_TAB_TREE, TreeToggleLabel(panel, at));
            if (tab.Role == TabRole::Tree)
            {
                auto& sort = rows.emplace_back();
                sort.id = IDC_TREE_SORT;
                sort.text = Text(IDS_MENU_LEFT_SORTBY);
                sort.unavailable = at != set.Active();
                const auto* view = (panel == 0 ? left_ : right_)->TreePane();
                if (const auto error = view != nullptr && view->Shows(tab) ? view->Error() : std::wstring(); !error.empty())
                {
                    auto& line = rows.emplace_back();
                    line.text = error;
                    line.unavailable = true;
                    auto& retry = rows.emplace_back();
                    retry.id = IDC_TREE_RETRY;
                    retry.text = Text(IDS_TREE_RETRY);
                }
            }
            ReconcileTabLinks();
            auto& partner = rows.emplace_back();
            partner.id = CM_TAB_SYNCHRONIZE;
            partner.text = Text(IDS_SYNC_MENU);
            partner.submenu = true;
            for (const unsigned note : {IDS_SYNC_ALIGN_NOTE, IDS_SYNC_REPLACE_NOTE})
            {
                auto& row = partner.children.emplace_back();
                row.text = Text(note);
                row.unavailable = true;
            }
            PanelTabPairs pairs(left_->TabStrip()->tabs, right_->TabStrip()->tabs);
            const auto& other = pairs.Panel(1 - panel);
            for (size_t i = 0; i < other.Count(); ++i)
            {
                const auto& peer = other.At(i);
                auto& row = partner.children.emplace_back();
                row.id = peerBase + static_cast<unsigned>(targets.size());
                targets.push_back(pairs.Handle(1 - panel, i));
                for (auto ch : DisplayTitle(peer) + L" \u2014 " + FullLocation(peer, PathSeparator(NativePathFlavor())))
                {
                    row.text += ch;
                    if (ch == L'&') row.text += ch;
                }
                row.unavailable = !CanFollow(tab, Location(peer)) || (tab.Role == TabRole::Tree && peer.Role == TabRole::Tree);
                row.checked = tab.PairKey && tab.PairKey == peer.PairKey;
            }
            add(CM_TAB_SYNC_STOP, IDS_SYNC_STOP);
            add(CM_TAB_PARTNER, IDS_SYNC_SHOW);
            auto& markers = rows.emplace_back();
            markers.id = CM_TAB_SYNC_MARKER;
            markers.text = Text(IDS_SYNC_MARKER);
            markers.submenu = true;
            markers.unavailable = !tab.PairKey;
            for (unsigned m = 0; m <= 32; ++m)
            {
                auto& row = markers.children.emplace_back();
                row.id = markerBase + m;
                row.text = Text(m ? IDS_SYNC_MARKER_NUMBER : IDS_SYNC_AUTOMATIC);
                const auto place = row.text.find(L"%u");
                if (place != std::wstring::npos)
                    row.text.replace(place, 2, std::to_wstring(m));
                row.checked = m && tab.SyncMarker == m;
                row.unavailable = !tab.PairKey || (m && std::any_of(tabLinks_.Links().begin(), tabLinks_.Links().end(),
                    [&](const auto& link) { return link.second.Key != tab.PairKey && link.second.Marker == m; }));
            }
            add(CM_TAB_SYNC_RETRY, IDS_SYNC_RETRY);
            if (TabCommandEnabled(panel, CM_TAB_SYNC_RETURN, at))
                add(CM_TAB_SYNC_RETURN, IDS_SYNC_RETURN);
            if (tab.Role != TabRole::Tree)
                add(CM_TAB_SHOWFOLDERS, IDS_SYNC_SHOWFOLDERS, tab.ShowFolders || tab.Kind == LocationKind::Archive);
            rows.emplace_back().separator = true;
            add(CM_TAB_NEW, IDS_MENU_TAB_NEW);
            add(CM_TAB_DUPLICATE, IDS_MENU_TAB_DUPLICATE);
            rows.emplace_back().separator = true;
            add(CM_TAB_CLOSE, IDS_MENU_TAB_CLOSE);
            add(CM_TAB_CLOSEOTHERS, IDS_MENU_TAB_CLOSEOTHERS);
            add(CM_TAB_REOPEN, IDS_MENU_TAB_REOPEN);
            rows.emplace_back().separator = true;
            add(CM_TAB_RENAME, IDS_MENU_TAB_RENAME);
            add(CM_TAB_LOCK, IDS_MENU_TAB_LOCK, set.At(at).Locked);
            add(CM_TAB_COLOR, IDS_MENU_TAB_COLOR);
            add(CM_TAB_MOVELEFT, IDS_MENU_TAB_MOVELEFT);
            add(CM_TAB_MOVERIGHT, IDS_MENU_TAB_MOVERIGHT);
            rows.emplace_back().separator = true;
            auto& copy = rows.emplace_back();
            copy.id = 1;
            copy.text = Text(IDS_TAB_COPYPATH);
            rows.emplace_back().separator = true;
            add(CM_TAB_TOGGLEBAR, IDS_MENU_TAB_ALWAYSSHOW, alwaysShowTabs_);
        }
        if (submenu)
        {
            const auto row = std::find_if(rows.begin(), rows.end(), [&](const auto& item) { return item.id == submenu; });
            if (row == rows.end() || row->unavailable)
                return;
            auto nested = std::move(row->children);
            rows = std::move(nested);
        }
        openDropMenu_(rows, QRect(global, QSize(1, 1)), false, [this, strip, panel, id, source, targets, overflow, global](unsigned choice)
                      {
        if (choice && overflow)
            strip->activate(choice);
        else if (choice == IDC_TREE_SORT && strip->sortMenu)
            QTimer::singleShot(0, this, [strip, id, global] { strip->sortMenu(id, global); });
        else if (choice == IDC_TREE_RETRY)
        {
            const auto at = strip->tabs.IndexOf(id);
            auto* view = (panel == 0 ? left_ : right_)->TreePane();
            if (at != PanelTabSet::npos && TabCommandEnabled(panel, CM_TAB_SYNC_RETRY, at))
                TabCommand(panel, CM_TAB_SYNC_RETRY, id);
            else if (view != nullptr && at == strip->tabs.Active() && view->Shows(strip->tabs.ActiveTab()))
                view->Refresh();
        }
        else if (choice >= peerBase && choice < peerBase + targets.size())
        {
            const auto chosen = targets[choice - peerBase];
            PanelTabPairs pairs(left_->TabStrip()->tabs, right_->TabStrip()->tabs);
            if (TreeFollowHeld() || SwitchingTabs() || !pairs.Resolve(source) || !pairs.Resolve(chosen))
                return;
            if (pairs.Mate(source).Id == chosen.Id)
                return;
            const auto desired = Location(*pairs.Resolve(chosen));
            if (!CanFollow(*pairs.Resolve(source), desired) ||
                (pairs.Resolve(source)->Role == TabRole::Tree && pairs.Resolve(chosen)->Role == TabRole::Tree))
                return;
            const auto valid = [this, source, chosen, desired, a = pairs.Resolve(source)->PairKey, b = pairs.Resolve(chosen)->PairKey] {
                PanelTabPairs live(left_->TabStrip()->tabs, right_->TabStrip()->tabs);
                const auto* from = live.Resolve(source);
                const auto* to = live.Resolve(chosen);
                return from && to && from->PairKey == a && to->PairKey == b &&
                       live.Panel(source.Panel).ActiveTab().Id == source.Id && SameNavigationLocation(Location(*to), desired);
            };
            const auto connect = [this, valid, source, chosen, desired, panel](bool listed) {
                if (!listed || !valid()) return;
                PanelTabPairs live(left_->TabStrip()->tabs, right_->TabStrip()->tabs);
                if (live.Connect(source, chosen) != PairResult::Ok)
                {
                    ShowError(IDS_ERRORTITLE, Text(IDS_SYNC_REASON_REJECTED));
                    return;
                }
                auto& tab = live.Panel(source.Panel).At(live.Panel(source.Panel).IndexOf(source.Id));
                tab.Kind = desired.Kind;
                tab.Primary = desired.Primary;
                tab.Secondary = desired.Secondary;
                tab.PendingLocation.reset();
                live.Panel(chosen.Panel).At(live.Panel(chosen.Panel).IndexOf(chosen.Id)).PendingLocation.reset();
                ReconcileTabLinks();
                if (tab.Role == TabRole::Tree)
                    if (auto* view = (panel ? right_ : left_)->TreePane()) view->RevealFolder(desired.Primary);
                for (int s : {0, 1})
                {
                    auto* p = s ? right_ : left_;
                    const auto& active = p->TabStrip()->tabs.ActiveTab();
                    if (listers_[s] && active.Role == TabRole::Browser &&
                        listers_[s]->Options().filesOnly == active.ShowFolders)
                    {
                        ApplyTabSettings(s, active);
                        RefreshPanel(s);
                    }
                    p->RefreshTabStrip(alwaysShowTabs_);
                }
            };
            auto align = [this, strip, panel, desired, valid, connect] {
                if (!valid()) return;
                if (SameNavigationLocation(Location(strip->tabs.ActiveTab()), desired))
                {
                    connect(true);
                    return;
                }
                PathChange change;
                change.stillValid = valid;
                change.pairingDestination = desired;
                change.tabDestination = desired.Kind == LocationKind::Archive ?
                    ArchiveLocationPath(desired.Primary, desired.Secondary, PathSeparator(NativePathFlavor())) : desired.Primary;
                change.rejectTabPath = [this](DWORD err) { ShowError(IDS_ERRORCHANGINGDIR, QtPlatformErrorText(err)); };
                change.finishTab = connect;
                ChangePath(panel, *change.tabDestination, change);
            };
            if (id == strip->tabs.ActiveTab().Id) align();
            else
            {
                CaptureTab(panel);
                auto next = strip->tabs;
                next.Activate(next.IndexOf(id));
                ActivateTab(panel, std::move(next), 0, std::move(align));
            }
        }
        else if (choice >= markerBase && choice <= markerBase + 32)
        {
            PanelTabPairs pairs(left_->TabStrip()->tabs, right_->TabStrip()->tabs);
            const auto* tab = pairs.Resolve(source);
            if (!tab || !tabLinks_.SetMarker(Endpoint(panel, *tab), choice - markerBase))
                return;
            const unsigned marker = tabLinks_.LinkFor(Endpoint(panel, *tab))->Marker;
            for (auto handle : {source, pairs.Mate(source)})
                if (handle)
                {
                    auto& records = pairs.Panel(handle.Panel);
                    records.At(records.IndexOf(handle.Id)).SyncMarker = marker;
                    (handle.Panel ? right_ : left_)->TabStrip()->Refresh();
                }
        }
        else if (choice == 1)
        {
            const auto at = strip->tabs.IndexOf(id);
            if (at != PanelTabSet::npos)
                QApplication::clipboard()->setText(QString::fromStdWString(FullLocation(strip->tabs.At(at), PathSeparator(NativePathFlavor()))));
        }
        else if (choice)
            TabCommand(panel, choice, id); });
    }
}
