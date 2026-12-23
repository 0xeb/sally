// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtDriveBarVolumes.h"

#include "common/ui/DriveBarSpec.h"

#include <cwctype>

namespace sally::qt
{
namespace
{
constexpr int kRemovable = 2, kFixed = 3, kRemote = 4, kCdRom = 5;

int DriveTypeOf(VolumeKind kind)
{
    switch (kind)
    {
    case VolumeKind::Removable: return kRemovable;
    case VolumeKind::Network: return kRemote;
    case VolumeKind::Optical: return kCdRom;
    default: return kFixed;
    }
}

wchar_t Fold(PathFlavor flavor, wchar_t c)
{
    return flavor == PathFlavor::Windows ? static_cast<wchar_t>(std::towlower(c)) : c;
}

size_t Holds(PathFlavor flavor, const std::wstring& volume, const std::wstring& path)
{
    const std::wstring root = PathTrimTrailingSeparators(flavor, volume);
    if (root.empty() || path.size() < root.size())
        return 0;
    for (size_t i = 0; i < root.size(); i++)
        if (Fold(flavor, root[i]) != Fold(flavor, path[i]))
            return 0;
    const bool boundary = path.size() == root.size() || IsPathSeparator(flavor, root.back()) ||
                          IsPathSeparator(flavor, path[root.size()]);
    return boundary ? root.size() : 0;
}
}

std::vector<QtDriveBarSpec::Item> DriveBarItemsFromVolumes(const std::vector<VolumeEntry>& volumes,
                                                           const std::wstring& currentPath, PathFlavor flavor,
                                                           const std::wstring& localDisk)
{
    std::vector<QtDriveBarSpec::Item> items;
    size_t best = 0, bestIndex = volumes.size();
    for (size_t i = 0; i < volumes.size(); i++)
    {
        const VolumeEntry& v = volumes[i];
        QtDriveBarSpec::Item item;
        if (flavor == PathFlavor::Windows)
        {
            item.text = v.path.substr(0, 1);
            item.name = v.path.substr(0, 2);
            item.description = v.label.empty() ? item.name : v.label + L" (" + item.name + L")";
        }
        else
        {
            item.text = v.kind == VolumeKind::SystemRoot ? L"/" : v.kind == VolumeKind::Home ? L"~" : v.label;
            if (item.text.empty())
                item.text = PathLeaf(flavor, v.path);
            item.name = v.path;
            item.description = v.fileSystem.empty() ? v.path : v.path + L" (" + v.fileSystem + L")";
        }
        item.driveType = DriveTypeOf(v.kind);
        item.holdsWindows = flavor == PathFlavor::Windows && v.kind == VolumeKind::SystemRoot;
        item.menuText = item.text + L"\t" + item.description;
        if (flavor == PathFlavor::Windows && (v.kind == VolumeKind::Fixed || v.kind == VolumeKind::SystemRoot))
        {
            const std::wstring name = !v.label.empty() ? v.label : localDisk;
            item.menuText = name.empty() ? item.text : item.text + L"\t" + name;
        }
        item.root = v.path;
        const size_t held = Holds(flavor, v.path, currentPath);
        if (held > best)
        {
            best = held;
            bestIndex = i;
        }
        items.push_back(std::move(item));
    }
    if (bestIndex < items.size())
        items[bestIndex].checked = true;
    return items;
}

std::vector<QtDriveBarSpec::Item> DriveItemsShown(const std::vector<QtDriveBarSpec::Item>& volumes,
                                                  const ConfigChangeDriveValues& config, PathFlavor flavor)
{
    std::vector<int> letters;
    for (const QtDriveBarSpec::Item& item : volumes)
    {
        int letter = -1;
        if (flavor == PathFlavor::Windows && !item.separator && item.name.size() == 2 && item.name[1] == L':')
        {
            const wchar_t c = static_cast<wchar_t>(std::towlower(item.name[0]));
            if (c >= L'a' && c <= L'z')
                letter = c - L'a';
        }
        letters.push_back(letter);
    }
    std::vector<QtDriveBarSpec::Item> items;
    for (int index : ConfigChangeDriveLayout(letters, config.visibleDrives, config.separatedDrives))
    {
        if (index >= 0)
            items.push_back(volumes[static_cast<size_t>(index)]);
        else
        {
            QtDriveBarSpec::Item separator;
            separator.separator = true;
            items.push_back(separator);
        }
    }
    return items;
}

std::vector<QtDriveBarSpec::Item> DriveBarItemsShown(const std::vector<QtDriveBarSpec::Item>& drives,
                                                     const ConfigChangeDriveValues& config,
                                                     const QtDriveBarSpec::Item& documents)
{
    std::vector<QtDriveBarSpec::Item> items = drives;
    if (config.showMyDoc)
    {
        if (!items.empty() && !items.back().separator)
        {
            QtDriveBarSpec::Item separator;
            separator.separator = true;
            items.push_back(separator);
        }
        items.push_back(documents);
    }
    return items;
}

std::wstring DriveMenuRowText(const QtDriveBarSpec::Item& item, const std::wstring& freeSpace)
{
    const bool showsFree = item.driveType == static_cast<int>(DriveKind::Fixed) ||
                           item.driveType == static_cast<int>(DriveKind::RamDisk);
    if (!showsFree || freeSpace.empty() || item.separator || item.root.empty())
        return item.menuText;
    const bool named = item.menuText.find(L'\t') != std::wstring::npos;
    return item.menuText + (named ? L"\t" : L"\t\t") + freeSpace;
}

StockIcon DriveBarIconIdForPath(const std::vector<QtDriveBarSpec::Item>& items, const std::wstring& path, PathFlavor flavor)
{
    const int holder = DriveBarHolderIndex(items, path, flavor);
    if (holder < 0)
        return DriveBarDriveIcon(DriveKind::Fixed, true, false);
    const QtDriveBarSpec::Item& item = items[static_cast<size_t>(holder)];
    return DriveBarDriveIcon(static_cast<DriveKind>(item.driveType), true, item.holdsWindows);
}

int DriveBarHolderIndex(const std::vector<QtDriveBarSpec::Item>& items, const std::wstring& path, PathFlavor flavor)
{
    size_t best = 0;
    int index = -1;
    for (size_t i = 0; i < items.size(); i++)
    {
        if (items[i].separator || items[i].name.empty())
            continue;
        const size_t held = Holds(flavor, items[i].name, path);
        if (held > best)
        {
            best = held;
            index = static_cast<int>(i);
        }
    }
    return index;
}
}
