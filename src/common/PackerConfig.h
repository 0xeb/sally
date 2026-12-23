// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

// The custom packers' list and one entry's registry layout, shared by native Sally (packers.cpp CPackerConfig)
// and the Qt frontend: the value names, the list's add/move/delete/set with its preferred entry, and one entry's
// Save/Load over IRegistry. The configuration version and the extension's lowercasing come from the caller.

#pragma once

#include "CommandLinePathText.h"
#include "HotPathState.h"
#include "IRegistry.h"
#include "PathModel.h"
#include "texts.rh2"

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace sally::packers
{
// the registry value names of a custom packer/unpacker key
inline constexpr const wchar_t* PackerValueTitle = L"Title";
inline constexpr const wchar_t* PackerValueExt = L"Ext";
inline constexpr const wchar_t* PackerValueType = L"Type";
inline constexpr const wchar_t* PackerValueSupportLongNames = L"Support Long Names";
inline constexpr const wchar_t* PackerValueNeedANSIList = L"Need ANSI List";
// custom packers only
inline constexpr const wchar_t* PackerValueCopyCommand = L"Copy Command";
inline constexpr const wchar_t* PackerValueCopyArguments = L"Copy Arguments";
inline constexpr const wchar_t* PackerValueSupportMove = L"Support Move";
inline constexpr const wchar_t* PackerValueMoveCommand = L"Move Command";
inline constexpr const wchar_t* PackerValueMoveArguments = L"Move Arguments";
// custom unpackers only
inline constexpr const wchar_t* UnpackerValueExtractCommand = L"Extract Command";
inline constexpr const wchar_t* UnpackerValueExtractArguments = L"Extract Arguments";

// an external packer's type (native CUSTOMPACKER_EXTERNAL); configurations before version 6 used 1 instead
inline constexpr int PackerTypeExternal = 0;
inline constexpr int PackerTypeExternalOld = 1;
// the version that reads every value as it is now (no old types, no extension lowercasing)
inline constexpr int PackerConfigVersionCurrent = 44;

struct PackerEntry
{
    int type = 1; // native's Empty(): neither old nor external
    bool oldType = false;
    std::wstring title;
    std::wstring ext;
    bool supportLongNames = false;
    bool supportMove = false;
    bool needANSIListFile = false;
    std::wstring cmdExecCopy;
    std::wstring cmdArgsCopy;
    std::wstring cmdExecMove;
    std::wstring cmdArgsMove;

    bool IsExternal() const { return oldType ? type == PackerTypeExternalOld : type == PackerTypeExternal; }
    bool IsValid() const
    {
        if (title.empty() || ext.empty())
            return false;
        if (IsExternal() && (cmdExecCopy.empty() || cmdArgsCopy.empty()))
            return false;
        if (supportMove && (cmdExecMove.empty() || cmdArgsMove.empty()))
            return false;
        return true;
    }

    // native SetPacker: the commands are kept only for an external packer and the move ones only with Support Move
    static PackerEntry Filled(const PackerEntry& src, bool old)
    {
        PackerEntry e;
        e.type = src.type;
        e.oldType = old;
        e.title = src.title;
        e.ext = src.ext;
        if (e.IsExternal())
        {
            e.cmdExecCopy = src.cmdExecCopy;
            e.cmdArgsCopy = src.cmdArgsCopy;
            e.supportMove = src.supportMove;
            if (e.supportMove)
            {
                e.cmdExecMove = src.cmdExecMove;
                e.cmdArgsMove = src.cmdArgsMove;
            }
            e.supportLongNames = src.supportLongNames;
            e.needANSIListFile = src.needANSIListFile;
        }
        return e;
    }
};

// an external unpacker's type (native CUSTOMUNPACKER_EXTERNAL); before version 6 it was 1
inline constexpr int UnpackerTypeExternal = 0;

struct UnpackerEntry
{
    int type = 1; // native's Empty(): neither old nor external
    bool oldType = false;
    std::wstring title;
    std::wstring ext; // masks separated by semicolons
    bool supportLongNames = false;
    bool needANSIListFile = false;
    std::wstring cmdExecExtract;
    std::wstring cmdArgsExtract;

    bool IsExternal() const { return oldType ? type == PackerTypeExternalOld : type == UnpackerTypeExternal; }
    bool IsValid() const
    {
        if (title.empty() || ext.empty())
            return false;
        if (IsExternal() && (cmdExecExtract.empty() || cmdArgsExtract.empty()))
            return false;
        return true;
    }

    // native SetUnpacker: the commands are kept only for an external unpacker
    static UnpackerEntry Filled(const UnpackerEntry& src, bool old)
    {
        UnpackerEntry e;
        e.type = src.type;
        e.oldType = old;
        e.title = src.title;
        e.ext = src.ext;
        if (e.IsExternal())
        {
            e.cmdExecExtract = src.cmdExecExtract;
            e.cmdArgsExtract = src.cmdArgsExtract;
            e.supportLongNames = src.supportLongNames;
            e.needANSIListFile = src.needANSIListFile;
        }
        return e;
    }
};

// the packers' or unpackers' list and its preferred entry (native CPackerConfig / CUnpackerConfig)
template <class Entry>
struct EntryList
{
    std::vector<Entry> items;
    int preferred = -1;

    int Count() const { return static_cast<int>(items.size()); }

    // a new empty entry at the end, or first (the preferred index then follows its entry)
    int Add(bool toFirst)
    {
        if (toFirst)
        {
            items.insert(items.begin(), Entry());
            if (preferred != -1)
                preferred++;
            return 0;
        }
        items.push_back(Entry());
        return Count() - 1;
    }

    // the entry at src moves to dst, the ones between shift by one
    void Move(int src, int dst)
    {
        Entry tmp = std::move(items[src]);
        if (src < dst)
            for (int i = src; i < dst; i++)
                items[i] = std::move(items[i + 1]);
        else
            for (int i = src; i > dst; i--)
                items[i] = std::move(items[i - 1]);
        items[dst] = std::move(tmp);
    }

    void Delete(int index)
    {
        if (preferred >= 0 && preferred < Count())
        {
            if (index < preferred)
                preferred--; // the same entry
            else if (index == preferred)
                preferred = -1; // the preferred entry is gone
        }
        items.erase(items.begin() + index);
    }

    // fills the entry at index (Entry::Filled keeps what native's Set keeps); an invalid entry is deleted and the
    // call fails; with no preferred entry the last one becomes it
    bool Set(int index, const Entry& src, bool old)
    {
        items[index] = Entry::Filled(src, old);
        if (items[index].IsValid())
        {
            if (preferred == -1)
                preferred = Count() - 1;
            return true;
        }
        items.erase(items.begin() + index); // native removes it without touching the preferred index
        return false;
    }

    // stores an in-progress dialog entry without deleting an incomplete row (original Open Salamander zip.h:364
    // checked pointer allocation == NULL, not .empty(), so a new row survives until Validate checks it on OK)
    void Store(int index, const Entry& src, bool old)
    {
        items[index] = Entry::Filled(src, old);
        if (preferred == -1)
            preferred = Count() - 1;
    }
};

using PackerList = EntryList<PackerEntry>;
using UnpackerList = EntryList<UnpackerEntry>;

// writes one entry into its key: Type, Title, Ext; an external one also its options and copy command, and the
// move command only with Support Move
inline bool SavePacker(IRegistry& reg, HKEY key, const PackerEntry& e)
{
    bool ok = reg.SetDWord(key, PackerValueType, static_cast<DWORD>(e.type)).success;
    ok = ok && reg.SetString(key, PackerValueTitle, e.title.c_str()).success;
    ok = ok && reg.SetString(key, PackerValueExt, e.ext.c_str()).success;
    if (ok && e.type == PackerTypeExternal)
    {
        ok = ok && reg.SetDWord(key, PackerValueSupportLongNames, e.supportLongNames ? 1 : 0).success;
        ok = ok && reg.SetDWord(key, PackerValueNeedANSIList, e.needANSIListFile ? 1 : 0).success;
        ok = ok && reg.SetString(key, PackerValueCopyCommand, e.cmdExecCopy.c_str()).success;
        ok = ok && reg.SetString(key, PackerValueCopyArguments, e.cmdArgsCopy.c_str()).success;
        ok = ok && reg.SetDWord(key, PackerValueSupportMove, e.supportMove ? 1 : 0).success;
        if (ok && e.supportMove)
        {
            ok = ok && reg.SetString(key, PackerValueMoveCommand, e.cmdExecMove.c_str()).success;
            ok = ok && reg.SetString(key, PackerValueMoveArguments, e.cmdArgsMove.c_str()).success;
        }
    }
    return ok;
}

// reads one entry from its key and appends it to the list; configVersion is the stored configuration's version
// (before 6: old types; before 44: the extension is lowercased with lowerCase)
inline bool LoadPacker(IRegistry& reg, HKEY key, int configVersion,
                       const std::function<void(std::wstring&)>& lowerCase, PackerList& list)
{
    DWORD type = 0;
    PackerEntry e;
    DWORD supLong = 0, needANSI = 0, supMove = 0;
    bool ok = reg.GetDWord(key, PackerValueType, type).success;
    ok = ok && reg.GetString(key, PackerValueTitle, e.title).success;
    ok = ok && reg.GetString(key, PackerValueExt, e.ext).success;
    const bool old = configVersion < 6;
    if (ok && (old ? type == PackerTypeExternalOld : type == PackerTypeExternal))
    {
        ok = ok && reg.GetDWord(key, PackerValueSupportLongNames, supLong).success;
        if (ok && !reg.GetDWord(key, PackerValueNeedANSIList, needANSI).success)
            needANSI = 0; // older versions don't have it
        ok = ok && reg.GetString(key, PackerValueCopyCommand, e.cmdExecCopy).success;
        ok = ok && reg.GetString(key, PackerValueCopyArguments, e.cmdArgsCopy).success;
        ok = ok && reg.GetDWord(key, PackerValueSupportMove, supMove).success;
        if (ok && supMove == 1)
        {
            ok = ok && reg.GetString(key, PackerValueMoveCommand, e.cmdExecMove).success;
            ok = ok && reg.GetString(key, PackerValueMoveArguments, e.cmdArgsMove).success;
        }
    }
    if (!ok)
        return false;
    if (configVersion < 44 && !e.ext.empty())
        lowerCase(e.ext);
    e.type = static_cast<int>(type);
    e.supportLongNames = supLong != 0;
    e.supportMove = supMove != 0;
    e.needANSIListFile = needANSI != 0;
    return list.Set(list.Add(false), e, old);
}

// writes one unpacker into its key: Type, Title, Ext; an external one also its options and extract command
inline bool SaveUnpacker(IRegistry& reg, HKEY key, const UnpackerEntry& e)
{
    bool ok = reg.SetDWord(key, PackerValueType, static_cast<DWORD>(e.type)).success;
    ok = ok && reg.SetString(key, PackerValueTitle, e.title.c_str()).success;
    ok = ok && reg.SetString(key, PackerValueExt, e.ext.c_str()).success;
    if (ok && e.type == UnpackerTypeExternal)
    {
        ok = ok && reg.SetDWord(key, PackerValueSupportLongNames, e.supportLongNames ? 1 : 0).success;
        ok = ok && reg.SetDWord(key, PackerValueNeedANSIList, e.needANSIListFile ? 1 : 0).success;
        ok = ok && reg.SetString(key, UnpackerValueExtractCommand, e.cmdExecExtract.c_str()).success;
        ok = ok && reg.SetString(key, UnpackerValueExtractArguments, e.cmdArgsExtract.c_str()).success;
    }
    return ok;
}

// reads one unpacker from its key and appends it to the list (Need ANSI List optional, read first as native does)
inline bool LoadUnpacker(IRegistry& reg, HKEY key, int configVersion,
                         const std::function<void(std::wstring&)>& lowerCase, UnpackerList& list)
{
    DWORD type = 0;
    UnpackerEntry e;
    DWORD supLong = 0, needANSI = 0;
    bool ok = reg.GetDWord(key, PackerValueType, type).success;
    ok = ok && reg.GetString(key, PackerValueTitle, e.title).success;
    ok = ok && reg.GetString(key, PackerValueExt, e.ext).success;
    const bool old = configVersion < 6;
    if (ok && (old ? type == PackerTypeExternalOld : type == UnpackerTypeExternal))
    {
        if (!reg.GetDWord(key, PackerValueNeedANSIList, needANSI).success)
            needANSI = 0; // older versions don't have it
        ok = ok && reg.GetDWord(key, PackerValueSupportLongNames, supLong).success;
        ok = ok && reg.GetString(key, UnpackerValueExtractCommand, e.cmdExecExtract).success;
        ok = ok && reg.GetString(key, UnpackerValueExtractArguments, e.cmdArgsExtract).success;
    }
    if (!ok)
        return false;
    if (configVersion < 44 && !e.ext.empty())
        lowerCase(e.ext);
    e.type = static_cast<int>(type);
    e.supportLongNames = supLong != 0;
    e.needANSIListFile = needANSI != 0;
    return list.Set(list.Add(false), e, old);
}

// ---- the lists in the configuration (main_window_config_persistence.cpp: SaveConfig 1602-1659, LoadConfig
// 2824-2876) ----------------------------------------------------------------------------------------------------

// "Packers & Unpackers\Custom Packers" and "...\Custom Unpackers" (:883-884) and the preferred entry's value (:889)
inline constexpr const wchar_t* PackAndUnpackKey = L"Packers & Unpackers";
inline constexpr const wchar_t* CustomPackersKey = L"Custom Packers";
inline constexpr const wchar_t* CustomUnpackersKey = L"Custom Unpackers";
inline constexpr const wchar_t* PreferredValue = L"Preffered"; // native's spelling, kept in every configuration
// the Pack and Unpack dialogs' options beside the lists (:888, :890)
inline constexpr const wchar_t* UseAnotherPanelValue = L"Use Another Panel";
inline constexpr const wchar_t* UseSubdirNameByArchiveValue = L"Use Subdir Name By Archive";

namespace packer_detail
{
// LoadConfig: the entries "1", "2", ... until one is missing (each through Load), then "Preffered" when there;
// none when the key is not there (the defaults stay)
template <class List, class LoadOne>
std::optional<List> ReadList(IRegistry& reg, HKEY root, const wchar_t* name, LoadOne loadOne)
{
    HKEY pack = NULL, key = NULL;
    if (!reg.OpenKeyRead(root, PackAndUnpackKey, pack).success)
        return std::nullopt;
    const bool there = reg.OpenKeyRead(pack, name, key).success;
    reg.CloseKey(pack);
    if (!there)
        return std::nullopt;
    List list;
    for (int i = 1;; i++)
    {
        HKEY item = NULL;
        if (!reg.OpenKeyRead(key, std::to_wstring(i).c_str(), item).success)
            break;
        loadOne(item, list);
        reg.CloseKey(item);
    }
    DWORD preferred = 0;
    if (reg.GetDWord(key, PreferredValue, preferred).success)
        list.preferred = static_cast<int>(preferred);
    reg.CloseKey(key);
    return list;
}

// SaveConfig: the entries emptied (ClearKey) and written under "1", "2", ... (each through Save, stopping at the
// first key that cannot be made), then "Preffered" as GetPreferedPacker gives it (-1 past the end); the key's other
// values (the Pack and Unpack dialogs' options) are left as they are
template <class List, class SaveOne>
void WriteList(IRegistry& reg, HKEY root, const wchar_t* name, const List& list, SaveOne saveOne)
{
    HKEY pack = NULL, key = NULL;
    if (!reg.CreateKey(root, PackAndUnpackKey, pack).success)
        return;
    const bool made = reg.CreateKey(pack, name, key).success;
    reg.CloseKey(pack);
    if (!made)
        return;
    std::vector<std::wstring> old;
    if (reg.EnumSubKeys(key, old).success)
        for (const std::wstring& sub : old)
            reg.DeleteKeyRecursive(key, sub.c_str());
    for (int i = 0; i < list.Count(); i++)
    {
        HKEY item = NULL;
        if (!reg.CreateKey(key, std::to_wstring(i + 1).c_str(), item).success)
            break;
        saveOne(item, list.items[static_cast<size_t>(i)]);
        reg.CloseKey(item);
    }
    const int preferred = list.preferred < list.Count() ? list.preferred : -1;
    reg.SetDWord(key, PreferredValue, static_cast<DWORD>(preferred));
    reg.CloseKey(key);
}
} // namespace packer_detail

// the stored lists as they are (the caller then runs UpgradePackers/UpgradeUnpackers with the stored version, as
// LoadConfig runs AddDefault(ConfigVersion) after reading them)
inline std::optional<PackerList> SalReadCustomPackers(IRegistry& reg, HKEY root, int configVersion,
                                                      const std::function<void(std::wstring&)>& lowerCase)
{
    return packer_detail::ReadList<PackerList>(reg, root, CustomPackersKey, [&](HKEY item, PackerList& list) {
        LoadPacker(reg, item, configVersion, lowerCase, list);
    });
}

inline std::optional<UnpackerList> SalReadCustomUnpackers(IRegistry& reg, HKEY root, int configVersion,
                                                          const std::function<void(std::wstring&)>& lowerCase)
{
    return packer_detail::ReadList<UnpackerList>(reg, root, CustomUnpackersKey, [&](HKEY item, UnpackerList& list) {
        LoadUnpacker(reg, item, configVersion, lowerCase, list);
    });
}

inline void SalWriteCustomPackers(IRegistry& reg, HKEY root, const PackerList& list)
{
    packer_detail::WriteList(reg, root, CustomPackersKey, list,
                             [&](HKEY item, const PackerEntry& e) { SavePacker(reg, item, e); });
}

inline void SalWriteCustomUnpackers(IRegistry& reg, HKEY root, const UnpackerList& list)
{
    packer_detail::WriteList(reg, root, CustomUnpackersKey, list,
                             [&](HKEY item, const UnpackerEntry& e) { SaveUnpacker(reg, item, e); });
}

// Pack and Unpack dialogs' options beside the custom lists (main_window_config_persistence.cpp:1621-1622, 1652-1655)
inline void SalWritePackUnpackOptions(IRegistry& reg, HKEY root, bool anotherPanelForPack, bool anotherPanelForUnpack,
                                      bool subdirByArchive)
{
    HKEY pack = NULL;
    if (!reg.CreateKey(root, PackAndUnpackKey, pack).success)
        return;
    HKEY key = NULL;
    if (reg.CreateKey(pack, CustomPackersKey, key).success)
    {
        reg.SetDWord(key, UseAnotherPanelValue, anotherPanelForPack ? 1 : 0);
        reg.CloseKey(key);
    }
    if (reg.CreateKey(pack, CustomUnpackersKey, key).success)
    {
        reg.SetDWord(key, UseAnotherPanelValue, anotherPanelForUnpack ? 1 : 0);
        reg.SetDWord(key, UseSubdirNameByArchiveValue, subdirByArchive ? 1 : 0);
        reg.CloseKey(key);
    }
    reg.CloseKey(pack);
}

// ---- the defaults and the version-staged upgrades (native CPackerConfig::AddDefault) ----------------------------

// an executable's old name and the variable that replaced it (1.6b6)
struct ExeVariable
{
    const wchar_t* exe;
    const wchar_t* variable;
};

inline constexpr ExeVariable ExeVariables[] = {
    {L"jar32", L"$(Jar32bitExecutable)"},
    {L"jar16", L"$(Jar16bitExecutable)"},
    {L"rar", L"$(Rar32bitExecutable)"},
    {L"arj32", L"$(Arj32bitExecutable)"},
    {L"arj", L"$(Arj16bitExecutable)"},
    {L"ace32", L"$(Ace32bitExecutable)"},
    {L"ace", L"$(Ace16bitExecutable)"},
    {L"lha", L"$(Lha16bitExecutable)"},
    {L"uc", L"$(UC216bitExecutable)"},
    {L"pkzip25", L"$(Zip32bitExecutable)"},
    {L"pkzip", L"$(Zip16bitExecutable)"},
    {L"pkunzip", L"$(Unzip16bitExecutable)"},
    {nullptr, nullptr}};

// the archivers' program variables offered by the arrow beside a custom packer's or unpacker's Command
// (pack_format_config.cpp CmdCustomPackers: the menu text's string id and the variable's name, in the menu's order)
struct PackerProgram
{
    int textId;
    const wchar_t* variable;
};

inline constexpr PackerProgram PackerPrograms[] = {
    {IDS_PACK_EXE_JAR32, L"Jar32bitExecutable"}, {IDS_PACK_EXE_JAR16, L"Jar16bitExecutable"},
    {IDS_PACK_EXE_RAR32, L"Rar32bitExecutable"}, {IDS_PACK_EXE_RAR16, L"Rar16bitExecutable"},
    {IDS_PACK_EXE_ARJ32, L"Arj32bitExecutable"}, {IDS_PACK_EXE_ARJ16, L"Arj16bitExecutable"},
    {IDS_PACK_EXE_ACE32, L"Ace32bitExecutable"}, {IDS_PACK_EXE_ACE16, L"Ace16bitExecutable"},
    {IDS_PACK_EXE_LHA16, L"Lha16bitExecutable"}, {IDS_PACK_EXE_UC216, L"UC216bitExecutable"},
    {IDS_PACK_EXE_ZIP32, L"Zip32bitExecutable"}, {IDS_PACK_EXE_ZIP16, L"Zip16bitExecutable"},
    {IDS_PACK_EXE_UZP16, L"Unzip16bitExecutable"}};

// the archive and list-file variables offered by the arrows beside a custom packer's or unpacker's Arguments
// (pack_format_config.cpp ArgsCustomPackers: textId == 0 marks the separator)
inline constexpr PackerProgram PackerArguments[] = {
    {IDS_PACK_ARC_NAME, L"ArchiveFullName"},       {IDS_PACK_ARC_FILE, L"ArchiveFileName"},
    {IDS_PACK_ARC_PATH, L"ArchivePath"},           {IDS_PACK_LST_NAME, L"ListFullName"},
    {0, nullptr},                                  {IDS_PACK_ARC_DOSNAME, L"ArchiveDOSFullName"},
    {IDS_PACK_ARC_DOSFILE, L"ArchiveDOSFileName"}, {IDS_PACK_LST_DOSNAME, L"ListDOSFullName"}};

// the order in which the custom packers/unpackers were historically added
inline constexpr int DefaultOrder[] = {0, 1, 9, 10, 2, 3, 4, 11, 5, 6, 7, 8};

// one external packer of the defaults; [1] is its 1440 KB volume variant (none when CopyArgs[1] is null)
struct DefaultPacker
{
    const wchar_t* CopyArgs[2];
    const wchar_t* MoveArgs[2];
    int Title[2];
    const wchar_t* Ext;
    int SupLN;
    int Ansi;
    const wchar_t* Exe;
};

inline constexpr DefaultPacker DefaultPackers[] = {
    // JAR32
    {{L"a \"$(ArchiveFullName)\" !\"$(ListFullName)\"", L"a -v1440 \"$(ArchiveFullName)\" !\"$(ListFullName)\""},
     {L"m \"$(ArchiveFullName)\" !\"$(ListFullName)\"", L"m -v1440 \"$(ArchiveFullName)\" !\"$(ListFullName)\""},
     {IDS_DP_JAR_E, IDS_DP_JARV_E},
     L"j",
     1,
     0,
     L"jar32"},
    // RAR32 (since RAR 5.0 the -scol switch is needed, 4.20 is fine with it)
    {{L"a -scol \"$(ArchiveFullName)\" @\"$(ListFullName)\"", L"a -scol -v1440 \"$(ArchiveFullName)\" @\"$(ListFullName)\""},
     {L"m -scol \"$(ArchiveFullName)\" @\"$(ListFullName)\"", L"m -scol -v1440 \"$(ArchiveFullName)\" @\"$(ListFullName)\""},
     {IDS_DP_RAR_E, IDS_DP_RARV_E},
     L"rar",
     1,
     0,
     L"rar"},
    // ARJ16
    {{L"a -pa $(ArchiveDOSFullName) !$(ListDOSFullName)", L"a -pav1440 $(ArchiveDOSFullName) !$(ListDOSFullName)"},
     {L"m -pa $(ArchiveDOSFullName) !$(ListDOSFullName)", L"m -pav1440 $(ArchiveDOSFullName) !$(ListDOSFullName)"},
     {IDS_DP_ARJ16_E, IDS_DP_ARJ16V_E},
     L"arj",
     0,
     0,
     L"arj"},
    // LZH
    {{L"a -m -p -a -l1 -x1 -c $(ArchiveDOSFullName) @$(ListDOSFullName)", nullptr},
     {L"m -m -p -a -l1 -x1 -c $(ArchiveDOSFullName) @$(ListDOSFullName)", nullptr},
     {IDS_DP_LHA_E, -1},
     L"lzh",
     0,
     0,
     L"lha"},
    // UC2
    {{L"A !SYSHID=ON ##\\ $(ArchiveDOSFullName) @$(ListDOSFullName)", nullptr},
     {L"AM !SYSHID=ON ##\\ $(ArchiveDOSFullName) @$(ListDOSFullName)", nullptr},
     {IDS_DP_UC2_E, -1},
     L"uc2",
     0,
     0,
     L"uc"},
    // JAR16
    {{L"a $(ArchiveDOSFullName) !$(ListDOSFullName)", L"a -v1440 $(ArchiveDOSFullName) !$(ListDOSFullName)"},
     {L"m $(ArchiveDOSFullName) !$(ListDOSFullName)", L"m -v1440 $(ArchiveDOSFullName) !$(ListDOSFullName)"},
     {IDS_DP_JAR16_E, IDS_DP_JAR16V_E},
     L"j",
     0,
     0,
     L"jar16"},
    // RAR16
    {{L"a $(ArchiveDOSFullName) @$(ListDOSFullName)", L"a -v1440 $(ArchiveDOSFullName) @$(ListDOSFullName)"},
     {L"m $(ArchiveDOSFullName) @$(ListDOSFullName)", L"m -v1440 $(ArchiveDOSFullName) @$(ListDOSFullName)"},
     {IDS_DP_RAR16_E, IDS_DP_RAR16V_E},
     L"rar",
     0,
     0,
     L"rar"},
    // ZIP32
    {{L"-add -nozipextension -path -attr \"$(ArchiveFullName)\" @\"$(ListFullName)\"", nullptr},
     {L"-add -nozipextension -move -path -attr \"$(ArchiveFullName)\" @\"$(ListFullName)\"", nullptr},
     {IDS_DP_ZIP32_E, -1},
     L"zip",
     1,
     1,
     L"pkzip25"},
    // ZIP16
    {{L"-P -whs $(ArchiveDOSFullName) @$(ListDOSFullName)", nullptr},
     {L"-m -P -whs $(ArchiveDOSFullName) @$(ListDOSFullName)", nullptr},
     {IDS_DP_ZIP16_E, -1},
     L"zip",
     0,
     0,
     L"pkzip"},
    // ARJ32
    {{L"a -pa \"$(ArchiveFullName)\" !\"$(ListFullName)\"", L"a -pav1440 \"$(ArchiveFullName)\" !\"$(ListFullName)\""},
     {L"m -pa \"$(ArchiveFullName)\" !\"$(ListFullName)\"", L"m -pav1440 \"$(ArchiveFullName)\" !\"$(ListFullName)\""},
     {IDS_DP_ARJ32_E, IDS_DP_ARJ32V_E},
     L"arj",
     1,
     0,
     L"arj32"},
    // ACE32
    {{L"a \"$(ArchiveFullName)\" @\"$(ListFullName)\"", L"a -v1440 \"$(ArchiveFullName)\" @\"$(ListFullName)\""},
     {L"m \"$(ArchiveFullName)\" @\"$(ListFullName)\"", L"m -v1440 \"$(ArchiveFullName)\" @\"$(ListFullName)\""},
     {IDS_DP_ACE_E, IDS_DP_ACEV_E},
     L"ace",
     1,
     1,
     L"ace32"},
    // ACE16
    {{L"a $(ArchiveDOSFullName) @$(ListDOSFullName)", L"a -v1440 $(ArchiveDOSFullName) @$(ListDOSFullName)"},
     {L"m $(ArchiveDOSFullName) @$(ListDOSFullName)", L"m -v1440 $(ArchiveDOSFullName) @$(ListDOSFullName)"},
     {IDS_DP_ACE16_E, IDS_DP_ACE16V_E},
     L"ace",
     0,
     0,
     L"ace"},
};

// one external unpacker of the defaults
struct DefaultUnpacker
{
    const wchar_t* Args;
    int Title;
    const wchar_t* Ext;
    int SupLN;
    int Ansi;
    const wchar_t* Exe;
};

inline constexpr DefaultUnpacker DefaultUnpackers[] = {
    // JAR32
    {L"x -jyc \"$(ArchiveFullName)\" !\"$(ListFullName)\"", IDS_DU_JAR_E, L"*.j", 1, 0, L"jar32"},
    // RAR32 (since RAR 5.0 the -scol switch is needed, 4.20 is fine with it)
    {L"x -scol \"$(ArchiveFullName)\" @\"$(ListFullName)\"", IDS_DU_RAR_E, L"*.rar", 1, 0, L"rar"},
    // ARJ16
    {L"x -va -jyc $(ArchiveDOSFullName) !$(ListDOSFullName)", IDS_DU_ARJ16_E, L"*.arj", 0, 0, L"arj"},
    // LZH
    {L"x -a -l1 -c $(ArchiveDOSFullName) @$(ListDOSFullName)", IDS_DU_LHA_E, L"*.lzh", 0, 0, L"lha"},
    // UC2
    {L"ESF $(ArchiveDOSFullName) @$(ListDOSFullName)", IDS_DU_UC2_E, L"*.uc2", 0, 0, L"uc"},
    // JAR16
    {L"x -jyc $(ArchiveDOSFullName) !$(ListDOSFullName)", IDS_DU_JAR16_E, L"*.j", 0, 0, L"jar16"},
    // RAR16
    {L"x $(ArchiveDOSFullName) @$(ListDOSFullName)", IDS_DU_RAR16_E, L"*.rar", 0, 0, L"rar"},
    // ZIP32
    {L"-ext -nozipextension -directories -path \"$(ArchiveFullName)\" @\"$(ListFullName)\"", IDS_DU_ZIP32_E,
     L"*.zip;*.pk3;*.jar", 1, 1, L"pkzip25"},
    // ZIP16
    {L"-d -Jhrs $(ArchiveDOSFullName) @$(ListDOSFullName)", IDS_DU_ZIP16_E, L"*.zip", 0, 0, L"pkunzip"},
    // ARJ32
    {L"x -va -jyc \"$(ArchiveFullName)\" !\"$(ListFullName)\"", IDS_DU_ARJ32_E, L"*.arj", 1, 0, L"arj32"},
    // ACE32
    {L"x \"$(ArchiveFullName)\" @\"$(ListFullName)\"", IDS_DU_ACE_E, L"*.ace", 1, 1, L"ace32"},
    // ACE16
    {L"x $(ArchiveDOSFullName) @$(ListDOSFullName)", IDS_DU_ACE16_E, L"*.ace", 0, 0, L"ace"},
};

namespace packer_detail
{
// native SetPacker's argument list: fills the entry at index (Set may delete it)
inline bool SetFields(PackerList& list, int index, int type, const std::wstring& title, const std::wstring& ext, bool old,
                      bool supLN, bool supMove, const std::wstring& execCopy, const std::wstring& argsCopy,
                      const std::wstring& execMove, const std::wstring& argsMove, bool ansi)
{
    PackerEntry e;
    e.type = type;
    e.title = title;
    e.ext = ext;
    e.supportLongNames = supLN;
    e.supportMove = supMove;
    e.cmdExecCopy = execCopy;
    e.cmdArgsCopy = argsCopy;
    e.cmdExecMove = execMove;
    e.cmdArgsMove = argsMove;
    e.needANSIListFile = ansi;
    return list.Set(index, e, old);
}

inline void AddDefaultPackers(PackerList& list, int from, int to, const std::function<std::wstring(int)>& loadText)
{
    for (int i = from; i < to; i++)
    {
        const DefaultPacker& p = DefaultPackers[DefaultOrder[i]];
        for (int v = 0; v < 2; v++)
        {
            if (p.CopyArgs[v] == nullptr)
                break;
            SetFields(list, list.Add(false), 1, loadText(p.Title[v]), p.Ext, true, p.SupLN != 0, true, p.Exe,
                      p.CopyArgs[v], p.Exe, p.MoveArgs[v], p.Ansi != 0);
        }
    }
}

inline bool StartsWith(const std::wstring& s, const wchar_t* prefix) { return s.rfind(prefix, 0) == 0; }

// a variable for the old exe name; RAR (the table's third row) is the 16-bit one without long names
inline bool ExeToVariable(std::wstring& cmd, bool supLN)
{
    bool found = false;
    for (int i = 0; ExeVariables[i].exe != nullptr; i++)
        if (cmd == ExeVariables[i].exe)
        {
            cmd = (i == 2 && !supLN) ? std::wstring(L"$(Rar16bitExecutable)") : std::wstring(ExeVariables[i].variable);
            found = true;
        }
    return found;
}
} // namespace packer_detail

// adds the packers introduced since salamVersion and upgrades the loaded ones, step by step from that version on
// (native CPackerConfig::AddDefault, packers.cpp); loadText gives a title's text from its string id
inline void UpgradePackers(PackerList& list, int salamVersion, const std::function<std::wstring(int)>& loadText)
{
    using namespace packer_detail;
    // the plugin packers first, to keep them sorted (old types: 0 ZIP, 3 PAK)
    switch (salamVersion)
    {
    case 0: // default configuration
    case 1: // v1.52 had no packers
        SetFields(list, list.Add(false), 0, L"ZIP (Plugin)", L"zip", true, false, false, L"", L"", L"", L"", false);
        [[fallthrough]];
    case 2: // added after beta 1
        SetFields(list, list.Add(false), 3, L"PAK (Plugin)", L"pak", true, false, false, L"", L"", L"", L"", false);
        break;
    default:
        break;
    }
    // then the external ones and the upgrades
    switch (salamVersion)
    {
    case 0:
    case 1:
        AddDefaultPackers(list, 0, 7, loadText);
        [[fallthrough]];
    case 2: // added after beta 1
        AddDefaultPackers(list, 7, 12, loadText);
        [[fallthrough]];
    case 3:
    case 4: // the $(SpawnName) variable no longer exists
        for (int index = 0; index < list.Count(); index++)
        {
            const PackerEntry& e = list.items[index];
            if (e.type != 1)
                continue;
            const wchar_t* spawn = L"$(SpawnName) ";
            if (StartsWith(e.cmdExecCopy, spawn) || (e.supportMove && StartsWith(e.cmdExecMove, spawn)))
            {
                std::wstring copyCmd = StartsWith(e.cmdExecCopy, spawn) ? e.cmdExecCopy.substr(13) : e.cmdExecCopy;
                std::wstring moveCmd, moveArgs;
                if (e.supportMove)
                {
                    moveCmd = StartsWith(e.cmdExecMove, spawn) ? e.cmdExecMove.substr(13) : e.cmdExecMove;
                    moveArgs = e.cmdArgsMove;
                }
                const PackerEntry was = e;
                SetFields(list, index, was.type, was.title, was.ext, true, was.supportLongNames, was.supportMove,
                          copyCmd, was.cmdArgsCopy, moveCmd, moveArgs, was.needANSIListFile);
            }
        }
        [[fallthrough]];
    case 5:
    case 6:
    case 7:
    case 8: // the exe names became variables
        for (int index = 0; index < list.Count(); index++)
        {
            const PackerEntry& e = list.items[index];
            if (!e.IsExternal())
                continue;
            std::wstring cmdC = e.cmdExecCopy;
            std::wstring cmdM = e.cmdExecMove;
            const bool foundC = ExeToVariable(cmdC, e.supportLongNames);
            const bool foundM = ExeToVariable(cmdM, e.supportLongNames);
            if (foundC || foundM)
            {
                const PackerEntry was = e;
                SetFields(list, index, was.type, was.title, was.ext, was.oldType, was.supportLongNames, was.supportMove,
                          cmdC, was.cmdArgsCopy, cmdM, was.cmdArgsMove, was.needANSIListFile);
            }
        }
        [[fallthrough]];
    case 9: // the ANSI file list for ACE32 and PKZIP25; a plugin's "<name> (Internal)" became "<name> (Plugin)"
        for (PackerEntry& e : list.items)
            if (e.IsExternal() && (e.cmdExecCopy == L"$(Zip32bitExecutable)" || e.cmdExecCopy == L"$(Ace32bitExecutable)"))
                e.needANSIListFile = true;
        for (PackerEntry& e : list.items)
        {
            if (e.IsExternal())
                continue;
            size_t pos = e.title.find(L"(Internal)");
            if (pos != std::wstring::npos && pos + 10 == e.title.length())
                e.title.replace(pos, 10, L"(Plugin)");
        }
        [[fallthrough]];
    case 10:
    case 11:
    case 12: // LHA gained "-m"; a second LHA entry (the archivers' auto-configuration added it again) is removed
    {
        const wchar_t* newCopy = L"a -m -p -a -l1 -x1 -c $(ArchiveDOSFullName) @$(ListDOSFullName)";
        const wchar_t* newMove = L"m -m -p -a -l1 -x1 -c $(ArchiveDOSFullName) @$(ListDOSFullName)";
        bool canDelete = false;
        for (int index = 0; index < list.Count(); index++)
        {
            PackerEntry& e = list.items[index];
            if (!e.IsExternal() || e.cmdExecCopy != L"$(Lha16bitExecutable)" || e.cmdExecMove != L"$(Lha16bitExecutable)")
                continue;
            if (e.cmdArgsCopy == L"a -p -a -l1 -x1 -c $(ArchiveDOSFullName) @$(ListDOSFullName)" &&
                e.cmdArgsMove == L"m -p -a -l1 -x1 -c $(ArchiveDOSFullName) @$(ListDOSFullName)")
            {
                if (canDelete)
                {
                    list.Delete(index);
                    index--;
                }
                else
                {
                    canDelete = true;
                    e.cmdArgsCopy = newCopy;
                    e.cmdArgsMove = newMove;
                }
            }
            else if (e.cmdArgsCopy == newCopy && e.cmdArgsMove == newMove)
            {
                if (canDelete)
                {
                    list.Delete(index);
                    index--;
                }
                else
                    canDelete = true;
            }
        }
    }
        [[fallthrough]];
    case 13:
    case 14:
    case 15:
    case 16:
    case 17:
    case 18:
    case 19:
    case 20:
    case 21:
    case 22:
    case 23:
    case 24:
    case 25:
    case 26:
    case 27:
    case 28:
    case 29:
    case 30:
    case 31:
    case 32:
    case 33: // PKZIP25 gained "-nozipextension"
        for (PackerEntry& e : list.items)
            if (e.IsExternal() && e.cmdExecCopy == L"$(Zip32bitExecutable)" && e.cmdExecMove == L"$(Zip32bitExecutable)" &&
                e.cmdArgsCopy == L"-add -path -attr \"$(ArchiveFullName)\" @\"$(ListFullName)\"" &&
                e.cmdArgsMove == L"-add -move -path -attr \"$(ArchiveFullName)\" @\"$(ListFullName)\"")
            {
                e.cmdArgsCopy = L"-add -nozipextension -path -attr \"$(ArchiveFullName)\" @\"$(ListFullName)\"";
                e.cmdArgsMove = L"-add -nozipextension -move -path -attr \"$(ArchiveFullName)\" @\"$(ListFullName)\"";
            }
        break;
    default:
        break;
    }
    if (salamVersion > 1 && salamVersion < 81) // since RAR 5.0 file lists need -scol (OEM)
    {
        for (PackerEntry& e : list.items)
        {
            if (!e.IsExternal() || e.cmdExecCopy != L"$(Rar32bitExecutable)" || e.cmdExecMove != L"$(Rar32bitExecutable)")
                continue;
            if (e.cmdArgsCopy == L"a \"$(ArchiveFullName)\" @\"$(ListFullName)\"" &&
                e.cmdArgsMove == L"m \"$(ArchiveFullName)\" @\"$(ListFullName)\"")
            {
                e.cmdArgsCopy = L"a -scol \"$(ArchiveFullName)\" @\"$(ListFullName)\"";
                e.cmdArgsMove = L"m -scol \"$(ArchiveFullName)\" @\"$(ListFullName)\"";
            }
            if (e.cmdArgsCopy == L"a -v1440 \"$(ArchiveFullName)\" @\"$(ListFullName)\"" &&
                e.cmdArgsMove == L"m -v1440 \"$(ArchiveFullName)\" @\"$(ListFullName)\"")
            {
                e.cmdArgsCopy = L"a -scol -v1440 \"$(ArchiveFullName)\" @\"$(ListFullName)\"";
                e.cmdArgsMove = L"m -scol -v1440 \"$(ArchiveFullName)\" @\"$(ListFullName)\"";
            }
        }
    }
}

namespace packer_detail
{
inline void SetUnpackerFields(UnpackerList& list, int index, int type, const std::wstring& title, const std::wstring& ext,
                              bool old, bool supLN, const std::wstring& execExtract, const std::wstring& argsExtract,
                              bool ansi)
{
    UnpackerEntry e;
    e.type = type;
    e.title = title;
    e.ext = ext;
    e.supportLongNames = supLN;
    e.cmdExecExtract = execExtract;
    e.cmdArgsExtract = argsExtract;
    e.needANSIListFile = ansi;
    list.Set(index, e, old);
}

inline void AddDefaultUnpackers(UnpackerList& list, int from, int to, const std::function<std::wstring(int)>& loadText)
{
    for (int i = from; i < to; i++)
    {
        const DefaultUnpacker& u = DefaultUnpackers[DefaultOrder[i]];
        SetUnpackerFields(list, list.Add(false), 1, loadText(u.Title), u.Ext, true, u.SupLN != 0, u.Exe, u.Args,
                          u.Ansi != 0);
    }
}

// native _wcsnicmp(ext, L"*.zip", 5) == 0 (the pattern is ASCII)
inline bool StartsWithZipMask(const std::wstring& ext)
{
    const wchar_t* zip = L"*.zip";
    if (ext.size() < 5)
        return false;
    for (size_t i = 0; i < 5; i++)
    {
        wchar_t c = ext[i];
        if (c >= L'A' && c <= L'Z')
            c = static_cast<wchar_t>(c - L'A' + L'a');
        if (c != zip[i])
            return false;
    }
    return true;
}
} // namespace packer_detail

// the unpackers' defaults and upgrades from salamVersion on (native CUnpackerConfig::AddDefault, packers.cpp)
inline void UpgradeUnpackers(UnpackerList& list, int salamVersion, const std::function<std::wstring(int)>& loadText)
{
    using namespace packer_detail;
    // 1.6b1 configurations: the extensions were not masks ("EXT" -> "*.EXT", each ;-separated part)
    if (salamVersion == 2)
        for (UnpackerEntry& e : list.items)
        {
            if (e.ext.empty())
                continue;
            std::wstring result = L"*.";
            for (wchar_t c : e.ext)
            {
                result += c;
                if (c == L';')
                    result += L"*.";
            }
            e.ext = result;
        }
    // the plugin unpackers first, to keep them sorted (old types: 0 ZIP, 2 TAR, 3 PAK)
    switch (salamVersion)
    {
    case 0: // default configuration
    case 1: // v1.52 had no packers
        SetUnpackerFields(list, list.Add(false), 0, L"ZIP (Plugin)", L"*.zip", true, false, L"", L"", false);
        [[fallthrough]];
    case 2: // added after beta 1: pk3 and jar for the (first) ZIP, then PAK
        for (UnpackerEntry& e : list.items)
            if (StartsWithZipMask(e.ext))
            {
                e.ext += L";*.pk3;*.jar";
                break;
            }
        SetUnpackerFields(list, list.Add(false), 3, L"PAK (Plugin)", L"*.pak", true, false, L"", L"", false);
        [[fallthrough]];
    case 3:
    case 4:
    case 5:
        SetUnpackerFields(list, list.Add(false), 2, L"TAR (Plugin)",
                          L"*.TAR;*.TGZ;*.TBZ;*.TAZ;"
                          L"*.TAR.GZ;*.TAR.BZ;*.TAR.BZ2;*.TAR.Z;"
                          L"*_TAR.GZ;*_TAR.BZ;*_TAR.BZ2;*_TAR.Z;"
                          L"*_TAR_GZ;*_TAR_BZ;*_TAR_BZ2;*_TAR_Z;"
                          L"*.TAR_GZ;*.TAR_BZ;*.TAR_BZ2;*.TAR_Z;"
                          L"*.GZ;*.BZ;*.BZ2;*.Z;"
                          L"*.RPM;*.CPIO",
                          true, false, L"", L"", false);
        break;
    default:
        break;
    }
    // then the external ones and the upgrades
    switch (salamVersion)
    {
    case 0:
    case 1:
        AddDefaultUnpackers(list, 0, 7, loadText);
        [[fallthrough]];
    case 2: // added after beta 1
        AddDefaultUnpackers(list, 7, 12, loadText);
        [[fallthrough]];
    case 3:
    case 4: // the $(SpawnName) variable no longer exists
        for (int index = 0; index < list.Count(); index++)
        {
            const UnpackerEntry& e = list.items[index];
            if (e.type != 1 || !StartsWith(e.cmdExecExtract, L"$(SpawnName) "))
                continue;
            const UnpackerEntry was = e;
            SetUnpackerFields(list, index, was.type, was.title, was.ext, true, was.supportLongNames,
                              was.cmdExecExtract.substr(13), was.cmdArgsExtract, was.needANSIListFile);
        }
        [[fallthrough]];
    case 5:
    case 6:
    case 7:
    case 8: // the exe names became variables
        for (int index = 0; index < list.Count(); index++)
        {
            const UnpackerEntry& e = list.items[index];
            if (!e.IsExternal())
                continue;
            std::wstring cmd = e.cmdExecExtract;
            if (ExeToVariable(cmd, e.supportLongNames))
            {
                const UnpackerEntry was = e;
                SetUnpackerFields(list, index, was.type, was.title, was.ext, was.oldType, was.supportLongNames, cmd,
                                  was.cmdArgsExtract, was.needANSIListFile);
            }
        }
        [[fallthrough]];
    case 9: // the ANSI file list for ACE32 and PKZIP25; a plugin's "<name> (Internal)" became "<name> (Plugin)"
        for (UnpackerEntry& e : list.items)
            if (e.IsExternal() &&
                (e.cmdExecExtract == L"$(Zip32bitExecutable)" || e.cmdExecExtract == L"$(Ace32bitExecutable)"))
                e.needANSIListFile = true;
        for (UnpackerEntry& e : list.items)
        {
            if (e.IsExternal())
                continue;
            size_t pos = e.title.find(L"(Internal)");
            if (pos != std::wstring::npos && pos + 10 == e.title.length())
                e.title.replace(pos, 10, L"(Plugin)");
        }
        [[fallthrough]];
    case 10:
    case 11:
    case 12:
    case 13:
    case 14:
    case 15:
    case 16:
    case 17:
    case 18:
    case 19:
    case 20:
    case 21:
    case 22:
    case 23:
    case 24:
    case 25:
    case 26:
    case 27:
    case 28:
    case 29:
    case 30:
    case 31:
    case 32:
    case 33: // PKZIP25 gained "-nozipextension -directories" and "*.pk3;*.jar"
        // native checks CUSTOMPACKER_EXTERNAL here (the same 0 as CUSTOMUNPACKER_EXTERNAL)
        for (UnpackerEntry& e : list.items)
            if (e.IsExternal() && e.cmdExecExtract == L"$(Zip32bitExecutable)" &&
                e.cmdArgsExtract == L"-ext -path \"$(ArchiveFullName)\" @\"$(ListFullName)\"" && e.ext == L"*.zip")
            {
                e.cmdArgsExtract = L"-ext -nozipextension -directories -path \"$(ArchiveFullName)\" @\"$(ListFullName)\"";
                e.ext = L"*.zip;*.pk3;*.jar";
            }
        break;
    default:
        break;
    }
    if (salamVersion > 1 && salamVersion < 81) // since RAR 5.0 file lists need -scol (OEM)
        for (UnpackerEntry& e : list.items)
            if (e.IsExternal() && e.cmdExecExtract == L"$(Rar32bitExecutable)" &&
                e.cmdArgsExtract == L"x \"$(ArchiveFullName)\" @\"$(ListFullName)\"")
                e.cmdArgsExtract = L"x -scol \"$(ArchiveFullName)\" @\"$(ListFullName)\"";
}

static_assert(PackerTypeExternal == UnpackerTypeExternal, "native's PKZIP25 and RAR steps compare unpackers with "
                                                          "the packers' external type");

// converts old stored types (version < 6 / AddDefault defaults: 0 ZIP, 1 external, 2 TAR, 3 PAK) to the
// plugin-index convention (-pluginIndex - 1) or external (0), as CPlugins::Load does
// (plugins_registry_dispatch.cpp:1990-2016, 2065-2114)
template <class List>
inline void ConvertOldEntryTypes(List& list, bool defaultConfig, int zipPluginIndex = 0, int tarPluginIndex = 1,
                                 int pakPluginIndex = 2, bool keepUnresolvedPlugin = false)
{
    for (int i = 0; i < list.Count(); i++)
    {
        auto& e = list.items[static_cast<size_t>(i)];
        if (!e.oldType)
            continue;
        if (!defaultConfig)
        {
            if (e.type != PackerTypeExternalOld)
            {
                list.Delete(i--);
                continue;
            }
            e.type = PackerTypeExternal;
            e.oldType = false;
            continue;
        }
        e.oldType = false;
        switch (e.type)
        {
        case 0: // ZIP
            if (zipPluginIndex >= 0)
                e.type = -zipPluginIndex - 1;
            else if (!keepUnresolvedPlugin)
                list.Delete(i--);
            else
                e.type = -1;
            break;
        case 1: // external
            e.type = PackerTypeExternal;
            break;
        case 2: // TAR
            if (tarPluginIndex >= 0)
                e.type = -tarPluginIndex - 1;
            else if (!keepUnresolvedPlugin)
                list.Delete(i--);
            else
                e.type = -2;
            break;
        case 3: // PAK
            if (pakPluginIndex >= 0)
                e.type = -pakPluginIndex - 1;
            else if (!keepUnresolvedPlugin)
                list.Delete(i--);
            else
                e.type = -3;
            break;
        default:
            list.Delete(i--);
            break;
        }
    }
}

// Predefined Packers (External Archivers Locations): UID 1..12 -> variable name(s) and default executable name
// (pack.h ARC_UID_*, pack_format_config.cpp:114-118, 831-875)
inline constexpr const wchar_t* PredefinedPackersKey = L"Predefined Packers";
inline constexpr const wchar_t* PredefinedPackerUidValue = L"Packer UID";
inline constexpr const wchar_t* PredefinedPackerExeValue = L"Packer Executable";
inline constexpr const wchar_t* PredefinedUnpackerExeValue = L"Unpacker Executable";
inline constexpr const wchar_t* PredefinedExesSameValue = L"Use Packer Executable To Unpack";

struct PredefinedArchiverSpec
{
    DWORD uid;
    const wchar_t* packVar;
    const wchar_t* unpackVar; // nullptr when exes are the same
    const wchar_t* defaultPackExe;
    const wchar_t* defaultUnpackExe;
};

inline constexpr PredefinedArchiverSpec PredefinedArchivers[] = {
    {1, L"Jar32bitExecutable", nullptr, L"jar32", nullptr},
    {2, L"Rar32bitExecutable", nullptr, L"rar", nullptr},
    {3, L"Arj16bitExecutable", nullptr, L"arj", nullptr},
    {4, L"Lha16bitExecutable", nullptr, L"lha", nullptr},
    {5, L"UC216bitExecutable", nullptr, L"uc", nullptr},
    {6, L"Jar16bitExecutable", nullptr, L"jar16", nullptr},
    {7, L"Rar16bitExecutable", nullptr, L"rar", nullptr},
    {8, L"Zip32bitExecutable", nullptr, L"pkzip25", nullptr},
    {9, L"Zip16bitExecutable", L"Unzip16bitExecutable", L"pkzip", L"pkunzip"},
    {10, L"Arj32bitExecutable", nullptr, L"arj32", nullptr},
    {11, L"Ace32bitExecutable", nullptr, L"ace32", nullptr},
    {12, L"Ace16bitExecutable", nullptr, L"ace", nullptr},
};

using ArchiverExecutables = std::vector<std::pair<std::wstring, std::wstring>>;

inline ArchiverExecutables DefaultArchiverExecutables()
{
    ArchiverExecutables result;
    for (const PredefinedArchiverSpec& spec : PredefinedArchivers)
    {
        result.emplace_back(spec.packVar, spec.defaultPackExe);
        if (spec.unpackVar != nullptr)
            result.emplace_back(spec.unpackVar, spec.defaultUnpackExe);
    }
    return result;
}

inline std::wstring ArchiverExecutable(const ArchiverExecutables& programs, const std::wstring& name)
{
    for (const auto& [variable, path] : programs)
        if (variable == name)
            return path;
    return {};
}

inline void SetArchiverExecutable(ArchiverExecutables& programs, const wchar_t* name, const std::wstring& path)
{
    for (auto& [variable, current] : programs)
        if (variable == name)
        {
            current = path;
            return;
        }
    programs.emplace_back(name, path);
}

inline RegistryResult SaveArchiverExecutable(IRegistry& reg, HKEY item, DWORD uid, const wchar_t* pack, const wchar_t* unpack)
{
    auto status = reg.SetDWord(item, PredefinedPackerUidValue, uid);
    if (status.success)
        status = reg.SetString(item, PredefinedPackerExeValue, pack);
    if (status.success)
        status = reg.SetDWord(item, PredefinedExesSameValue, unpack == nullptr ? 1 : 0);
    if (status.success && unpack != nullptr)
        status = reg.SetString(item, PredefinedUnpackerExeValue, unpack);
    return status;
}

// Reads stored External Archivers Locations overrides (variable name -> executable path).
inline ArchiverExecutables SalReadArchiverExecutables(IRegistry& reg, HKEY root)
{
    auto result = DefaultArchiverExecutables();
    HKEY pack = NULL, key = NULL;
    if (!reg.OpenKeyRead(root, PackAndUnpackKey, pack).success)
        return result;
    const bool opened = reg.OpenKeyRead(pack, PredefinedPackersKey, key).success;
    reg.CloseKey(pack);
    if (!opened)
        return result;
    for (int i = 1;; i++)
    {
        HKEY item = NULL;
        if (!reg.OpenKeyRead(key, std::to_wstring(i).c_str(), item).success)
            break;
        DWORD uid = 0, same = 1;
        std::wstring packExe, unpackExe;
        const bool hasUid = reg.GetDWord(item, PredefinedPackerUidValue, uid).success;
        const bool hasPack = reg.GetString(item, PredefinedPackerExeValue, packExe).success;
        reg.GetDWord(item, PredefinedExesSameValue, same);
        if (!same)
            reg.GetString(item, PredefinedUnpackerExeValue, unpackExe);
        reg.CloseKey(item);
        if (hasUid)
        {
            for (const PredefinedArchiverSpec& spec : PredefinedArchivers)
            {
                if (spec.uid != uid)
                    continue;
                if (hasPack && !packExe.empty())
                    SetArchiverExecutable(result, spec.packVar, packExe);
                if (!same && spec.unpackVar != nullptr && !unpackExe.empty())
                    SetArchiverExecutable(result, spec.unpackVar, unpackExe);
                break;
            }
        }
    }
    reg.CloseKey(key);
    return result;
}

// Numbered keys need not be in UID order. Update only edited records, preserving other installations' entries.
inline RegistryResult SalWriteArchiverExecutables(IRegistry& reg, HKEY root, const ArchiverExecutables& before,
                                                  const ArchiverExecutables& programs)
{
    HKEY pack = nullptr, key = nullptr;
    auto status = reg.CreateKey(root, PackAndUnpackKey, pack);
    if (!status.success)
        return status;
    status = reg.CreateKey(pack, PredefinedPackersKey, key);
    reg.CloseKey(pack);
    if (!status.success)
        return status;
    std::vector<DWORD> uids;
    for (;;)
    {
        HKEY item = nullptr;
        const auto opened = reg.OpenKeyRead(key, std::to_wstring(uids.size() + 1).c_str(), item);
        if (!opened.success)
        {
            if (!opened.notFound() && opened.errorCode != ERROR_PATH_NOT_FOUND)
                status = opened;
            break;
        }
        DWORD uid = 0;
        status = reg.GetDWord(item, PredefinedPackerUidValue, uid);
        reg.CloseKey(item);
        if (!status.success && !status.notFound())
            break;
        uids.push_back(uid);
        status = opened;
    }
    for (const auto& spec : PredefinedArchivers)
    {
        if (!status.success)
            break;
        auto path = ArchiverExecutable(programs, spec.packVar);
        auto other = spec.unpackVar ? ArchiverExecutable(programs, spec.unpackVar) : std::wstring();
        const bool packChanged = path != ArchiverExecutable(before, spec.packVar);
        const bool unpackChanged = spec.unpackVar && other != ArchiverExecutable(before, spec.unpackVar);
        if (!packChanged && !unpackChanged)
            continue;
        size_t index = uids.size();
        for (size_t i = 0; i < uids.size(); ++i)
            if (uids[i] == spec.uid)
                index = i;
        HKEY item = nullptr;
        status = reg.CreateKey(key, std::to_wstring(index + 1).c_str(), item);
        if (status.success)
        {
            if (index < uids.size() && spec.unpackVar && packChanged != unpackChanged)
            {
                const auto read = reg.GetString(item, packChanged ? PredefinedUnpackerExeValue : PredefinedPackerExeValue,
                                                packChanged ? other : path);
                if (!read.success && !read.notFound())
                    status = read;
            }
            if (status.success)
                status = SaveArchiverExecutable(reg, item, spec.uid, path.c_str(), spec.unpackVar ? other.c_str() : nullptr);
            reg.CloseKey(item);
            if (index == uids.size())
                uids.push_back(spec.uid);
        }
    }
    reg.CloseKey(key);
    return status;
}

// A program browsed for an external packer's or unpacker's Command (FormatBrowsedFileName, EIF_BROWSE_TEMPLATE and
// EIF_BROWSE_QUOTED): a literal '$' doubled; on Windows quoted where the command line needs it, or a path with a space
// would start another program
inline std::wstring PackerBrowsedCommand(PathFlavor flavor, const std::wstring& file)
{
    const std::wstring literal = HotPathLiteralExpression(file);
    return flavor == PathFlavor::Windows ? sally::input::QuoteCommandLinePath(literal) : literal;
}

// The program of an expanded Command: the quotes around the whole of it are the command line's, not the path's
inline std::wstring PackerProgram(const std::wstring& expanded)
{
    if (expanded.size() > 2 && expanded.front() == L'"' && expanded.find(L'"', 1) == expanded.size() - 1)
        return expanded.substr(1, expanded.size() - 2);
    return expanded;
}

// DecodeBrowsedFileName: the path a Command names, where browsing starts
inline std::wstring PackerCommandPath(const std::wstring& command)
{
    std::wstring path = PackerProgram(command);
    for (size_t at = 0; (at = path.find(L"$$", at)) != std::wstring::npos; at++)
        path.erase(at, 1);
    return path;
}

// expands $(Variable) references in a custom external packer/unpacker command line
// (rule/menu-cmd-custom-packers/values, rule/archive-support/variables)
inline std::wstring ExpandPackerCommand(const std::wstring& input, const std::wstring& archiveFull,
                                        const std::wstring& archiveFile, const std::wstring& archivePath,
                                        const std::wstring& listFull,
                                        const std::function<std::wstring(const std::wstring&)>& resolveExecutable)
{
    std::wstring out;
    out.reserve(input.size() + 64);
    for (size_t i = 0; i < input.size();)
    {
        if (input[i] == L'$' && i + 1 < input.size() && input[i + 1] == L'$')
        {
            out.push_back(L'$');
            i += 2;
            continue;
        }
        if (input[i] == L'$' && i + 1 < input.size() && input[i + 1] == L'(')
        {
            const size_t close = input.find(L')', i + 2);
            if (close != std::wstring::npos)
            {
                const std::wstring var = input.substr(i + 2, close - (i + 2));
                if (var == L"ArchiveFullName" || var == L"ArchiveDOSFullName")
                    out += archiveFull;
                else if (var == L"ArchiveFileName" || var == L"ArchiveDOSFileName")
                    out += archiveFile;
                else if (var == L"ArchivePath")
                    out += archivePath;
                else if (var == L"ListFullName" || var == L"ListDOSFullName")
                    out += listFull;
                else if (resolveExecutable)
                {
                    const std::wstring resolved = resolveExecutable(var);
                    out += !resolved.empty() ? resolved : input.substr(i, close - i + 1);
                }
                else
                    out += input.substr(i, close - i + 1);
                i = close + 1;
                continue;
            }
        }
        out.push_back(input[i++]);
    }
    return out;
}
} // namespace sally::packers
