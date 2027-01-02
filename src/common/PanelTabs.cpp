// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PanelTabs.h"
#include "PathModel.h"
#include "ui/ColorHls.h"

#include <algorithm>

namespace sally::tabs
{

PanelTabSet::PanelTabSet()
{
    TabRecord first;
    first.Id = TakeId(); first.Lifetime = first.Id;
    Tabs.push_back(first);
}

std::size_t PanelTabSet::IndexOf(std::uint32_t id) const
{
    for (std::size_t i = 0; i < Tabs.size(); ++i)
    {
        if (Tabs[i].Id == id)
            return i;
    }
    return npos;
}

void PanelTabSet::SeedOrdinaryRecency()
{
    if (OrdinaryMruSeeded) return;
    OrdinaryTabRecency seeded;
    const auto add = [&](std::size_t at) { if (Tabs[at].Role == TabRole::Browser) seeded.Ids[seeded.Count++] = Tabs[at].Id; };
    add(ActiveIndex);
    for (auto at = ActiveIndex; at > 0;) add(--at);
    for (auto at = ActiveIndex + 1; at < Tabs.size(); ++at) add(at);
    OrdinaryMru = std::move(seeded);
    OrdinaryMruSeeded = true;
}

void PanelTabSet::RecordCommittedActivation()
{
    SeedOrdinaryRecency();
    OrdinaryTabRecency next;
    if (ActiveTab().Role == TabRole::Browser) next.Ids[next.Count++] = ActiveTab().Id;
    for (const auto id : OrdinaryMru)
    {
        const auto at = IndexOf(id);
        if (at != npos && Tabs[at].Role == TabRole::Browser && id != ActiveTab().Id && next.Count < kMaxTabs)
            next.Ids[next.Count++] = id;
    }
    OrdinaryMru = next;
}

std::size_t PanelTabSet::RestoreAfterCompanion(std::uint32_t removing) const
{
    if (ActiveTab().Id != removing && ActiveTab().Role != TabRole::OwnedFiles) return ActiveIndex;
    for (auto id : OrdinaryMru)
    {
        const auto at = IndexOf(id);
        if (at != npos && At(at).Id != removing && At(at).Role == TabRole::Browser) return at;
    }
    const auto from = IndexOf(removing);
    if (from == npos) return npos;
    for (bool ordinaryOnly : {true, false})
        for (size_t distance = 1; distance < Count(); ++distance)
        {
            const auto eligible = [&](size_t at) { return ordinaryOnly ? At(at).Role == TabRole::Browser : At(at).Role != TabRole::OwnedFiles; };
            if (distance <= from && eligible(from - distance)) return from - distance;
            if (from + distance < Count() && eligible(from + distance)) return from + distance;
        }
    return npos;
}

std::optional<PanelLocation> PanelTabSet::SuccessfulDestination(const std::wstring& family) const
{
    const auto found = SuccessfulDestinations.find(family);
    return found == SuccessfulDestinations.end() ? std::optional<PanelLocation>{} : found->second;
}

void PanelTabSet::RecordSuccessfulDestination(const std::wstring& family, PanelLocation location)
{
    if (!family.empty() && !location.Primary.empty() && (SuccessfulDestinations.size() < 64 || SuccessfulDestinations.count(family)))
        SuccessfulDestinations[family] = std::move(location);
}

std::size_t PanelTabSet::InsertAfterActive(TabRecord record, bool atEnd, InsertMode mode)
{
    if (IsFull())
        return npos;
    record.Id = TakeId();
    if (!record.Id) return npos;
    record.Lifetime = record.Id;
    record.Locked = false;
    record.PairKey = 0; record.SyncMarker = 0; record.PendingLocation.reset();
    record.ClearCopiedTreeIdentity();
    record.BeforeTree.reset();
    if (mode == InsertMode::New)
    {
        record.Role = TabRole::Browser;
        record.ExpandedFolders.clear();
        record.TreeTopFolder.clear();
    }
    const std::size_t at = atEnd ? Tabs.size() : ActiveIndex + 1;
    Tabs.insert(Tabs.begin() + static_cast<std::ptrdiff_t>(at), std::move(record));
    return at;
}

PanelTabSet::CloseResult PanelTabSet::Close(std::size_t index)
{
    return Erase(index, true);
}

PanelTabSet::CloseResult PanelTabSet::Discard(std::size_t index)
{
    return Erase(index, false);
}

PanelTabSet::CloseResult PanelTabSet::Erase(std::size_t index, bool remember)
{
    if (index >= Tabs.size())
        return CloseResult::NotFound;
    if (Tabs.size() == 1)
        return CloseResult::LastTab;
    if (remember && Tabs[index].Locked)
        return CloseResult::Locked;
    if (remember)
    {
        Closed.push_back({Tabs[index]});
        if (Closed.size() > kMaxClosed)
            Closed.erase(Closed.begin());
    }
    Tabs.erase(Tabs.begin() + static_cast<std::ptrdiff_t>(index));
    if (index < ActiveIndex)
        --ActiveIndex;
    else if (index == ActiveIndex && ActiveIndex >= Tabs.size())
        ActiveIndex = Tabs.size() - 1;
    return CloseResult::Closed;
}

std::size_t PanelTabSet::CloseOthers(std::size_t index)
{
    if (index >= Tabs.size())
        return 0;
    std::size_t closed = 0;
    const std::uint32_t keep = Tabs[index].Id;
    for (std::size_t i = Tabs.size(); i-- > 0;)
    {
        if (i == index || Tabs[i].Locked || Tabs.size() <= 1)
            continue;
        Closed.push_back({Tabs[i]});
        if (Closed.size() > kMaxClosed)
            Closed.erase(Closed.begin());
        Tabs.erase(Tabs.begin() + static_cast<std::ptrdiff_t>(i));
        ++closed;
    }
    ActiveIndex = IndexOf(keep);
    return closed;
}

bool PanelTabSet::SetLocked(std::size_t index, bool locked)
{
    if (index >= Tabs.size())
        return false;
    if (locked) Tabs[index].AdoptTreeCompanion();
    Tabs[index].Locked = locked;
    return true;
}

bool PanelTabSet::SetColor(std::size_t index, bool dark, TabColor color)
{
    if (index >= Tabs.size())
        return false;
    if (static_cast<int>(color) >= kTabColorCount)
        color = TabColor::Default;
    auto& previous = dark ? Tabs[index].DarkColor : Tabs[index].LightColor;
    if (previous != color) Tabs[index].AdoptTreeCompanion();
    previous = color;
    return true;
}

bool PanelTabSet::Rename(std::size_t index, const std::wstring& title)
{
    if (index >= Tabs.size())
        return false;
    const std::size_t first = title.find_first_not_of(L" \t");
    const std::size_t last = title.find_last_not_of(L" \t");
    auto trimmed = first == std::wstring::npos ? std::wstring() : title.substr(first, last - first + 1);
    if (trimmed != Tabs[index].Title) Tabs[index].AdoptTreeCompanion();
    Tabs[index].Title = std::move(trimmed);
    return true;
}

std::size_t PanelTabSet::ReopenClosed()
{
    if (Closed.empty() || IsFull())
        return npos;
    TabRecord record = Closed.back().Tab;
    const std::uint32_t id = TakeId();
    if (!id) return npos;
    record.Lifetime = id; record.PairKey = 0; record.SyncMarker = 0; record.PendingLocation.reset();
    if (record.TreeModeCompanion && !record.ShowFolders)
        record.ShowFolders = true;
    record.ClearCopiedTreeIdentity();
    const std::size_t at = ActiveIndex + 1;
    Tabs.insert(Tabs.begin() + static_cast<std::ptrdiff_t>(at), std::move(record));
    Tabs[at].Id = id;
    Closed.pop_back();
    return at;
}

bool PanelTabSet::Move(std::size_t from, std::size_t to)
{
    if (from >= Tabs.size() || to >= Tabs.size())
        return false;
    if (from == to)
        return true;
    const std::uint32_t activeId = Tabs[ActiveIndex].Id;
    TabRecord moving = std::move(Tabs[from]);
    Tabs.erase(Tabs.begin() + static_cast<std::ptrdiff_t>(from));
    Tabs.insert(Tabs.begin() + static_cast<std::ptrdiff_t>(to), std::move(moving));
    ActiveIndex = IndexOf(activeId);
    return true;
}

std::size_t PanelTabSet::MoveToGap(std::size_t from, std::size_t gap)
{
    if (from >= Tabs.size() || gap > Tabs.size())
        return npos;
    const std::size_t to = gap > from ? gap - 1 : gap;
    return Move(from, to) ? to : npos;
}

bool PanelTabSet::Activate(std::size_t index)
{
    if (index >= Tabs.size())
        return false;
    ActiveIndex = index;
    return true;
}

void PanelTabSet::Replace(std::vector<TabRecord> records, std::size_t active)
{
    if (NextId >= UINT32_MAX - (std::max)(size_t{1}, (std::min)(records.size(), kMaxTabs))) return;
    DestinationSessionIdentity = std::make_shared<const unsigned char>(0);
    OrdinaryMruSeeded = false;
    OrdinaryMru = {};
    SuccessfulDestinations.clear();
    if (records.size() > kMaxTabs)
        records.resize(kMaxTabs);
    Tabs.clear();
    Closed.clear();
    for (TabRecord& record : records)
    {
        record.Id = TakeId();
        if (!record.Id) break;
        record.Lifetime = record.Id;
        Tabs.push_back(std::move(record));
    }
    if (Tabs.empty())
    {
        TabRecord first;
        first.Id = TakeId(); first.Lifetime = first.Id;
        Tabs.push_back(first);
    }
    ActiveIndex = active < Tabs.size() ? active : 0;
}

namespace
{

std::wstring TrimSeparators(std::wstring path)
{
    while (path.size() > 1 && (path.back() == L'\\' || path.back() == L'/'))
        path.pop_back();
    return path;
}

std::wstring LastPart(const std::wstring& text)
{
    const std::wstring path = TrimSeparators(text);
    const std::size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? path : path.substr(slash + 1);
}

bool IsDriveRoot(const std::wstring& path)
{
    return (path.size() == 2 || path.size() == 3) && path[1] == L':' &&
           (path.size() == 2 || path[2] == L'\\' || path[2] == L'/');
}

}

std::wstring DisplayTitle(const TabRecord& record, const std::wstring& filesTitle)
{
    if (!record.Title.empty())
        return record.Title;
    switch (record.Kind)
    {
    case LocationKind::Disk:
    {
        if (record.Primary.empty())
            return std::wstring();
        if (IsDriveRoot(record.Primary))
            return record.Primary.substr(0, 2) + L"\\";
        const std::wstring title = LastPart(record.Primary);
        return title.empty() ? record.Primary : title;
    }
    case LocationKind::Archive:
    {
        std::wstring title = LastPart(record.Primary);
        const std::wstring inner = LastPart(record.Secondary);
        if (!inner.empty())
            title += L" \u203A " + inner;
        return title;
    }
    case LocationKind::PluginFS:
    {
        const std::wstring inner = LastPart(record.Secondary);
        return inner.empty() ? record.Primary + L":" : record.Primary + L": " + inner;
    }
    }
    return std::wstring();
}

std::wstring ArchiveLocationPath(const std::wstring& file, const std::wstring& inner, wchar_t separator)
{
    const auto first = inner.find_first_not_of(L"\\/");
    if (first == std::wstring::npos)
        return file;
    std::wstring path = separator == L'\\' ? TrimSeparators(file) : file;
    if (!path.empty() && path.back() != separator)
        path += separator;
    for (size_t i = first; i < inner.size(); ++i)
        path += inner[i] == L'\\' || inner[i] == L'/' ? separator : inner[i];
    return path;
}

std::wstring FullLocation(const TabRecord& record, wchar_t separator)
{
    switch (record.Kind)
    {
    case LocationKind::Disk:
        return record.Primary;
    case LocationKind::Archive:
        return ArchiveLocationPath(record.Primary, record.Secondary, separator);
    case LocationKind::PluginFS:
        return record.Primary + L":" + record.Secondary;
    }
    return std::wstring();
}

bool ColorFromDialogCommand(int command, int focusedControl, int firstButton, int okCommand, TabColor& color)
{
    const auto button = [firstButton](int control) { return control >= firstButton && control < firstButton + kTabColorCount; };
    const int picked = button(command) ? command : command == okCommand && button(focusedControl) ? focusedControl : -1;
    if (picked < 0)
        return false;
    color = static_cast<TabColor>(picked - firstButton);
    return true;
}

bool ShadesFor(TabColor color, bool dark, TabColorShades& shades)
{
    using ui::ColorRgb;
    static constexpr std::uint32_t lightTint[] = {ColorRgb(0xf9, 0xd9, 0xdd), ColorRgb(0xf6, 0xdf, 0xc6), ColorRgb(0xf5, 0xe8, 0xb3), ColorRgb(0xd6, 0xea, 0xd9),
                                                  ColorRgb(0xce, 0xe9, 0xe7), ColorRgb(0xd5, 0xe5, 0xfa), ColorRgb(0xe3, 0xd9, 0xf5), ColorRgb(0xf0, 0xd9, 0xeb)};
    static constexpr std::uint32_t lightLine[] = {ColorRgb(0xae, 0x30, 0x42), ColorRgb(0xa6, 0x5a, 0x15), ColorRgb(0x8a, 0x6b, 0x00), ColorRgb(0x24, 0x74, 0x3a),
                                                  ColorRgb(0x00, 0x74, 0x6a), ColorRgb(0x24, 0x69, 0xb0), ColorRgb(0x75, 0x45, 0xb3), ColorRgb(0x9e, 0x3e, 0x87)};
    static constexpr std::uint32_t darkTint[] = {ColorRgb(0x64, 0x38, 0x3e), ColorRgb(0x61, 0x45, 0x2e), ColorRgb(0x58, 0x4e, 0x29), ColorRgb(0x31, 0x4f, 0x3a),
                                                 ColorRgb(0x28, 0x50, 0x4d), ColorRgb(0x30, 0x4c, 0x70), ColorRgb(0x4c, 0x3d, 0x66), ColorRgb(0x60, 0x3e, 0x56)};
    static constexpr std::uint32_t darkLine[] = {ColorRgb(0xff, 0x92, 0x9f), ColorRgb(0xff, 0xb2, 0x70), ColorRgb(0xed, 0xce, 0x65), ColorRgb(0x88, 0xd2, 0x9a),
                                                 ColorRgb(0x6e, 0xd5, 0xc7), ColorRgb(0x92, 0xbf, 0xff), ColorRgb(0xc6, 0xa6, 0xff), ColorRgb(0xef, 0xa2, 0xd6)};
    const int index = static_cast<int>(color) - 1;
    if (index < 0 || index >= kTabColorCount - 1)
        return false;
    shades.Tint = dark ? darkTint[index] : lightTint[index];
    shades.Line = dark ? darkLine[index] : lightLine[index];
    shades.Text = dark ? ColorRgb(0xf2, 0xf2, 0xf2) : ColorRgb(0x1c, 0x1c, 0x1c);
    return true;
}

namespace
{
    constexpr size_t Utf16Units(wchar_t ch)
    {
        if constexpr (sizeof(wchar_t) > 2)
            return static_cast<std::uint32_t>(ch) > 0xffffu ? 2 : 1;
        return 1;
    }

std::wstring EncodeNames(const std::vector<std::wstring>& names)
{
    std::wstring value;
    for (const auto& name : names)
    {
        size_t units = name.size();
        if constexpr (sizeof(wchar_t) > 2)
            for (const auto ch : name)
                units += Utf16Units(ch) - 1;
        value += std::to_wstring(units) + L":" + name;
    }
    return value;
}
std::vector<std::wstring> DecodeNames(const std::wstring& value)
{
    std::vector<std::wstring> names;
    size_t at = 0;
    while (at < value.size())
    {
        size_t count = 0, digits = 0;
        while (at < value.size() && value[at] >= L'0' && value[at] <= L'9')
        {
            const size_t digit = value[at++] - L'0';
            if (count > (SIZE_MAX - digit) / 10)
                return {};
            count = count * 10 + digit; ++digits;
        }
        if (!digits || at == value.size() || value[at++] != L':')
            return {};
        const auto start = at;
        while (count != 0)
        {
            if (at == value.size() || Utf16Units(value[at]) > count)
                return {};
            count -= Utf16Units(value[at++]);
        }
        names.emplace_back(value.substr(start, at - start));
    }
    return names;
}
}

TabValues Encode(const TabRecord& record)
{
    TabValues values;
    values.Numbers[kTabValueKind] = static_cast<std::uint32_t>(record.Kind);
    values.Numbers[kTabValueSchema] = 2;
    if (record.TreeModeEntry || record.TreeModeReturn || record.ReturnAnchor || record.BeforeTree)
    {
        std::vector<std::wstring> mode{L"1", std::to_wstring(record.TreeModeEntry), std::to_wstring(record.TreeModeReturn),
            std::to_wstring(record.ReturnAnchor), record.TreeModeCompanion ? L"1" : L"0", record.TreeModeCleanup ? L"1" : L"0",
            record.BeforeTree ? L"1" : L"0"};
        if (record.BeforeTree)
        {
            const auto& before = *record.BeforeTree;
            mode.insert(mode.end(), {before.ShowFolders ? L"1" : L"0", std::to_wstring(before.ViewTemplate),
                std::to_wstring(before.SortType), before.ReverseSort ? L"1" : L"0", before.FilterEnabled ? L"1" : L"0",
                before.Filter, before.Folder});
        }
        values.Strings[kTabValueTreeMode] = EncodeNames(mode);
    }
    values.Numbers[kTabValuePresentation] = record.Role == TabRole::Tree ? 1 : 0;
    values.Numbers[kTabValueShowFolders] = record.ShowFolders ? 1 : 0;
    values.Numbers[kTabValueMarker] = record.SyncMarker;
    if (record.PairKey) values.Strings[kTabValueLink] = std::to_wstring(record.PairKey);
    if (!record.ExpandedFolders.empty()) values.Strings[kTabValueExpansion] = EncodeNames(record.ExpandedFolders);
    if (!record.TreeTopFolder.empty()) values.Strings[kTabValueTreeTop] = record.TreeTopFolder;
    if (!record.SelectedNames.empty()) values.Strings[kTabValueSelection] = EncodeNames(record.SelectedNames);
    if (record.PendingLocation && record.PairKey)
    {
        values.Numbers[kTabValuePendingKind] = static_cast<std::uint32_t>(record.PendingLocation->Kind);
        values.Strings[kTabValuePendingPath] = record.PendingLocation->Primary;
        values.Strings[kTabValuePendingInner] = record.PendingLocation->Secondary;
    }
    values.Strings[kTabValuePath] = record.Primary;
    if (!record.Secondary.empty())
        values.Strings[kTabValueInner] = record.Secondary;
    values.Numbers[kTabValueView] = static_cast<std::uint32_t>(record.ViewTemplate);
    values.Numbers[kTabValueSort] = static_cast<std::uint32_t>(record.SortType);
    values.Numbers[kTabValueReverse] = record.ReverseSort ? 1 : 0;
    values.Numbers[kTabValueFilterEnabled] = record.FilterEnabled ? 1 : 0;
    if (!record.Filter.empty())
        values.Strings[kTabValueFilter] = record.Filter;
    if (!record.FocusedName.empty())
        values.Strings[kTabValueFocus] = record.FocusedName;
    values.Numbers[kTabValueTop] = static_cast<std::uint32_t>(record.TopIndex < 0 ? 0 : record.TopIndex);
    if (!record.Title.empty())
        values.Strings[kTabValueTitle] = record.Title;
    if (record.Locked)
        values.Numbers[kTabValueLocked] = 1;
    if (record.LightColor != TabColor::Default)
        values.Numbers[kTabValueLightColor] = static_cast<std::uint32_t>(record.LightColor);
    if (record.DarkColor != TabColor::Default)
        values.Numbers[kTabValueDarkColor] = static_cast<std::uint32_t>(record.DarkColor);
    return values;
}

bool Decode(const TabValues& values, int viewTemplateCount, int maxSortType, TabRecord& record)
{
    record = TabRecord();
    auto number = [&](const wchar_t* name, std::uint32_t fallback)
    {
        const auto found = values.Numbers.find(name);
        return found == values.Numbers.end() ? fallback : found->second;
    };
    auto text = [&](const wchar_t* name) {
        const auto found = values.Strings.find(name);
        return found == values.Strings.end() ? std::wstring() : found->second;
    };
    const auto kind = number(kTabValueKind, 0);
    if (kind > static_cast<std::uint32_t>(LocationKind::PluginFS))
        return false;
    record.Kind = static_cast<LocationKind>(kind);
    record.Primary = text(kTabValuePath);
    if (record.Primary.empty())
        return false;
    const bool legacy = values.Numbers.find(kTabValueSchema) == values.Numbers.end();
    const bool current = number(kTabValueSchema, 0) == 2;
    const auto role = legacy ? number(kTabValueRole, 0) : current ? number(kTabValuePresentation, 0)
                                                                  : 0;
    record.DecodedSchema = legacy ? 1 : current ? 2 : 0;
    record.LegacyRole = legacy ? static_cast<int>(role) : 0;
    const bool drivePath = record.Primary.size() >= 3 &&
                           ((record.Primary[0] >= L'A' && record.Primary[0] <= L'Z') || (record.Primary[0] >= L'a' && record.Primary[0] <= L'z')) &&
                           record.Primary[1] == L':' && (record.Primary[2] == L'\\' || record.Primary[2] == L'/');
    const bool posixPath = NativePathFlavor() == PathFlavor::Posix && record.Primary.front() == L'/' &&
                           (record.Primary.size() == 1 || record.Primary[1] != L'/');
    record.Role = role == 1 && record.Kind == LocationKind::Disk && (drivePath || posixPath) ? TabRole::Tree : TabRole::Browser;
    record.ShowFolders = legacy ? role != 2 : current ? number(kTabValueShowFolders, 1) != 0 : true;
    const auto key = text(legacy ? kTabValuePair : kTabValueLink);
    if ((current && role <= 1 && (role != 1 || record.Role == TabRole::Tree)) ||
        (legacy && ((role == 1 && record.Role == TabRole::Tree) || (role == 2 && record.Kind == LocationKind::Disk))))
    {
        std::uint64_t parsed = 0;
        bool valid = !key.empty();
        for (const auto digit : key)
        {
            if (digit < L'0' || digit > L'9' || parsed > (UINT64_MAX - (digit - L'0')) / 10)
            { valid = false; break; }
            parsed = parsed * 10 + digit - L'0';
        }
        if (valid && parsed != UINT64_MAX) record.PairKey = parsed;
    }
    record.Secondary = text(kTabValueInner);
    if (current || legacy)
    {
        record.ExpandedFolders = DecodeNames(text(kTabValueExpansion));
        record.TreeTopFolder = text(kTabValueTreeTop);
        record.SelectedNames = DecodeNames(text(kTabValueSelection));
    }
    const auto marker = number(kTabValueMarker, 0);
    record.SyncMarker = current && marker <= 32 ? marker : 0;
    const auto pending = text(kTabValuePendingPath);
    const auto pendingKind = number(kTabValuePendingKind, 0xffffffffUL);
    if (current && record.PairKey && !pending.empty() && pendingKind <= static_cast<std::uint32_t>(LocationKind::PluginFS))
        record.PendingLocation = PanelLocation{static_cast<LocationKind>(pendingKind), pending, text(kTabValuePendingInner)};
    const auto view = number(kTabValueView, 2);
    record.ViewTemplate = viewTemplateCount > 0 && view < static_cast<std::uint32_t>(viewTemplateCount) ? static_cast<int>(view) : 2;
    if (viewTemplateCount > 0 && record.ViewTemplate >= viewTemplateCount)
        record.ViewTemplate = 0;
    const auto sort = number(kTabValueSort, 0);
    record.SortType = sort <= static_cast<std::uint32_t>(maxSortType) ? static_cast<int>(sort) : 0;
    record.ReverseSort = number(kTabValueReverse, 0) != 0;
    record.FilterEnabled = number(kTabValueFilterEnabled, 0) != 0;
    record.Filter = text(kTabValueFilter);
    record.FocusedName = text(kTabValueFocus);
    const auto top = number(kTabValueTop, 0);
    record.TopIndex = top > 0x7fffffffUL ? 0 : static_cast<int>(top);
    record.Title = text(kTabValueTitle);
    record.Locked = number(kTabValueLocked, 0) != 0;
    const auto color = [&](const wchar_t* name)
    {
        const auto value = number(name, 0);
        return value < static_cast<std::uint32_t>(kTabColorCount) ? static_cast<TabColor>(value) : TabColor::Default;
    };
    record.LightColor = color(kTabValueLightColor);
    record.DarkColor = color(kTabValueDarkColor);
    if (current)
    {
        const auto mode = DecodeNames(text(kTabValueTreeMode));
        std::vector<std::uint64_t> numbers;
        bool valid = (mode.size() == 7 || mode.size() == 14) && mode[0] == L"1";
        const auto count = mode.size() == 14 ? 12u : 7u;
        for (size_t i = 1; valid && i < count; ++i)
        {
            std::uint64_t value = 0;
            valid = !mode[i].empty();
            for (const auto digit : mode[i])
            {
                if (digit < L'0' || digit > L'9' || value > (UINT64_MAX - (digit - L'0')) / 10)
                { valid = false; break; }
                value = value * 10 + digit - L'0';
            }
            if (value == UINT64_MAX) valid = false;
            numbers.push_back(value);
        }
        if (valid)
        {
            valid = numbers[3] <= 1 && numbers[4] <= 1 && numbers[5] <= 1 &&
                    ((mode.size() == 14) == (numbers[5] == 1)) &&
                    (numbers[0] || (!numbers[1] && !numbers[3] && !numbers[4])) &&
                    (!numbers[4] || numbers[3]) && (!numbers[3] || !numbers[1]);
            if (mode.size() == 14)
                valid = valid && record.Role == TabRole::Tree && !mode[13].empty() && numbers[6] <= 1 && numbers[7] < static_cast<unsigned>(viewTemplateCount) &&
                        numbers[8] <= static_cast<unsigned>(maxSortType) && numbers[9] <= 1 && numbers[10] <= 1;
        }
        if (valid)
        {
            record.TreeModeEntry = numbers[0]; record.TreeModeReturn = numbers[1]; record.ReturnAnchor = numbers[2];
            record.TreeModeCompanion = numbers[3] != 0; record.TreeModeCleanup = numbers[4] != 0;
            if (mode.size() == 14 && record.Role == TabRole::Tree)
                record.BeforeTree = FilesTabPreferences{numbers[6] != 0, static_cast<int>(numbers[7]), static_cast<int>(numbers[8]),
                    numbers[9] != 0, numbers[10] != 0, mode[12], mode[13]};
        }
    }
    record.Dormant = true;
    return true;
}

StripLayout LayOutStrip(const std::vector<int>& preferred, std::size_t active, const StripMetrics& metrics)
{
    StripLayout layout;
    const std::size_t count = preferred.size();
    layout.Slots.resize(count);
    StripMetrics space = metrics;
    const int reserved = metrics.NewTabWidth + (count ? (std::max)(0, metrics.OverflowWidth) : 0);
    if (metrics.NewTabWidth > 0 && metrics.Available >= reserved)
    {
        layout.NewTab = true;
        layout.NewTabLeft = metrics.Available - metrics.NewTabWidth;
        space.Available = metrics.Available - metrics.NewTabWidth;
    }
    if (count == 0 || space.Available <= 0)
        return layout;
    if (active >= count)
        active = 0;
    const int minWidth = (std::max)(1, metrics.MinWidth);
    const int maxWidth = (std::max)(minWidth, metrics.MaxWidth);

    std::vector<int> widths(count);
    long long total = 0;
    for (std::size_t i = 0; i < count; ++i)
    {
        widths[i] = (std::min)(maxWidth, (std::max)(minWidth, preferred[i]));
        total += widths[i];
    }

    if (total > space.Available)
    {
        const int even = static_cast<int>(space.Available / static_cast<long long>(count));
        if (even >= minWidth)
        {
            for (int& width : widths)
                width = (std::min)(width, even);
            total = 0;
            for (int width : widths)
                total += width;
        }
        else
        {
            layout.Overflow = true;
            const int room = (std::max)(0, space.Available - space.OverflowWidth);
            std::size_t visible = static_cast<std::size_t>(room / minWidth);
            if (visible > count)
                visible = count;
            std::size_t first = active + 1 > visible ? active + 1 - visible : 0;
            if (first + visible > count)
                first = count - visible;
            int x = 0;
            for (std::size_t i = first; i < first + visible; ++i)
            {
                layout.Slots[i].Visible = true;
                layout.Slots[i].Left = x;
                x += minWidth;
                layout.Slots[i].Right = x;
            }
            layout.OverflowLeft = (std::max)(x, room);
            return layout;
        }
    }

    int x = 0;
    for (std::size_t i = 0; i < count; ++i)
    {
        layout.Slots[i].Visible = true;
        layout.Slots[i].Left = x;
        x += widths[i];
        layout.Slots[i].Right = x;
    }
    return layout;
}

std::size_t DropGapAt(const StripLayout& layout, int x)
{
    std::size_t gap = 0;
    for (std::size_t i = 0; i < layout.Slots.size(); ++i)
    {
        const auto& slot = layout.Slots[i];
        if (!slot.Visible)
            continue;
        if (x < (slot.Left + slot.Right) / 2)
            return i;
        gap = i + 1;
    }
    return gap;
}

std::wstring NewTabButtonLabel(const std::wstring& menuText)
{
    std::wstring text = menuText.substr(0, menuText.find(L'	'));
    const std::size_t open = text.size() >= 4 ? text.size() - 4 : std::wstring::npos;
    if (open != std::wstring::npos && text[open] == L'(' && text[open + 1] == L'&' && text[open + 3] == L')')
    {
        text.erase(open);
        while (!text.empty() && text.back() == L' ')
            text.pop_back();
    }
    std::wstring label;
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        if (text[i] != L'&')
            label += text[i];
        else if (i + 1 < text.size() && text[i + 1] == L'&')
            label += text[++i];
    }
    return label;
}

StripHit HitTestStrip(const StripLayout& layout, int x)
{
    StripHit hit;
    for (std::size_t i = 0; i < layout.Slots.size(); ++i)
    {
        const auto& slot = layout.Slots[i];
        if (slot.Visible && x >= slot.Left && x < slot.Right)
        {
            hit.Kind = StripHitKind::Tab;
            hit.Index = i;
            return hit;
        }
    }
    if (layout.NewTab && x >= layout.NewTabLeft)
        hit.Kind = StripHitKind::NewTab;
    else if (layout.Overflow && x >= layout.OverflowLeft)
        hit.Kind = StripHitKind::Overflow;
    return hit;
}

}
