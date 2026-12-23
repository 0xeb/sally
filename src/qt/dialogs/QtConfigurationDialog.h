// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "mainwindow/QtTabPreferences.h"
#include "common/CommandShellFlow.h"
#include "common/CommandShellSettings.h"
#include "common/configuration/ConfigurationSearchIndex.h"
#include "common/configuration/ConfigurationDraft.h"
#include "common/configuration/ConfigurationFontSetting.h"

#include "QtDialogHost.h"
#include "common/ConfigChangeDrive.h"
#include "common/ConfigConfirmations.h"
#include "common/ConfigDrives.h"
#include "common/ConfigGeneral.h"
#include "common/ConfigHistory.h"
#include "common/ConfigHotPaths.h"
#include "common/ConfigAppearance.h"
#include "common/ConfigColors.h"
#include "common/ui/ColorsPageModel.h"
#include "common/ConfigArchiveAssociations.h"
#include "common/PackerConfig.h"
#include "common/ConfigMainWindow.h"
#include "common/ConfigPanels.h"
#include "common/ConfigRecycle.h"
#include "common/ConfigViewer.h"
#include "common/UserMenuItems.h"
#include "common/ui/ViewTemplates.h"

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace sally::qt
{
struct QtMenuPopupRow;
class QtDialogListBox;
class QtDialogToolbarHeader;
class QtDialogTree;
class QtProfileCatalog;
class QtScrollBar;

struct QtConfigurationValues
{
    ConfigGeneralValues general;
    QtProfileCatalog* profiles = nullptr;
    ConfigPanelsValues panels;
    tabs::Preferences tabs;
    bool showTabs = true;
    bool canPersist = false;
    ShellTarget shellDefault;
    Sally::ShellProfiles::Shortcuts shellShortcuts = Sally::ShellProfiles::EmptyShortcuts();
    configuration::FontSetting dialogFont;
    int mainWindowIconIndex = 0;
    sally::viewer::ViewerFont systemPanelFont;
    ConfigHistoryValues history;
    ConfigRecycleValues recycle;
    ConfigDrivesValues drives;
    std::wstring documents;
    std::wstring language;
    ConfigMainWindowValues mainWindow;
    ConfigAppearanceValues appearance;
    sally::colors::ColorsValues colors;
    ConfigHotPathsValues hotPaths;
    ConfigConfirmationsValues confirmations;
    ConfigChangeDriveValues changeDrive;
    std::vector<UserMenuItemValue> userMenu;
    bool userMenuChanged = false;
    bool networkPlugin = false;
    ViewTemplates views;
    std::array<int, ViewTemplateCount> viewOrder = ViewOrderUnmoved();
    sally::viewer::ConfigViewerValues viewer;
    sally::viewer::ConfigAssociations associations;
    std::vector<sally::archives::ArchiveAssociationLine> archiveAssociations;
    sally::packers::ArchiverExecutables executables;
    std::optional<sally::packers::PackerList> packers;
    std::optional<sally::packers::UnpackerList> unpackers;
    bool packersDirty = false, unpackersDirty = false;
    std::vector<std::pair<int, std::wstring>> panelViewPlugins, panelEditPlugins;
    std::vector<std::pair<int, std::wstring>> customPackPlugins, customUnpackPlugins;
    int zipPluginIndex = -1, tarPluginIndex = -1, pakPluginIndex = -1;
    bool anotherPanelForPack = false;
    bool anotherPanelForUnpack = false;
    bool subdirByArchive = false;
    bool archiveAssociationsDirty = false;
    int viewSelected = 2;
    bool viewsDirty = false;
    int hotPathEdit = -1;
    ConfigHotPathSlot hotPathAssigned;
    int lastPage = 0;
    int height = 0;
    bool viewersExpanded = false;
    bool packersExpanded = false;
};

class QtConfigurationDialog final : public QtDialogHost
{
public:
    QtConfigurationDialog(const CLanguageCatalog& catalog, const QtConfigurationValues& values, int mode,
                          const QtControlPainter& painter, QWidget* owner);
    void SetClearHistory(std::function<void(std::function<void()>)> clear) { clearHistory_ = std::move(clear); }
    std::function<void()> editShortcuts;
    std::function<bool(size_t slot)> shellConflicts;
    const std::array<ShellTarget, 4>& ShellDraft() const { return shellDraft_; }
    std::function<bool(const QtConfigurationValues&)> applyDraft;
    std::function<RegistryResult()> saveDraft;
    std::function<RegistryResult(const std::string& password)> changeMasterPassword;
    std::function<void(const Sally::Artwork::IdentityStyle& style, QWidget* owner)> previewIdentity;
    void SetShowHint(std::function<void(const QPoint&, const std::wstring&)> show) { showHint_ = std::move(show); }
    using OpenMenu = std::function<void(const std::vector<std::pair<unsigned, std::wstring>>& rows, const QRect& button,
                                        std::function<void(unsigned)> chosen)>;
    void SetOpenMenu(OpenMenu open) { openMenu_ = std::move(open); }
    using OpenRows = std::function<void(const std::vector<QtMenuPopupRow>& rows, const QRect& button,
                                        std::function<void(unsigned)> chosen)>;
    void SetOpenRows(OpenRows open) { openRows_ = std::move(open); }
    struct CheckRow
    {
        unsigned id = 0;
        std::wstring text;
        bool checked = false;
        bool enabled = true;
    };
    using OpenCheckMenu = std::function<void(const std::vector<CheckRow>& rows, const QRect& button, std::function<void(unsigned)> chosen)>;
    void SetOpenCheckMenu(OpenCheckMenu open) { openCheckMenu_ = std::move(open); }
    using ChooseFont = std::function<void(const sally::viewer::ViewerFont& current, bool fixedPitch, std::function<void(const sally::viewer::ViewerFont&)> chosen)>;
    void SetChooseFont(ChooseFont choose) { chooseFont_ = std::move(choose); }
    using ChooseColor = std::function<void(SalRgb current, DWORD* custom, std::function<void(SalRgb)> chosen)>;
    void SetChooseColor(ChooseColor choose) { chooseColor_ = std::move(choose); }
    using BrowseFolder = std::function<void(const std::wstring& start, std::uint32_t titleId, std::uint32_t textId,
                                            std::function<void(const std::wstring&)> chosen)>;
    void SetBrowseFolder(BrowseFolder browse)
    {
        browseFolder_ = std::move(browse);
    }
    using BrowseFile = std::function<void(const std::wstring& start, std::function<void(const std::wstring&)> chosen)>;
    using BrowseIcon = std::function<void(QWidget* owner, const std::wstring& start, std::function<void(const std::wstring&)> chosen)>;
    void SetBrowseIcon(BrowseIcon browse) { browseIcon_ = std::move(browse); }
    void SetBrowseFile(BrowseFile browse)
    {
        browseFile_ = std::move(browse);
    }
    ~QtConfigurationDialog() override;

    const QtConfigurationValues& Values() const { return values_; }
    int PageCount() const { return static_cast<int>(pages_.size()); }
    int CurrentPage() const { return current_; }
    void SelectPage(int index);

protected:
    void Command(std::uint32_t id) override;
    void Clicked(std::uint32_t id) override;
    bool ForwardedKey(std::uint32_t id, int key, Qt::KeyboardModifiers modifiers) override;
    void ClientResized() override;
    std::optional<QRect> ControlClip(size_t index) const override;
    void RevealControl(size_t index) override;
    void wheelEvent(QWheelEvent* event) override;
    void EditUpdated(std::uint32_t id) override;
    bool DarkGroupBoxes() const override { return true; }

private:
    struct Page
    {
        const SalLangDialog* dialog = nullptr;
        std::wstring title;
        int parent = -1;
        bool built = false;
        int treeItem = -1;
        bool visited = false;
        std::optional<configuration::DraftState> applied;
        configuration::DraftState lastDraft;
        QtDialogControl* frame = nullptr;
    };
    void LayoutParts();
    void LayoutPageViewport();
    QRect PageArea() const;
    std::vector<QRect> originalBounds_;
    std::vector<std::uint32_t> elasticControls_;
    QRect pageViewport_;
    QSize pageContent_;
    QPoint pageOffset_;
    QtScrollBar* pageVertical_ = nullptr;
    QtScrollBar* pageHorizontal_ = nullptr;
    QtScrollBar* navigationScroll_ = nullptr;
    int treeWheel_ = 0;
    void UpdateNavigationScroll();
    configuration::DraftState CaptureDraft() const;
    void RefreshApplyState();
    void FinishDraft(bool save);
    void ConfigurationFontMenu(bool panel = false);
    void ConfigurationFontPreview();
    void PanelFontPreview();
    bool ReflowConfigurationFont();
    configuration::FontSetting displayedFont_;
    void StartSettingsSearch();
    void UpdateSettingsSearch();
    void LayoutSearch(const QRect& area);
    void GoToResult(int index, bool focusOption);
    sally::configuration::SearchIndex searchIndex_;
    std::vector<sally::configuration::SearchResult> matches_;
    class QtDialogListBox* searchList_ = nullptr;
    bool searchOpen_ = false, updatingSearch_ = false;
    bool ValidatePage();
    bool EditNumber(std::uint32_t id, int& value);
    void GeneralToControls();
    void LoadProfileChoices();
    std::vector<std::wstring> profileNames_;
    std::optional<std::wstring> profileDraft_;
    bool profileChoiceEdited_ = false;
    std::wstring initialProfileChoice_;
    void TabsToControls();
    void TabsFromControls();
    void TabDestinationChanged();
    void GeneralFromControls();
    void EnableGeneralControls();
    void HistoryToControls();
    void HistoryFromControls();
    void EnableHistoryControls();
    void RecycleToControls();
    void RecycleFromControls();
    void MainWindowToControls();
    void AppearanceToControls();
    void AppearanceFromControls();
    void ColorsToControls();
    void ColorsFromControls();
    void ColorsShowButtons();
    void ColorsButtonMenu(int button);
    int colorsGroup_ = 0;
    void ColorsRulesToControls();
    int ColorsRuleSelected() const;
    void ColorsRuleEdit(const std::wstring& typed);
    void ColorsRuleDelete();
    void ColorsRuleMove(bool up);
    void ColorsRuleMoveTo(int from, int to);
    void ColorsLoadRule();
    void ColorsStoreRuleAttributes();
    void ColorsRuleButtonMenu(int button);
    bool colorsRuleLoading_ = false;
    int colorsRuleShown_ = -1;
    int colorsRuleDragFrom_ = -1;
    void MainWindowFromControls();
    void EnableMainWindowControls();
    void ConfirmationsToControls();
    void ConfirmationToggle(int treeItem);
    void HotPathsToControls();
    void HotPathsFromControls();
    void HotPathLoadControls();
    void HotPathEnableHeader();
    void HotPathMove(bool up);
    void PathBrowseMenu(std::uint32_t buttonId, std::uint32_t editId);
    void ExecuteMenu(std::uint32_t buttonId);
    void UserMenuToControls();
    void UserMenuFromControls();
    void UserMenuLoadControls();
    void UserMenuStoreControls();
    void UserMenuEnableButtons();
    void UserMenuEnableHeader();
    void UserMenuClicked(std::uint32_t id);
    void IconOverlaysToControls();
    void IconOverlaysFromControls();
    void SecurityToControls();
    void SecurityClicked(std::uint32_t id);
    void SecurityEnableControls();
    void SecurityNotify();
    std::wstring UserMenuRuleNote(int row) const;
    void UserMenuFitRuleTitle();
    void UserMenuDrawRow(QImage& image, const QRect& r, int row, bool selected, bool focused) const;
    struct EditList
    {
        std::uint32_t id = 0;
        std::function<int()> count;
        std::function<std::wstring(int row)> text;
        std::function<void(int row, const std::wstring& text)> store;
        std::function<void(int row)> select;
        std::function<bool(int row)> modify;
        std::function<void()> remove;
        std::function<void(int to)> move;
    };
    void WireEditList(QtDialogListBox& list, QtDialogToolbarHeader& header, EditList commands);
    void UserMenuMove(bool up);
    void UserMenuDelete();
    void UserMenuChangeIcon();
    int UserMenuSelected() const;
    void ChangeDriveToControls();
    void CondenseStatics(std::initializer_list<std::uint32_t> ids);
    void ChangeDriveRows();
    void DrivesToControls();
    void DrivesFromControls();
    void DrivesBrowse();
    void KeyboardToControls();
    void ShellProfilesToControls(bool force);
    void ShellChanged(size_t slot, int row);
    void UpdateShellStatus();
    bool ShellAvailable(const ShellTarget& target) const;
    std::array<ShellTarget, 4> shellDraft_;
    std::array<std::vector<ShellChoice>, 4> shellRows_;
    void RegionalToControls();
    void RegionalLanguage();
    void RegionalConversionTables();
    void ChangeDriveFromControls();
    void ViewerToControls();
    void ViewerFromControls();
    void ViewerLoadFont();
    void ViewerFontMenu();
    void ViewerColorMenu(bool normal);
    void ViewerShowColors();
    bool ViewerValidate();
    int AssociationKind() const;
    int AssociationCount(int kind) const;
    int AssociationSelected() const;
    void ArchiversToControls();
    void ArchiveLocationsToControls();
    void LoadArchiveLocation(int row);
    bool ValidateArchiveLocations();
    bool locationLoading_ = false;
    void ArchiversFromControls();
    void PackersToControls();
    int PackersSelected() const;
    void PackersFromControls();
    void PackersCommandMenu(std::uint32_t buttonId, std::uint32_t editId);
    void PackersArgumentsMenu(std::uint32_t buttonId, std::uint32_t editId);
    void PackersNew();
    void PackersEdit(const std::wstring& typed);
    void PackersEndEdit(int row, const std::wstring* text);
    void PackersSetText(std::uint32_t id, const std::wstring& value, bool selectAll);
    std::wstring PackersText(std::uint32_t id) const;
    bool PackersChecked(std::uint32_t id) const;
    void PackersSetChecked(std::uint32_t id, bool checked);
    void PackersLoadControls();
    void PackersStoreControls();
    void PackersEnableControls();
    void PackersDelete();
    void PackersMove(bool up);
    bool PackersValidate();
    bool packersLoading_ = false;
    void AssociationsToControls();
    void AssociationsFromControls() { AssociationStoreControls(); }
    void AssociationDrawRow(QImage& image, const QRect& r, int row, bool selected, bool focused) const;
    std::optional<std::wstring> AssociationRowText(int row) const;
    void AssociationLoadControls();
    void AssociationStoreControls();
    void AssociationEnableControls();
    void AssociationEnableHeader();
    void AssociationDelete();
    void AssociationMoveTo(int to);
    bool AssociationValidate();
    void ArchiveAssocToControls();
    void ArchiveAssocFromControls();
    int ArchiveAssocSelected() const;
    void ArchiveAssocEdit(const std::wstring& typed);
    void ArchiveAssocLoadControls();
    void ArchiveAssocStoreControls();
    void ArchiveAssocEnableControls();
    void ArchiveAssocDelete();
    void ArchiveAssocMove(bool up);
    void ViewsToControls();
    void ViewsFromControls();
    void ViewLoadControls();
    void ViewStoreControls();
    void ViewEnableControls();
    void ViewEnableHeader();
    void ViewDelete();
    void ViewMove(bool up);
    void ViewClicked(std::uint32_t id);
    void ViewBeep();
    int ViewColumnRow() const;
    void ElasticLayout(std::uint32_t id) { ElasticLayout(std::vector<std::uint32_t>{id}); }
    void ElasticLayout(const std::vector<std::uint32_t>& ids) { elasticControls_ = ids; }
    void ApplyElasticLayout();
    void ShowPage(int index);
    void LeavePage();
    void PanelsToControls();
    void PanelsFromControls();
    void EnablePanelsControls();
    int Mode(int mode) const;
    struct LongPaths;
    Sally::Artwork::IdentityStyle IdentityFromControls() const;
    void ShowLongPaths();
    void ChangeLongPaths();
    void PollLongPaths();
    std::unique_ptr<LongPaths> longPaths_;

    const CLanguageCatalog& catalog_;
    QtConfigurationValues values_;
    ConfigGeneralValues general_;
    ConfigPanelsValues panels_;
    ConfigHistoryValues history_;
    std::function<void(std::function<void()>)> clearHistory_;
    ConfigRecycleValues recycle_;
    ConfigMainWindowValues mainWindow_;
    ConfigAppearanceValues appearance_;
    sally::colors::ColorsValues colors_;
    ConfigHotPathsValues hotPaths_;
    ConfigConfirmationsValues confirmations_;
    std::vector<int> confirmationItems_;
    int confirmationSelected_ = -1;
    int hotPathSelected_ = 0;
    bool hotPathLabelEdit_ = false;
    bool hotPathsDirty_ = false;
    bool hotPathEditMode_ = false;
    bool hotPathLoading_ = false;
    ConfigChangeDriveValues changeDrive_;
    ConfigDrivesValues drives_;
    std::wstring drivesRescueText_;
    bool drivesRescueChanged_ = false;
    bool drivesLoading_ = false;
    bool drivesShown_ = false;
    std::wstring language_;
    std::vector<UserMenuItemValue> userMenu_;
    int userMenuRow_ = 0;
    bool userMenuLoading_ = false;
    bool userMenuChanged_ = false;
    sally::viewer::ConfigViewerValues viewer_;
    sally::viewer::ConfigAssociations associations_;
    bool associationsDirty_[3] = {false, false, false};
    int associationRow_[3] = {0, 0, 0};
    bool associationLoading_ = false;
    int archiveRow_ = 0;
    bool archiveLoading_ = false;
    ViewTemplates views_;
    std::array<int, ViewTemplateCount> viewOrder_ = ViewOrderUnmoved();
    int viewSelected_ = 2;
    int viewColumn_ = 0;
    bool viewLabelEdit_ = false;
    bool viewsDirty_ = false;
    bool viewLoading_ = false;
    OpenMenu openMenu_;
    OpenRows openRows_;
    OpenCheckMenu openCheckMenu_;
    ChooseFont chooseFont_;
    ChooseColor chooseColor_;
    BrowseFolder browseFolder_;
    BrowseFile browseFile_;
    BrowseIcon browseIcon_;
    std::function<void(const QPoint&, const std::wstring&)> showHint_;
    std::vector<Page> pages_;
    QtDialogTree* tree_ = nullptr;
    int current_ = -1;
    InsertedControls shown_;
    int treeWidth_ = 0;
};
}
