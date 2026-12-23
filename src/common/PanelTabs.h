// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace sally::tabs
{

enum class TabColor : std::uint8_t
{
    Default = 0,
    Red,
    Orange,
    Amber,
    Green,
    Teal,
    Blue,
    Purple,
    Pink,
};
inline constexpr int kTabColorCount = 9;

struct TabColorShades
{
    std::uint32_t Tint;
    std::uint32_t Line;
    std::uint32_t Text;
};
bool ShadesFor(TabColor color, bool dark, TabColorShades& shades);

bool ColorFromDialogCommand(int command, int focusedControl, int firstButton, int okCommand, TabColor& color);

enum class LocationKind : int
{
    Disk = 0,
    Archive = 1,
    PluginFS = 2,
};

enum class TabRole : int
{
    Browser = 0,
    Tree = 1,
    OwnedFiles = 2,
};

struct PanelLocation
{
    LocationKind Kind = LocationKind::Disk;
    std::wstring Primary, Secondary;
};

struct FilesTabPreferences
{
    bool ShowFolders = true;
    int ViewTemplate = 2, SortType = 0;
    bool ReverseSort = false, FilterEnabled = false;
    std::wstring Filter, Folder;
};

struct TabRecord
{
    std::uint32_t Id = 0;
    LocationKind Kind = LocationKind::Disk;
    TabRole Role = TabRole::Browser;
    std::uint64_t PairKey = 0;
    std::uint64_t Lifetime = 0;
    unsigned DecodedSchema = 2;
    int LegacyRole = 0;
    bool ShowFolders = true;
    std::uint64_t TreeModeEntry = 0, TreeModeReturn = 0, ReturnAnchor = 0;
    bool TreeModeCompanion = false, TreeModeCleanup = false;
    std::optional<FilesTabPreferences> BeforeTree;
    unsigned SyncMarker = 0;
    std::optional<PanelLocation> PendingLocation;
    std::vector<std::wstring> ExpandedFolders;
    std::wstring TreeTopFolder;
    std::vector<std::wstring> SelectedNames;
    std::wstring Primary;
    std::wstring Secondary;
    int ViewTemplate = 2;
    int SortType = 0;
    bool ReverseSort = false;
    bool FilterEnabled = false;
    std::wstring Filter;
    std::wstring FocusedName;
    int TopIndex = 0;
    bool Dormant = false;
    std::wstring Title;
    bool Locked = false;
    TabColor LightColor = TabColor::Default;
    TabColor DarkColor = TabColor::Default;

    TabColor ColorFor(bool dark) const { return dark ? DarkColor : LightColor; }
    void AdoptTreeCompanion() { TreeModeCleanup = false; }
    void ObserveFilesSettings(bool folders, int view, int sort, bool reverse, bool filtered, const wchar_t* mask)
    {
        if (TreeModeCompanion && (Kind != LocationKind::Disk || ShowFolders != folders || ViewTemplate != view ||
            SortType != sort || ReverseSort != reverse || FilterEnabled != filtered || Filter != mask))
            AdoptTreeCompanion();
    }
    void ClearTreeModeClaim()
    {
        TreeModeEntry = TreeModeReturn = 0;
        TreeModeCompanion = TreeModeCleanup = false;
    }
    void ClearCopiedTreeIdentity() { ClearTreeModeClaim(); ReturnAnchor = 0; }
};

struct ClosedTabRecord
{
    TabRecord Tab;
};

inline void ClearColors(TabRecord& record)
{
    record.LightColor = TabColor::Default;
    record.DarkColor = TabColor::Default;
}

class PanelTabSet
{
public:
    static constexpr std::size_t kMaxTabs = 32;
    static constexpr std::size_t kMaxClosed = 10;
    static constexpr std::size_t npos = static_cast<std::size_t>(-1);
    struct OrdinaryTabRecency
    {
        std::array<std::uint32_t, kMaxTabs> Ids{};
        std::size_t Count = 0;
        const std::uint32_t* begin() const { return Ids.data(); }
        const std::uint32_t* end() const { return Ids.data() + Count; }
    };

    PanelTabSet();

    std::size_t Count() const { return Tabs.size(); }
    std::size_t Active() const { return ActiveIndex; }
    const TabRecord& At(std::size_t index) const { return Tabs[index]; }
    TabRecord& At(std::size_t index) { return Tabs[index]; }
    const TabRecord& ActiveTab() const { return Tabs[ActiveIndex]; }
    TabRecord& ActiveTab() { return Tabs[ActiveIndex]; }
    std::size_t IndexOf(std::uint32_t id) const;
    void RetainIdentityHighWater(const PanelTabSet& newer) { if (newer.NextId > NextId) NextId = newer.NextId; }
    using DestinationIdentity = std::shared_ptr<const unsigned char>;
    const DestinationIdentity& DestinationSession() const { return DestinationSessionIdentity; }
    std::size_t RestoreAfterCompanion(std::uint32_t removing) const;
    void SeedOrdinaryRecency();
    void RecordCommittedActivation();
    const OrdinaryTabRecency& OrdinaryRecency() const { return OrdinaryMru; }
    std::optional<PanelLocation> SuccessfulDestination(const std::wstring& family) const;
    void RecordSuccessfulDestination(const std::wstring& family, PanelLocation location);

    bool IsFull() const { return Tabs.size() >= kMaxTabs; }
    enum class InsertMode { New, Duplicate };
    std::size_t InsertAfterActive(TabRecord record, bool atEnd = false, InsertMode mode = InsertMode::New);

    enum class CloseResult
    {
        Closed,
        LastTab,
        NotFound,
        Locked,
        Paired,
    };
    CloseResult Close(std::size_t index);
    CloseResult Discard(std::size_t index);
    std::size_t CloseOthers(std::size_t index);
    bool SetLocked(std::size_t index, bool locked);
    bool SetColor(std::size_t index, bool dark, TabColor color);
    bool Rename(std::size_t index, const std::wstring& title);
    bool CanReopen() const { return !Closed.empty(); }
    std::size_t ReopenClosed();

    bool Move(std::size_t from, std::size_t to);
    std::size_t MoveToGap(std::size_t from, std::size_t gap);
    bool Activate(std::size_t index);
    std::size_t NextIndex() const { return (ActiveIndex + 1) % Tabs.size(); }
    std::size_t PrevIndex() const { return (ActiveIndex + Tabs.size() - 1) % Tabs.size(); }

    void Replace(std::vector<TabRecord> records, std::size_t active);
    const std::vector<TabRecord>& Records() const { return Tabs; }
    std::size_t ClosedCount() const { return Closed.size(); }

private:
    friend class PanelTabPairs;
    std::vector<TabRecord> Tabs;
    std::vector<ClosedTabRecord> Closed;
    std::size_t ActiveIndex = 0;
    std::uint32_t NextId = 1;
    bool OrdinaryMruSeeded = false;
    OrdinaryTabRecency OrdinaryMru;
    DestinationIdentity DestinationSessionIdentity = std::make_shared<const unsigned char>(0);
    std::map<std::wstring, PanelLocation> SuccessfulDestinations;

    std::uint32_t TakeId() { return NextId == UINT32_MAX ? 0 : NextId++; }
    CloseResult Erase(std::size_t index, bool remember);
};

std::wstring DisplayTitle(const TabRecord& record, const std::wstring& filesTitle = L"Files");
std::wstring ArchiveLocationPath(const std::wstring& file, const std::wstring& inner, wchar_t separator);
std::wstring FullLocation(const TabRecord& record, wchar_t separator = L'\\');

struct TabValues
{
    std::map<std::wstring, std::uint32_t> Numbers;
    std::map<std::wstring, std::wstring> Strings;
};

inline constexpr wchar_t kTabValueKind[] = L"Kind";
inline constexpr wchar_t kTabValueRole[] = L"Role";
inline constexpr wchar_t kTabValuePair[] = L"Pair Key";
inline constexpr wchar_t kTabValuePath[] = L"Path W";
inline constexpr wchar_t kTabValueInner[] = L"Inner W";
inline constexpr wchar_t kTabValueView[] = L"View Type";
inline constexpr wchar_t kTabValueSort[] = L"Sort Type";
inline constexpr wchar_t kTabValueReverse[] = L"Reverse Sort";
inline constexpr wchar_t kTabValueFilterEnabled[] = L"Enable Filter";
inline constexpr wchar_t kTabValueFilter[] = L"Filter W";
inline constexpr wchar_t kTabValueFocus[] = L"Focus W";
inline constexpr wchar_t kTabValueTop[] = L"Top Index";
inline constexpr wchar_t kTabValueTitle[] = L"Title W";
inline constexpr wchar_t kTabValueLocked[] = L"Locked";
inline constexpr wchar_t kTabValueLightColor[] = L"Color Light";
inline constexpr wchar_t kTabValueDarkColor[] = L"Color Dark";
inline constexpr wchar_t kTabValueExpansion[] = L"Tree Expansion W";
inline constexpr wchar_t kTabValueTreeTop[] = L"Tree Top W";
inline constexpr wchar_t kTabValueSelection[] = L"Files Selection W";
inline constexpr wchar_t kTabValueSchema[] = L"Schema Version";
inline constexpr wchar_t kTabValuePresentation[] = L"Presentation";
inline constexpr wchar_t kTabValueShowFolders[] = L"Show Folders";
inline constexpr wchar_t kTabValueLink[] = L"Link Key";
inline constexpr wchar_t kTabValueMarker[] = L"Link Marker";
inline constexpr wchar_t kTabValuePendingKind[] = L"Pending Kind";
inline constexpr wchar_t kTabValuePendingPath[] = L"Pending Path W";
inline constexpr wchar_t kTabValuePendingInner[] = L"Pending Inner W";
inline constexpr wchar_t kTabValueTreeMode[] = L"Tree Toggle W";
inline constexpr const wchar_t* kTabNumberValues[] = {kTabValueKind, kTabValueRole, kTabValueView, kTabValueSort, kTabValueReverse,
                                                      kTabValueFilterEnabled, kTabValueTop, kTabValueLocked,
                                                      kTabValueLightColor, kTabValueDarkColor, kTabValueSchema,
                                                      kTabValuePresentation, kTabValueShowFolders, kTabValueMarker, kTabValuePendingKind};
inline constexpr const wchar_t* kTabStringValues[] = {kTabValuePath, kTabValueInner, kTabValuePair, kTabValueFilter, kTabValueFocus,
                                                      kTabValueTitle, kTabValueExpansion, kTabValueTreeTop, kTabValueSelection,
                                                      kTabValueLink, kTabValuePendingPath, kTabValuePendingInner, kTabValueTreeMode};

TabValues Encode(const TabRecord& record);
bool Decode(const TabValues& values, int viewTemplateCount, int maxSortType, TabRecord& record);

struct StripMetrics
{
    int Available = 0;
    int MinWidth = 60;
    int MaxWidth = 220;
    int OverflowWidth = 20;
    int NewTabWidth = 0;
};

constexpr int StripHeight(int fontHeight) { return fontHeight + 10; }
constexpr int StripPadding(int fontHeight) { return fontHeight / 2 > 6 ? fontHeight / 2 : 6; }
constexpr int StripCloseSize(int fontHeight) { return fontHeight * 2 / 3 > 9 ? fontHeight * 2 / 3 : 9; }
constexpr int StripMarkerSize(int fontHeight) { return fontHeight + 4 > 20 ? fontHeight + 4 : 20; }
constexpr int StripSortWidth(int fontHeight) { return fontHeight * 2 > 32 ? fontHeight * 2 : 32; }
constexpr int StripAccentHeight(int fontHeight) { return fontHeight / 3 > 5 ? fontHeight / 3 : 5; }

struct StripLayout
{
    struct Slot
    {
        bool Visible = false;
        int Left = 0;
        int Right = 0;
    };
    std::vector<Slot> Slots;
    bool Overflow = false;
    int OverflowLeft = 0;
    bool NewTab = false;
    int NewTabLeft = 0;
};

StripLayout LayOutStrip(const std::vector<int>& preferred, std::size_t active, const StripMetrics& metrics);

std::size_t DropGapAt(const StripLayout& layout, int x);

enum class StripHitKind
{
    None,
    Tab,
    Overflow,
    NewTab,
};
struct StripHit
{
    StripHitKind Kind = StripHitKind::None;
    std::size_t Index = PanelTabSet::npos;
};
StripHit HitTestStrip(const StripLayout& layout, int x);

std::wstring NewTabButtonLabel(const std::wstring& menuText);

}
