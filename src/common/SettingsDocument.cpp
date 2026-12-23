// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SettingsDocument.h"

#include "ConfigVersionConversions.h"
#include "HistoryList.h"
#include "MainConfigValues.h"

#include <algorithm>

namespace sally::config
{
namespace
{
bool ReadFlag(IRegistry& registry, HKEY key, const wchar_t* name, bool& value)
{
    DWORD raw = 0;
    if (!registry.GetDWord(key, name, raw).success)
        return false;
    value = raw != 0;
    return true;
}

bool ReadInt(IRegistry& registry, HKEY key, const wchar_t* name, int& value)
{
    DWORD raw = 0;
    if (!registry.GetDWord(key, name, raw).success)
        return false;
    value = static_cast<int>(raw);
    return true;
}

void WriteFlag(IRegistry& registry, HKEY key, const wchar_t* name, bool value)
{
    registry.SetDWord(key, name, value ? 1u : 0u);
}

void WriteInt(IRegistry& registry, HKEY key, const wchar_t* name, int value)
{
    registry.SetDWord(key, name, static_cast<DWORD>(value));
}
} // namespace

void ReadGeneralSettings(IRegistry& registry, HKEY configKey, ConfigGeneralValues& values)
{
    if (configKey == nullptr)
        return;
    ReadFlag(registry, configKey, SalConfigSaveOnExit, values.autoSave);
    ReadFlag(registry, configKey, L"Clear Readonly Attribute", values.clearReadOnly);
    ReadFlag(registry, configKey, L"Only One Instance", values.onlyOneInstance);
    ReadFlag(registry, configKey, L"Use Speeker Beep", values.minBeepWhenDone);
    ReadFlag(registry, configKey, L"Close Shell Window", values.closeShell);
    ReadFlag(registry, configKey, L"Use Time Resolution", values.useTimeResolution);
    ReadInt(registry, configKey, L"Time Resolution", values.timeResolution);
    ReadFlag(registry, configKey, L"Ignore DST Shifts", values.ignoreDstShifts);
    ReadFlag(registry, configKey, L"Quick Rename Select All", values.quickRenameSelectAll);
    ReadFlag(registry, configKey, L"Edit New File Select All", values.editNewSelectAll);
    ReadFlag(registry, configKey, L"Netware Fast Dir Move", values.netwareFastDirMove);
    ReadFlag(registry, configKey, L"Async Copy Alg On Network", values.useAsyncCopyAlg);
    ReadFlag(registry, configKey, L"Reload Environment Variables", values.reloadEnvVariables);
    ReadFlag(registry, configKey, L"Suggest Path Names", values.suggestPathNames);
    if (ReadInt(registry, configKey, L"Update Check Mode", values.updateCheckMode) &&
        !ConfigGeneralKnownUpdateMode(values.updateCheckMode))
    {
        values.updateCheckMode = 0;
    }
}

void WriteGeneralSettings(IRegistry& registry, HKEY configKey, const ConfigGeneralValues& values)
{
    if (configKey == nullptr)
        return;
    WriteFlag(registry, configKey, SalConfigSaveOnExit, values.autoSave);
    WriteFlag(registry, configKey, L"Clear Readonly Attribute", values.clearReadOnly);
    WriteFlag(registry, configKey, L"Only One Instance", values.onlyOneInstance);
    WriteFlag(registry, configKey, L"Use Speeker Beep", values.minBeepWhenDone);
    WriteFlag(registry, configKey, L"Close Shell Window", values.closeShell);
    WriteFlag(registry, configKey, L"Use Time Resolution", values.useTimeResolution);
    WriteInt(registry, configKey, L"Time Resolution", values.timeResolution);
    WriteFlag(registry, configKey, L"Ignore DST Shifts", values.ignoreDstShifts);
    WriteFlag(registry, configKey, L"Quick Rename Select All", values.quickRenameSelectAll);
    WriteFlag(registry, configKey, L"Edit New File Select All", values.editNewSelectAll);
    WriteFlag(registry, configKey, L"Netware Fast Dir Move", values.netwareFastDirMove);
    WriteFlag(registry, configKey, L"Async Copy Alg On Network", values.useAsyncCopyAlg);
    WriteFlag(registry, configKey, L"Reload Environment Variables", values.reloadEnvVariables);
    WriteFlag(registry, configKey, L"Suggest Path Names", values.suggestPathNames);
    WriteInt(registry, configKey, L"Update Check Mode", values.updateCheckMode);
}

void ReadPanelsSettings(IRegistry& registry, HKEY configKey, ConfigPanelsValues& values)
{
    if (configKey == nullptr)
        return;
    ReadFlag(registry, configKey, L"Hide Hidden and System Files and Directories", values.hideHiddenSystem);
    ReadFlag(registry, configKey, L"Select/Deselect Directories", values.includeDirs);
    if (ReadInt(registry, configKey, L"File Name Format", values.fileNameFormat))
        values.fileNameFormat = ConfigPanelsLoadedNameFormat(values.fileNameFormat);
    ReadInt(registry, configKey, L"Size Format", values.sizeFormat);
    ReadFlag(registry, configKey, L"Quick Search Enter Alt", values.quickSearchEnterAlt);
    ReadFlag(registry, configKey, L"Use Shift For GoTo HotPath", values.shiftForHotPaths);
    ReadFlag(registry, configKey, L"Primary Context Menu", values.primaryContextMenu);
    ReadFlag(registry, configKey, L"Click to Quick Rename", values.clickQuickRename);
    ReadFlag(registry, configKey, L"Use DragDrop Min Time", values.useDragDropMinTime);
    ReadInt(registry, configKey, L"DragDrop Min Time", values.dragDropMinTime);
    ReadFlag(registry, configKey, L"Sort Uses Locale", values.sortUsesLocale);
    ReadFlag(registry, configKey, L"Sort Detects Numbers", values.sortDetectNumbers);
    ReadFlag(registry, configKey, L"Sort Newer On Top", values.sortNewerOnTop);
    ReadFlag(registry, configKey, L"Sort Dirs By Name", values.sortDirsByName);
    ReadFlag(registry, configKey, L"Sort Dirs By Ext", values.sortDirsByExt);
}

void WritePanelsSettings(IRegistry& registry, HKEY configKey, const ConfigPanelsValues& values)
{
    if (configKey == nullptr)
        return;
    WriteFlag(registry, configKey, L"Hide Hidden and System Files and Directories", values.hideHiddenSystem);
    WriteFlag(registry, configKey, L"Select/Deselect Directories", values.includeDirs);
    WriteInt(registry, configKey, L"File Name Format", values.fileNameFormat);
    WriteInt(registry, configKey, L"Size Format", values.sizeFormat);
    WriteFlag(registry, configKey, L"Quick Search Enter Alt", values.quickSearchEnterAlt);
    WriteFlag(registry, configKey, L"Use Shift For GoTo HotPath", values.shiftForHotPaths);
    WriteFlag(registry, configKey, L"Primary Context Menu", values.primaryContextMenu);
    WriteFlag(registry, configKey, L"Click to Quick Rename", values.clickQuickRename);
    WriteFlag(registry, configKey, L"Use DragDrop Min Time", values.useDragDropMinTime);
    WriteInt(registry, configKey, L"DragDrop Min Time", values.dragDropMinTime);
    WriteFlag(registry, configKey, L"Sort Uses Locale", values.sortUsesLocale);
    WriteFlag(registry, configKey, L"Sort Detects Numbers", values.sortDetectNumbers);
    WriteFlag(registry, configKey, L"Sort Newer On Top", values.sortNewerOnTop);
    WriteFlag(registry, configKey, L"Sort Dirs By Name", values.sortDirsByName);
    WriteFlag(registry, configKey, L"Sort Dirs By Ext", values.sortDirsByExt);
}

void ReadAppearanceSettings(IRegistry& registry, HKEY configKey, ConfigAppearanceValues& values)
{
    if (configKey == nullptr)
        return;
    if (ReadInt(registry, configKey, L"Theme mode", values.themeMode))
        values.themeMode = ConfigNormalizeThemeMode(values.themeMode);
    ReadFlag(registry, configKey, L"Single Click", values.singleClick);
    ReadFlag(registry, configKey, L"Full Row Select", values.fullRowSelect);
    ReadFlag(registry, configKey, L"Full Row Highlight", values.fullRowHighlight);
    ReadFlag(registry, configKey, L"Use Icon Tincture", values.iconTincture);
    ReadFlag(registry, configKey, L"Show Panel Caption", values.panelCaption);
    ReadFlag(registry, configKey, L"Show Panel Zoom", values.panelZoom);
    values.panelFont = sally::configuration::ReadPanelFontSetting(registry, configKey);
    ReadInt(registry, configKey, L"Thumbnail Size", values.thumbnailSize);
    for (const auto& setting : Sally::Artwork::IdentitySettings(values.identity))
        ReadInt(registry, configKey, setting.first, *setting.second);
    Sally::Artwork::Normalize(values.identity);
    ReadFlag(registry, configKey, L"Enable Custom Icon Overlays", values.customOverlays);
    std::wstring disabled;
    if (registry.GetString(configKey, L"Disabled Custom Icon Overlays", disabled).success)
        values.disabledOverlays = disabled;
    std::wstring infoLine;
    if (registry.GetString(configKey, L"Information Line Content", infoLine).success)
        values.infoLineContent = infoLine;
}

void WriteAppearanceSettings(IRegistry& registry, HKEY configKey, const ConfigAppearanceValues& values)
{
    if (configKey == nullptr)
        return;
    WriteInt(registry, configKey, L"Theme mode", values.themeMode);
    WriteFlag(registry, configKey, L"Single Click", values.singleClick);
    WriteFlag(registry, configKey, L"Full Row Select", values.fullRowSelect);
    WriteFlag(registry, configKey, L"Full Row Highlight", values.fullRowHighlight);
    WriteFlag(registry, configKey, L"Use Icon Tincture", values.iconTincture);
    WriteFlag(registry, configKey, L"Show Panel Caption", values.panelCaption);
    WriteFlag(registry, configKey, L"Show Panel Zoom", values.panelZoom);
    WriteFlag(registry, configKey, L"Use Custom Panel Font", values.panelFont.custom);
    if (!(values.panelFont.font == sally::configuration::FontSetting().font)) // one was chosen, in use or not
        registry.SetString(configKey, L"Panel Font W", sally::viewer::FormatViewerFont(values.panelFont.font).c_str());
    WriteInt(registry, configKey, L"Thumbnail Size", values.thumbnailSize);
    Sally::Artwork::IdentityStyle identity = values.identity;
    for (const auto& setting : Sally::Artwork::IdentitySettings(identity))
        WriteInt(registry, configKey, setting.first, *setting.second);
    registry.SetString(configKey, L"Information Line Content", values.infoLineContent.c_str());
    WriteFlag(registry, configKey, L"Enable Custom Icon Overlays", values.customOverlays);
    registry.SetString(configKey, L"Disabled Custom Icon Overlays", values.disabledOverlays.c_str());
}

void ReadMainWindowSettings(IRegistry& registry, HKEY configKey, ConfigMainWindowValues& values)
{
    if (configKey == nullptr)
        return;
    ReadFlag(registry, configKey, L"Show Splash Screen", values.showSplashScreen);
    ReadFlag(registry, configKey, L"Status Area", values.statusArea);
    ReadFlag(registry, configKey, L"Title bar show path", values.titleBarShowPath);
    if (ReadInt(registry, configKey, L"Title bar mode", values.titleBarMode) &&
        (values.titleBarMode < 0 || values.titleBarMode > 2))
    {
        values.titleBarMode = 0;
    }
    ReadFlag(registry, configKey, L"Title bar prefix", values.useTitleBarPrefix);
    std::wstring prefix;
    if (registry.GetString(configKey, L"Title bar prefix text", prefix).success)
        values.titleBarPrefix = prefix;
}

void WriteMainWindowSettings(IRegistry& registry, HKEY configKey, const ConfigMainWindowValues& values)
{
    if (configKey == nullptr)
        return;
    WriteFlag(registry, configKey, L"Show Splash Screen", values.showSplashScreen);
    WriteFlag(registry, configKey, L"Status Area", values.statusArea);
    WriteFlag(registry, configKey, L"Title bar show path", values.titleBarShowPath);
    WriteInt(registry, configKey, L"Title bar mode", values.titleBarMode);
    WriteFlag(registry, configKey, L"Title bar prefix", values.useTitleBarPrefix);
    registry.SetString(configKey, L"Title bar prefix text", values.titleBarPrefix.c_str());
}

void ReadChangeDriveSettings(IRegistry& registry, HKEY configKey, ConfigChangeDriveValues& values)
{
    if (configKey == nullptr)
        return;
    ReadFlag(registry, configKey, L"Change Drive Show My Documents", values.showMyDoc);
    ReadFlag(registry, configKey, L"Change Drive Show Cloud Storages", values.cloudStorage);
    ReadFlag(registry, configKey, L"Change Drive Show Another", values.showAnother);
    ReadFlag(registry, configKey, L"Change Drive Network", values.showNet);
    DWORD mask = 0;
    if (registry.GetDWord(configKey, L"Visible Drives", mask).success)
        values.visibleDrives = mask;
    if (registry.GetDWord(configKey, L"Separated Drives", mask).success)
        values.separatedDrives = mask;
}

void WriteChangeDriveSettings(IRegistry& registry, HKEY configKey, const ConfigChangeDriveValues& values)
{
    if (configKey == nullptr)
        return;
    WriteFlag(registry, configKey, L"Change Drive Show My Documents", values.showMyDoc);
    WriteFlag(registry, configKey, L"Change Drive Show Cloud Storages", values.cloudStorage);
    WriteFlag(registry, configKey, L"Change Drive Show Another", values.showAnother);
    WriteFlag(registry, configKey, L"Change Drive Network", values.showNet);
    registry.SetDWord(configKey, L"Visible Drives", values.visibleDrives);
    registry.SetDWord(configKey, L"Separated Drives", values.separatedDrives);
}

void ReadRecycleSettings(IRegistry& registry, HKEY configKey, ConfigRecycleValues& values)
{
    if (configKey == nullptr)
        return;
    ReadInt(registry, configKey, L"Use Recycle Bin", values.useRecycleBin);
    std::wstring masks;
    if (registry.GetString(configKey, L"Use Recycle Bin For", masks).success)
        values.masks = masks;
}

void WriteRecycleSettings(IRegistry& registry, HKEY configKey, const ConfigRecycleValues& values)
{
    if (configKey == nullptr)
        return;
    WriteInt(registry, configKey, L"Use Recycle Bin", values.useRecycleBin);
    registry.SetString(configKey, L"Use Recycle Bin For", values.masks.c_str());
}

void ReadDrivesSettings(IRegistry& registry, HKEY root, HKEY configKey, DWORD configVersion,
                        bool caseInsensitivePaths,
                        const std::function<bool(std::wstring&)>& documentsDir,
                        ConfigDrivesValues& values)
{
    if (root != nullptr)
    {
        HKEY drivesKey = nullptr;
        if (registry.OpenKeyRead(root, ConfigDrivesKey, drivesKey).success)
        {
            for (const ConfigDrivesFlag& f : ConfigDrivesFlags)
            {
                DWORD raw = 0;
                if (registry.GetDWord(drivesKey, f.name, raw).success)
                    values.*f.value = raw != 0;
            }
            values.removableSimple = versions::DrvSpecRemovableSimple(configVersion, values.removableSimple);
            registry.CloseKey(drivesKey);
        }
    }
    if (configKey != nullptr)
    {
        registry.GetString(configKey, ConfigRescueName, values.rescue);
        DWORD myDocs = 0;
        if (registry.GetDWord(configKey, ConfigRescueIsMyDocsName, myDocs).success)
        {
            values.rescueIsMyDocs = myDocs != 0;
        }
        else
        {
            std::wstring documents;
            if (documentsDir && documentsDir(documents) &&
                ConfigDrivesSamePath(documents, values.rescue, caseInsensitivePaths))
            {
                values.rescueIsMyDocs = true;
                values.rescue.clear();
            }
            else
            {
                values.rescueIsMyDocs = false;
            }
        }
    }
}

void WriteDrivesSettings(IRegistry& registry, HKEY root, HKEY configKey, const ConfigDrivesValues& values)
{
    if (root != nullptr)
    {
        HKEY drivesKey = nullptr;
        if (registry.CreateKey(root, ConfigDrivesKey, drivesKey).success)
        {
            for (const ConfigDrivesFlag& f : ConfigDrivesFlags)
                registry.SetDWord(drivesKey, f.name, values.*f.value ? 1u : 0u);
            registry.CloseKey(drivesKey);
        }
    }
    if (configKey != nullptr)
    {
        registry.SetDWord(configKey, ConfigRescueIsMyDocsName, values.rescueIsMyDocs ? 1u : 0u);
        registry.SetString(configKey, ConfigRescueName, values.rescue.c_str());
    }
}

void ReadConfirmationsSettings(IRegistry& registry, HKEY configKey, ConfigConfirmationsValues& values)
{
    if (configKey == nullptr)
        return;
    HKEY confirmation = nullptr;
    if (!registry.OpenKeyRead(configKey, ConfigConfirmationKey, confirmation).success)
        return;
    for (const ConfigConfirmationItem& item : ConfigConfirmationItems)
    {
        DWORD raw = 0;
        if (registry.GetDWord(confirmation, item.profileName, raw).success)
            values.*item.value = raw != 0;
    }
    registry.CloseKey(confirmation);
}

void WriteConfirmationsSettings(IRegistry& registry, HKEY configKey, const ConfigConfirmationsValues& values)
{
    if (configKey == nullptr)
        return;
    HKEY confirmation = nullptr;
    if (!registry.CreateKey(configKey, ConfigConfirmationKey, confirmation).success)
        return;
    for (const ConfigConfirmationItem& item : ConfigConfirmationItems)
        registry.SetDWord(confirmation, item.profileName, values.*item.value ? 1u : 0u);
    registry.CloseKey(confirmation);
}

void ReadCompareDirsSettings(IRegistry& registry, HKEY configKey, PaneCompareDirsOptions& values)
{
    if (configKey == nullptr)
        return;
    ReadFlag(registry, configKey, L"Compare By Time", values.byTime);
    if (!ReadFlag(registry, configKey, L"Compare By Size", values.bySize))
        values.bySize = values.byTime;
    ReadFlag(registry, configKey, L"Compare By Content", values.byContent);
    ReadFlag(registry, configKey, L"Compare By Attr", values.byAttr);
    ReadFlag(registry, configKey, L"Compare By Subdirs", values.subdirs);
    ReadFlag(registry, configKey, L"Compare By Subdirs Attr", values.subdirsAttr);
    ReadFlag(registry, configKey, L"Compare One Panel Dirs", values.onePanelDirs);
    ReadFlag(registry, configKey, L"Compare More Options", values.moreOptions);
    ReadFlag(registry, configKey, L"Compare Ignore Files", values.ignoreFiles);
    ReadFlag(registry, configKey, L"Compare Ignore Dirs", values.ignoreDirs);
    registry.GetString(configKey, L"Compare Ignore Files Masks", values.ignoreFilesMasks);
    registry.GetString(configKey, L"Compare Ignore Dirs Masks", values.ignoreDirsMasks);
}

void WriteCompareDirsSettings(IRegistry& registry, HKEY configKey, const PaneCompareDirsOptions& values)
{
    if (configKey == nullptr)
        return;
    WriteFlag(registry, configKey, L"Compare By Time", values.byTime);
    WriteFlag(registry, configKey, L"Compare By Size", values.bySize);
    WriteFlag(registry, configKey, L"Compare By Content", values.byContent);
    WriteFlag(registry, configKey, L"Compare By Attr", values.byAttr);
    WriteFlag(registry, configKey, L"Compare By Subdirs", values.subdirs);
    WriteFlag(registry, configKey, L"Compare By Subdirs Attr", values.subdirsAttr);
    WriteFlag(registry, configKey, L"Compare One Panel Dirs", values.onePanelDirs);
    WriteFlag(registry, configKey, L"Compare More Options", values.moreOptions);
    WriteFlag(registry, configKey, L"Compare Ignore Files", values.ignoreFiles);
    WriteFlag(registry, configKey, L"Compare Ignore Dirs", values.ignoreDirs);
    registry.SetString(configKey, L"Compare Ignore Files Masks", values.ignoreFilesMasks.c_str());
    registry.SetString(configKey, L"Compare Ignore Dirs Masks", values.ignoreDirsMasks.c_str());
}

void ReadMakeFileListSettings(IRegistry& registry, HKEY configKey, PaneFileListKept& values)
{
    if (configKey == nullptr)
        return;
    values.history = SalReadHistoryList(registry, configKey, L"File List History W", PaneFileListHistorySize);
    values.history.erase(std::remove(values.history.begin(), values.history.end(), std::wstring()), values.history.end());
    if (values.history.empty())
        values.history.push_back(PaneFileListDefaultLine());
    DWORD d = 0;
    if (registry.GetDWord(configKey, L"Make File List Destination", d).success)
        values.destination = d <= 2 ? static_cast<int>(d) : 0;
    if (registry.GetDWord(configKey, L"Make File List Append", d).success)
        values.append = d != 0;
    registry.GetString(configKey, L"Make File List Name", values.fileName);
}

void WriteMakeFileListSettings(IRegistry& registry, HKEY configKey, const PaneFileListKept& values,
                               bool clearHistory)
{
    if (configKey == nullptr)
        return;
    SalWriteHistoryList(registry, configKey, L"File List History W", values.history, PaneFileListHistorySize, clearHistory);
    registry.SetString(configKey, L"Make File List Name", values.fileName.c_str());
    registry.SetDWord(configKey, L"Make File List Append", values.append ? 1u : 0u);
    registry.SetDWord(configKey, L"Make File List Destination", static_cast<DWORD>(values.destination));
}

bool ReadFindIgnoreSettings(IRegistry& registry, HKEY configKey, std::vector<sally::find::FindIgnoreEntry>& entries)
{
    if (configKey == nullptr)
        return false;
    HKEY ignoreKey = nullptr;
    if (!registry.OpenKeyRead(configKey, L"Find Ignore", ignoreKey).success)
        return false;
    entries.clear();
    for (int i = 1;; i++)
    {
        HKEY item = nullptr;
        if (!registry.OpenKeyRead(ignoreKey, std::to_wstring(i).c_str(), item).success)
            break;
        sally::find::FindIgnoreEntry entry;
        std::wstring path;
        if (registry.GetString(item, L"Path", path).success)
            entry.path = path;
        DWORD enabled = 1;
        entry.enabled = !registry.GetDWord(item, L"Enabled", enabled).success || enabled != 0;
        entries.push_back(std::move(entry));
        registry.CloseKey(item);
    }
    registry.CloseKey(ignoreKey);
    return true;
}

void WriteFindIgnoreSettings(IRegistry& registry, HKEY configKey,
                             const std::vector<sally::find::FindIgnoreEntry>& entries)
{
    if (configKey == nullptr)
        return;
    registry.DeleteKeyRecursive(configKey, L"Find Ignore");
    HKEY ignoreKey = nullptr;
    if (!registry.CreateKey(configKey, L"Find Ignore", ignoreKey).success)
        return;
    for (size_t i = 0; i < entries.size(); i++)
    {
        HKEY item = nullptr;
        if (!registry.CreateKey(ignoreKey, std::to_wstring(i + 1).c_str(), item).success)
            break;
        registry.SetString(item, L"Path", entries[i].path.c_str());
        if (!entries[i].enabled)
            registry.SetDWord(item, L"Enabled", 0);
        registry.CloseKey(item);
    }
    registry.CloseKey(ignoreKey);
}

std::vector<std::pair<std::wstring, std::wstring>> ReadDefaultDirectoriesSettings(IRegistry& registry, HKEY root)
{
    std::vector<std::pair<std::wstring, std::wstring>> result;
    if (root == nullptr)
        return result;
    HKEY defaultDirs = nullptr;
    if (!registry.OpenKeyRead(root, L"Default Directories", defaultDirs).success)
        return result;
    std::vector<std::wstring> names;
    if (registry.EnumValues(defaultDirs, names).success)
    {
        for (const std::wstring& name : names)
        {
            std::wstring path;
            if (registry.GetString(defaultDirs, name.c_str(), path).success)
                result.emplace_back(name, path);
        }
    }
    registry.CloseKey(defaultDirs);
    return result;
}

} // namespace sally::config
