// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

// Panel tabs: each panel keeps a set of tabs, and a tab is the saved state of the panel at a
// location (where it is, how it is viewed, what is focused). The one file panel per side shows the
// active tab; switching saves the panel into the outgoing tab and loads the incoming one through
// the normal path change. This module is the UI-free model: the records, the operations on the set,
// the tab titles and the registry form. The panel, its history and selection stay in the core.

#pragma once

#include <windows.h>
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

// A tab's color, chosen separately for light and dark mode. The numbers are saved: keep them.
enum class TabColor : std::uint8_t
{
    Default = 0, // follows the theme
    Red,
    Orange,
    Amber,
    Green,
    Teal,
    Blue,
    Purple,
    Pink,
};
inline constexpr int kTabColorCount = 9; // Default and the eight colors

// How a colored tab is drawn in one mode: its tint, the stronger line that marks it while it is the
// active tab, and its text. Light mode pairs pale tints with deep lines and dark text; dark mode
// pairs deep tints with bright lines and light text.
struct TabColorShades
{
    COLORREF Tint;
    COLORREF Line;
    COLORREF Text;
};
// False for Default (and any number outside the palette): the tab keeps the theme's colors.
bool ShadesFor(TabColor color, bool dark, TabColorShades& shades);

// The Tab Color dialog's buttons are kTabColorCount consecutive control ids in TabColor order. A
// click on one picks its color; so does OK (Enter) while one of them has the focus. Anything else,
// such as Enter on the mode switch, picks nothing and leaves the tab as it was.
bool ColorFromDialogCommand(int command, int focusedControl, int firstButton, int okCommand, TabColor& color);

// The same numbering as CPathHistoryItem's type.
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
    OwnedFiles = 2, // legacy codec input only; new live file tabs are Browser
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
    std::uint32_t Id = 0; // unique within the session, never reused; assigned by the set
    LocationKind Kind = LocationKind::Disk;
    TabRole Role = TabRole::Browser;
    std::uint64_t PairKey = 0; // persisted relationship, independent of panel-local runtime ids
    std::uint64_t Lifetime = 0; // endpoint incarnation, independent of relationship lifetime
    // Transient decode provenance, never written. It prevents mixed/invalid legacy links.
    unsigned DecodedSchema = 2;
    int LegacyRole = 0;
    bool ShowFolders = true;
    // Optional, independently versioned Tree-mode provenance. A link alone
    // never grants authority to remove its other endpoint.
    std::uint64_t TreeModeEntry = 0, TreeModeReturn = 0, ReturnAnchor = 0;
    bool TreeModeCompanion = false, TreeModeCleanup = false;
    std::optional<FilesTabPreferences> BeforeTree;
    unsigned SyncMarker = 0;
    std::optional<PanelLocation> PendingLocation;
    std::vector<std::wstring> ExpandedFolders;
    std::wstring TreeTopFolder;
    std::vector<std::wstring> SelectedNames; // value-owned selection for pair Duplicate/Reopen
    std::wstring Primary;   // disk path, archive file or plugin file system name
    std::wstring Secondary; // path inside the archive, or the file system's user part
    int ViewTemplate = 2;   // index of the panel's view template (2 = Detailed)
    int SortType = 0;
    bool ReverseSort = false;
    bool FilterEnabled = false;
    std::wstring Filter;
    std::wstring FocusedName;
    int TopIndex = 0;
    // Restored from the configuration and not yet shown in this session: its folder is read on
    // first activation (the strip shows such a tab dimmed).
    bool Dormant = false;
    std::wstring Title; // a name the user gave the tab; empty shows the location's name
    bool Locked = false; // a locked tab cannot be closed (it can still change folders)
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

// A new tab starts uncolored in both modes; Duplicate and Reopen keep both colors.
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

    // A set always holds at least one tab; the first one starts empty (the panel fills it).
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
    // Inserts a copy of 'record' (with a fresh id) right after the active tab, or after the last
    // tab with 'atEnd'; returns its index, or npos when the set is full. The active tab does not
    // change. A new tab is never locked.
    std::size_t InsertAfterActive(TabRecord record, bool atEnd = false);

    enum class CloseResult
    {
        Closed,
        LastTab,  // the only tab cannot be closed
        NotFound, // index out of range
        Locked,   // a locked tab stays open
        Paired,   // pair lifecycle belongs to the cross-panel coordinator
    };
    // Closes the tab; it goes onto the reopen stack. When the active tab closes, the tab to its
    // right becomes active (or the one to its left when it was the last).
    CloseResult Close(std::size_t index);
    // Removes a tab that never opened (its folder could not be listed); it is not reopenable.
    CloseResult Discard(std::size_t index);
    // Closes every unlocked tab but 'index', which becomes active; returns how many were closed.
    std::size_t CloseOthers(std::size_t index);
    // Locks or unlocks a tab; returns false for a bad index.
    bool SetLocked(std::size_t index, bool locked);
    // Sets a tab's color for one mode; the other mode keeps its own. False for a bad index.
    bool SetColor(std::size_t index, bool dark, TabColor color);
    // Gives a tab its own name; an empty name goes back to the location's name.
    bool Rename(std::size_t index, const std::wstring& title);
    bool CanReopen() const { return !Closed.empty(); }
    // Reopens the most recently closed tab after the active one; returns its index or npos.
    std::size_t ReopenClosed();

    // Moves a tab; the active tab keeps being the same tab.
    bool Move(std::size_t from, std::size_t to);
    // Moves a tab to the gap before tab 'gap' (0..Count(); Count() is after the last tab), as a
    // drag on the strip drops it; returns the tab's new index or npos.
    std::size_t MoveToGap(std::size_t from, std::size_t gap);
    bool Activate(std::size_t index);
    std::size_t NextIndex() const { return (ActiveIndex + 1) % Tabs.size(); }
    std::size_t PrevIndex() const { return (ActiveIndex + Tabs.size() - 1) % Tabs.size(); }

    // Replaces the whole set (loading the configuration); an empty list keeps one empty tab.
    void Replace(std::vector<TabRecord> records, std::size_t active);
    const std::vector<TabRecord>& Records() const { return Tabs; }
    std::size_t ClosedCount() const { return Closed.size(); }

private:
    friend class PanelTabPairs;
    std::vector<TabRecord> Tabs;
    std::vector<ClosedTabRecord> Closed; // the most recent at the back
    std::size_t ActiveIndex = 0;
    std::uint32_t NextId = 1;
    bool OrdinaryMruSeeded = false;
    OrdinaryTabRecency OrdinaryMru;
    DestinationIdentity DestinationSessionIdentity = std::make_shared<const unsigned char>(0);
    std::map<std::wstring, PanelLocation> SuccessfulDestinations; // Session only; travels with panel on swap.

    std::uint32_t TakeId() { return NextId == UINT32_MAX ? 0 : NextId++; }
    CloseResult Erase(std::size_t index, bool remember);
};

// The text on a tab: the folder's name ("C:\" for a drive root, the share for "\\server\share"),
// "pack.zip" or "pack.zip > docs" inside an archive, and the last part of a plugin file system's
// path ("ftp: pub").
std::wstring DisplayTitle(const TabRecord& record, const std::wstring& filesTitle = L"Files");
// The full location for the tooltip and Copy Path.
std::wstring FullLocation(const TabRecord& record);

// The registry form of one tab: named DWORD and string values, written into its own numbered subkey
// ("1", "2", ...). Value names are the TabValue* constants.
struct TabValues
{
    std::map<std::wstring, DWORD> Numbers;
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
// The names Decode reads, for a loader that asks for each value by name.
inline constexpr const wchar_t* kTabNumberValues[] = {kTabValueKind, kTabValueRole, kTabValueView, kTabValueSort, kTabValueReverse,
                                                      kTabValueFilterEnabled, kTabValueTop, kTabValueLocked,
                                                      kTabValueLightColor, kTabValueDarkColor, kTabValueSchema,
                                                      kTabValuePresentation, kTabValueShowFolders, kTabValueMarker, kTabValuePendingKind};
inline constexpr const wchar_t* kTabStringValues[] = {kTabValuePath, kTabValueInner, kTabValuePair, kTabValueFilter, kTabValueFocus,
                                                      kTabValueTitle, kTabValueExpansion, kTabValueTreeTop, kTabValueSelection,
                                                      kTabValueLink, kTabValuePendingPath, kTabValuePendingInner, kTabValueTreeMode};

TabValues Encode(const TabRecord& record);
// False for a record that cannot be restored (no path, unknown kind). The view index is clamped to
// [0, viewTemplateCount) and the sort type to [0, maxSortType]; the result is dormant.
bool Decode(const TabValues& values, int viewTemplateCount, int maxSortType, TabRecord& record);

// The tab strip's geometry: tab widths from their titles, shrinking to a minimum, then an overflow
// button listing every tab while only a window of tabs around the active one stays visible.
struct StripMetrics
{
    int Available = 0;    // width of the strip
    int MinWidth = 60;    // narrowest tab
    int MaxWidth = 220;   // widest tab
    int OverflowWidth = 20;
    int NewTabWidth = 0;  // the fixed new-tab (+) button at the right edge; 0 for none
};

struct StripLayout
{
    struct Slot
    {
        bool Visible = false;
        int Left = 0;
        int Right = 0;
    };
    std::vector<Slot> Slots; // one per tab
    bool Overflow = false;   // some tabs are hidden; the overflow button lists all
    int OverflowLeft = 0;    // position of the overflow button when Overflow
    bool NewTab = false;     // the + button is shown at NewTabLeft, the strip's right edge
    int NewTabLeft = 0;      // the tabs and the overflow button stay left of it
};

// preferred: each tab's preferred width (title plus padding). The active tab is always visible.
StripLayout LayOutStrip(const std::vector<int>& preferred, std::size_t active, const StripMetrics& metrics);

// Where a tab dragged to x would be dropped: the gap before the visible tab whose middle is right
// of x, or after the last visible tab (a value for PanelTabSet::MoveToGap).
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

// The + button's tooltip from a menu label: the shortcut column, a "(&N)" mnemonic group (as in
// Korean and Chinese labels) and single ampersands are dropped; "&&" becomes "&".
std::wstring NewTabButtonLabel(const std::wstring& menuText);

} // namespace sally::tabs
