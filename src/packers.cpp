// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"

#include "common/text/CaseFolding.h"
#include "common/IRegistry.h"
#include "common/PackerConfig.h"
#include "cfgdlg.h"
#include "plugins.h"
#include "zip.h"
#include "pack.h"

// custom packers / unpackers
const wchar_t* SALAMANDER_CPU_TITLE = sally::packers::PackerValueTitle;
const wchar_t* SALAMANDER_CPU_EXT = sally::packers::PackerValueExt;
const wchar_t* SALAMANDER_CPU_TYPE = sally::packers::PackerValueType;
const wchar_t* SALAMANDER_CPU_SUPLONG = sally::packers::PackerValueSupportLongNames;
const wchar_t* SALAMANDER_CPU_ANSILIST = sally::packers::PackerValueNeedANSIList;
// custom packers only
const wchar_t* SALAMANDER_CP_EXECCOPY = sally::packers::PackerValueCopyCommand;
const wchar_t* SALAMANDER_CP_ARGSCOPY = sally::packers::PackerValueCopyArguments;
const wchar_t* SALAMANDER_CP_SUPMOVE = sally::packers::PackerValueSupportMove;
const wchar_t* SALAMANDER_CP_EXECMOVE = sally::packers::PackerValueMoveCommand;
const wchar_t* SALAMANDER_CP_ARGSMOVE = sally::packers::PackerValueMoveArguments;
// custom unpackers only
const wchar_t* SALAMANDER_CU_EXECEXTRACT = sally::packers::UnpackerValueExtractCommand;
const wchar_t* SALAMANDER_CU_ARGSEXTRACT = sally::packers::UnpackerValueExtractArguments;
static_assert(sally::packers::PackerTypeExternal == CUSTOMPACKER_EXTERNAL, "the shared external type is native's");

// The pre-2.5b44 upgrade step that lowercases a custom packer's/unpacker's extension.
//
// sally::text::Fold is LCMAP_UPPERCASE - it builds a comparison KEY, not a display form - so
// using it here inverted the upgrade. The extension it produces is user-visible and is written
// back to the configuration on save: the Pack dialog started proposing "Documents.ZIP" where the
// entire purpose of this step is to turn a legacy "ZIP" into "zip".
static void LowerCaseExtensionForUpgrade(std::wstring& ext)
{
    if (!ext.empty())
        SalCharLowerBuff(ext.data(), (DWORD)ext.size());
}

// the exe-to-variable table, the historical order and the custom packers' and unpackers' defaults are
// common/PackerConfig.h's
static_assert(std::size(sally::packers::ExeVariables) == 13, "12 executables and the terminator");
static_assert(std::size(sally::packers::DefaultOrder) == 12, "one place per custom packer/unpacker");
static_assert(std::size(sally::packers::DefaultPackers) == std::size(sally::packers::DefaultOrder),
              "every custom packer has its place in the historical order");
static_assert(std::size(sally::packers::DefaultUnpackers) == std::size(sally::packers::DefaultOrder),
              "every custom unpacker has its place in the historical order");

//
// ****************************************************************************
// CPackerConfig
//

CPackerConfig::CPackerConfig(/*BOOL disableDefaultValues*/)
{
    Move = FALSE;
    /*
  if (!disableDefaultValues)
    AddDefault(0);
*/
}

void CPackerConfig::InitializeDefaultValues()
{
    AddDefault(0);
}

// the defaults and the version-staged upgrades are common/PackerConfig.h's UpgradePackers
void CPackerConfig::AddDefault(int SalamVersion)
{
    sally::packers::UpgradePackers(Packers, SalamVersion, [](int id) { return std::wstring(LoadStrW(id)); });
}

BOOL CPackerConfig::Load(CPackerConfig& src)
{
    CALL_STACK_MESSAGE1("CPackerConfig::Load()");
    Move = src.Move;
    Packers.preferred = src.Packers.preferred;

    DeleteAllPackers();
    int i;
    for (i = 0; i < src.GetPackersCount(); i++)
    {
        int index = AddPacker();
        if (index == -1)
            return FALSE;
        if (!SetPacker(index, src.GetPackerType(i), src.GetPackerTitle(i), src.GetPackerExt(i), FALSE,
                       src.GetPackerSupLongNames(i), src.GetPackerSupMove(i),
                       src.GetPackerCmdExecCopy(i), src.GetPackerCmdArgsCopy(i),
                       src.GetPackerCmdExecMove(i), src.GetPackerCmdArgsMove(i),
                       src.GetPackerNeedANSIListFile(i)))
            return FALSE;
    }
    return TRUE;
}

int CPackerConfig::AddPacker(BOOL toFirstIndex)
{
    CALL_STACK_MESSAGE2("CPackerConfig::AddPacker(%d)", toFirstIndex);
    return Packers.Add(toFirstIndex != FALSE);
}

BOOL CPackerConfig::MovePacker(int srcIndex, int dstIndex)
{
    Packers.Move(srcIndex, dstIndex);
    return TRUE;
}

void CPackerConfig::DeletePacker(int index)
{
    Packers.Delete(index);
}

BOOL CPackerConfig::SetPacker(int index, int type, const wchar_t* title, const wchar_t* ext, BOOL old,
                              BOOL supportLongNames, BOOL supportMove,
                              const wchar_t* cmdExecCopy, const wchar_t* cmdArgsCopy,
                              const wchar_t* cmdExecMove, const wchar_t* cmdArgsMove,
                              BOOL needANSIListFile)
{
    CALL_STACK_MESSAGE13("CPackerConfig::SetPacker(%d, %d, %ls, %ls, %d, %d, %d, %ls, %ls, %ls, %ls, %d)",
                         index, type, title, ext, old, supportLongNames, supportMove,
                         cmdExecCopy, cmdArgsCopy, cmdExecMove, cmdArgsMove, needANSIListFile);
    sally::packers::PackerEntry e;
    e.type = type;
    e.title = title;
    e.ext = ext;
    e.cmdExecCopy = cmdExecCopy ? cmdExecCopy : L"";
    e.cmdArgsCopy = cmdArgsCopy ? cmdArgsCopy : L"";
    e.supportMove = supportMove != FALSE;
    e.cmdExecMove = cmdExecMove ? cmdExecMove : L"";
    e.cmdArgsMove = cmdArgsMove ? cmdArgsMove : L"";
    e.supportLongNames = supportLongNames != FALSE;
    e.needANSIListFile = needANSIListFile != FALSE;
    return Packers.Set(index, e, old != FALSE) ? TRUE : FALSE;
}

void CPackerConfig::StorePacker(int index, int type, const wchar_t* title, const wchar_t* ext, BOOL old,
                                BOOL supportLongNames, BOOL supportMove,
                                const wchar_t* cmdExecCopy, const wchar_t* cmdArgsCopy,
                                const wchar_t* cmdExecMove, const wchar_t* cmdArgsMove,
                                BOOL needANSIListFile)
{
    sally::packers::PackerEntry e;
    e.type = type;
    e.title = title;
    e.ext = ext;
    e.cmdExecCopy = cmdExecCopy ? cmdExecCopy : L"";
    e.cmdArgsCopy = cmdArgsCopy ? cmdArgsCopy : L"";
    e.supportMove = supportMove != FALSE;
    e.cmdExecMove = cmdExecMove ? cmdExecMove : L"";
    e.cmdArgsMove = cmdArgsMove ? cmdArgsMove : L"";
    e.supportLongNames = supportLongNames != FALSE;
    e.needANSIListFile = needANSIListFile != FALSE;
    Packers.Store(index, e, old != FALSE);
}

BOOL CPackerConfig::SetPackerTitle(int index, const wchar_t* title)
{
    Packers.items[index].title = title;
    return TRUE;
}

BOOL CPackerConfig::ExecutePacker(CFilesWindow* panel, const wchar_t* zipFile, BOOL move,
                                  const wchar_t* sourcePath, SalEnumSelection2 next, void* param,
                                  SalEnumLastNameW lastNameW)
{
    CALL_STACK_MESSAGE4("CPackerConfig::ExecutePacker(, %ls, %d, %ls, , ,)",
                        zipFile, move, sourcePath);
    if (Packers.preferred >= 0 && Packers.preferred < Packers.Count())
    {
        const sally::packers::PackerEntry* data = &Packers.items[Packers.preferred];
        if (data->type == CUSTOMPACKER_EXTERNAL)
        {
            std::wstring command;
            if (move)
            {
                if (!data->supportMove)
                {
                    TRACE_E("Using \"Move to archive\" with packer, which does not support it !!!");
                    return FALSE;
                }
                command = data->cmdExecMove + L" " + data->cmdArgsMove;
            }
            else
            {
                command = data->cmdExecCopy + L" " + data->cmdArgsCopy;
            }
            BOOL ret = PackUniversalCompress(NULL, command.c_str(), NULL, sourcePath, FALSE,
                                             data->supportLongNames, zipFile, sourcePath, NULL,
                                             next, param, data->needANSIListFile, lastNameW);
            return ret;
        }
        else
        {
            CPluginData* plugin = Plugins.Get(-data->type - 1);
            if (plugin != NULL && plugin->SupportCustomPack)
            {
                return plugin->PackToArchive(panel, zipFile, L"", move, sourcePath, next, param);
            }
            else
                TRACE_E("Unexpected situation in CPackerConfig::ExecutePacker().");
        }
    }
    return FALSE;
}

// one entry's registry layout lives in common/PackerConfig.h (shared with the Qt frontend)
BOOL CPackerConfig::Save(int index, HKEY hKey)
{
    sally::packers::PackerEntry e;
    e.type = GetPackerType(index);
    e.title = GetPackerTitle(index);
    e.ext = GetPackerExt(index);
    if (e.type == CUSTOMPACKER_EXTERNAL)
    {
        e.supportLongNames = GetPackerSupLongNames(index) != FALSE;
        e.needANSIListFile = GetPackerNeedANSIListFile(index) != FALSE;
        e.cmdExecCopy = GetPackerCmdExecCopy(index);
        e.cmdArgsCopy = GetPackerCmdArgsCopy(index);
        e.supportMove = GetPackerSupMove(index) != FALSE;
        if (e.supportMove)
        {
            e.cmdExecMove = GetPackerCmdExecMove(index);
            e.cmdArgsMove = GetPackerCmdArgsMove(index);
        }
    }
    return sally::packers::SavePacker(*gRegistry, hKey, e) ? TRUE : FALSE;
}

// reads the entry with the shared layout, then adds it to the list
BOOL CPackerConfig::Load(HKEY hKey)
{
    sally::packers::PackerList loaded;
    if (!sally::packers::LoadPacker(*gRegistry, hKey, Configuration.ConfigVersion, LowerCaseExtensionForUpgrade, loaded))
        return FALSE;
    const sally::packers::PackerEntry& e = loaded.items[0];
    int index;
    if ((index = AddPacker()) == -1)
        return FALSE;
    return SetPacker(index, e.type, e.title.c_str(), e.ext.c_str(), e.oldType,
                     e.supportLongNames, e.supportMove,
                     e.cmdExecCopy.c_str(), e.cmdArgsCopy.c_str(),
                     e.cmdExecMove.c_str(), e.cmdArgsMove.c_str(), e.needANSIListFile);
}

//
// ****************************************************************************
// CUnpackerConfig
//

CUnpackerConfig::CUnpackerConfig(/*BOOL disableDefaultValues*/)
{
    /*
  if (!disableDefaultValues)
    AddDefault(0);
*/
}

void CUnpackerConfig::InitializeDefaultValues()
{
    AddDefault(0);
}

// the defaults and the version-staged upgrades are common/PackerConfig.h's UpgradeUnpackers
void CUnpackerConfig::AddDefault(int SalamVersion)
{
    sally::packers::UpgradeUnpackers(Unpackers, SalamVersion, [](int id) { return std::wstring(LoadStrW(id)); });
}

BOOL CUnpackerConfig::Load(CUnpackerConfig& src)
{
    Unpackers.preferred = src.Unpackers.preferred;

    DeleteAllUnpackers();
    int i;
    for (i = 0; i < src.GetUnpackersCount(); i++)
    {
        int index = AddUnpacker();
        if (index == -1)
            return FALSE;
        if (!SetUnpacker(index, src.GetUnpackerType(i), src.GetUnpackerTitle(i), src.GetUnpackerExt(i),
                         FALSE, src.GetUnpackerSupLongNames(i),
                         src.GetUnpackerCmdExecExtract(i), src.GetUnpackerCmdArgsExtract(i),
                         src.GetUnpackerNeedANSIListFile(i)))
            return FALSE;
    }
    return TRUE;
}

int CUnpackerConfig::AddUnpacker(BOOL toFirstIndex)
{
    CALL_STACK_MESSAGE2("CUnpackerConfig::AddUnpacker(%d)", toFirstIndex);
    return Unpackers.Add(toFirstIndex != FALSE);
}

BOOL CUnpackerConfig::MoveUnpacker(int srcIndex, int dstIndex)
{
    Unpackers.Move(srcIndex, dstIndex);
    return TRUE;
}

void CUnpackerConfig::DeleteUnpacker(int index)
{
    Unpackers.Delete(index);
}

BOOL CUnpackerConfig::SetUnpacker(int index, int type, const wchar_t* title, const wchar_t* ext, BOOL old,
                                  BOOL supportLongNames,
                                  const wchar_t* cmdExecExtract, const wchar_t* cmdArgsExtract,
                                  BOOL needANSIListFile)
{
    CALL_STACK_MESSAGE10("CUnpackerConfig::SetUnpacker(%d, %d, %ls, %ls, %d, %d, %ls, %ls, %d)",
                         index, type, title, ext, old, supportLongNames, cmdExecExtract, cmdArgsExtract,
                         needANSIListFile);
    sally::packers::UnpackerEntry e;
    e.type = type;
    e.title = title;
    e.ext = ext;
    e.cmdExecExtract = cmdExecExtract ? cmdExecExtract : L"";
    e.cmdArgsExtract = cmdArgsExtract ? cmdArgsExtract : L"";
    e.supportLongNames = supportLongNames != FALSE;
    e.needANSIListFile = needANSIListFile != FALSE;
    return Unpackers.Set(index, e, old != FALSE) ? TRUE : FALSE;
}

void CUnpackerConfig::StoreUnpacker(int index, int type, const wchar_t* title, const wchar_t* ext, BOOL old,
                                    BOOL supportLongNames,
                                    const wchar_t* cmdExecExtract, const wchar_t* cmdArgsExtract,
                                    BOOL needANSIListFile)
{
    sally::packers::UnpackerEntry e;
    e.type = type;
    e.title = title;
    e.ext = ext;
    e.cmdExecExtract = cmdExecExtract ? cmdExecExtract : L"";
    e.cmdArgsExtract = cmdArgsExtract ? cmdArgsExtract : L"";
    e.supportLongNames = supportLongNames != FALSE;
    e.needANSIListFile = needANSIListFile != FALSE;
    Unpackers.Store(index, e, old != FALSE);
}

BOOL CUnpackerConfig::SetUnpackerTitle(int index, const wchar_t* title)
{
    Unpackers.items[index].title = title;
    return TRUE;
}

BOOL CUnpackerConfig::ExecuteUnpacker(HWND parent, CFilesWindow* panel, const wchar_t* zipFile, const wchar_t* mask,
                                      const wchar_t* targetDir, BOOL delArchiveWhenDone, CDynamicString* archiveVolumes)
{
    CALL_STACK_MESSAGE5("CUnpackerConfig::ExecuteUnpacker(, %ls, %ls, %ls, %d, )",
                        zipFile, mask, targetDir, delArchiveWhenDone);
    if (Unpackers.preferred != -1 && Unpackers.preferred < Unpackers.Count())
    {
        const sally::packers::UnpackerEntry* data = &Unpackers.items[Unpackers.preferred];
        if (data->type == CUSTOMUNPACKER_EXTERNAL)
        {
            // Custom commands receive include masks, not Sally's exclusion
            // grammar. Reject it before creating files or starting a process.
            if (mask != NULL && wcschr(mask, L'|') != NULL)
            {
                (*PackErrorHandlerPtr)(parent, IDS_PACKERR_EXCLUSIONMASK);
                return FALSE;
            }
            if (delArchiveWhenDone)
                TRACE_E("CUnpackerConfig::ExecuteUnpacker(): delArchiveWhenDone is TRUE for external archiver (unsupported, ignoring)");

            wchar_t* tmpMask = DupStr(mask);
            std::wstring command = data->cmdExecExtract + L" " + data->cmdArgsExtract;
            if (tmpMask == NULL)
            {
                TRACE_E(LOW_MEMORY);
                return FALSE;
            }

            // we must store the pointer for deallocation; it will be destroyed
            wchar_t* tmpMask2 = tmpMask;
            BOOL ret = PackUniversalUncompress(parent, command.c_str(), NULL, targetDir, FALSE, panel,
                                               data->supportLongNames, zipFile, targetDir,
                                               NULL, PackEnumMask, &tmpMask, data->needANSIListFile);
            free(tmpMask2);
            return ret;
        }
        else
        {
            CPluginData* plugin = Plugins.Get(-data->type - 1);
            if (plugin != NULL && plugin->SupportCustomUnpack)
            {
                return plugin->UnpackWholeArchive(panel, zipFile, mask, targetDir, delArchiveWhenDone, archiveVolumes);
            }
            else
                TRACE_E("Unexpected situation in CUnpackerConfig::ExecuteUnpacker().");
        }
    }
    return FALSE;
}

// one entry's registry layout lives in common/PackerConfig.h (shared with the Qt frontend)
BOOL CUnpackerConfig::Save(int index, HKEY hKey)
{
    return sally::packers::SaveUnpacker(*gRegistry, hKey, Unpackers.items[index]) ? TRUE : FALSE;
}

BOOL CUnpackerConfig::Load(HKEY hKey)
{
    return sally::packers::LoadUnpacker(*gRegistry, hKey, Configuration.ConfigVersion, LowerCaseExtensionForUpgrade,
                                        Unpackers)
               ? TRUE
               : FALSE;
}
