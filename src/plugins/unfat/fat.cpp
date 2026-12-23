// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

//****************************************************************************
//
// Copyright (c) 2004-2023 Open Salamander Authors
// Copyright (c) 2010-2023 Milan Kase <manison@manison.cz>
//
// This is a part of the Open Salamander SDK library.
//
//****************************************************************************

#include "fat_chain.h"
#include "precomp.h"

#include "fat.h"
#include "unfat.h"
#include "unfat_text.h"

#include "unfat.rh"
#include "unfat.rh2"
#include "lang/lang.rh"

CFATImage::CFATImage()
{
    ZeroMemory(&File, sizeof(File));
    FATType = fteFATUnknow;
    VolumeStart.Set(0, 0);
}

CFATImage::~CFATImage()
{
    Close();
}

void CFATImage::Close()
{
    SalamanderSafeFile->SafeFileClose(&File);
}

// a long name's UTF-16 units (little-endian on disk) as wchar_t: one unit each, whatever wchar_t's width
static void CopyLongNameUnits(wchar_t* to, const char* from, int count)
{
    for (int i = 0; i < count; i++)
        to[i] = static_cast<wchar_t>(static_cast<unsigned char>(from[2 * i]) |
                                     (static_cast<unsigned char>(from[2 * i + 1]) << 8));
}

// where wchar_t is UTF-32 (POSIX), a surrogate pair of the UTF-16 name joined into its one character, in place
static void JoinSurrogates(wchar_t* text)
{
    if (sizeof(wchar_t) != 4)
        return;
    wchar_t* to = text;
    for (const wchar_t* at = text; *at != 0; at++)
    {
        const unsigned int high = static_cast<unsigned int>(at[0]), low = static_cast<unsigned int>(at[1]);
        if (high >= 0xD800 && high <= 0xDBFF && low >= 0xDC00 && low <= 0xDFFF)
        {
            *to++ = static_cast<wchar_t>(0x10000 + ((high - 0xD800) << 10) + (low - 0xDC00));
            at++;
        }
        else
            *to++ = *at;
    }
    *to = 0;
}

BOOL CFATImage::Open(const wchar_t* fileName, BOOL quiet, HWND hParent)
{
    VolumeStart.Set(0, 0);

    // open the image; if there is a problem offer only the OK button
    if (!SalamanderSafeFile->SafeFileOpen(&File, fileName, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING,
                                          FILE_FLAG_RANDOM_ACCESS, hParent, BUTTONS_OK, NULL, NULL))
    {
        return FALSE;
    }

    DWORD read; // number of bytes read

restart:
    // read the boot sector
    SalamanderSafeFile->SafeFileSeek(&File, &VolumeStart, FILE_BEGIN, NULL);
    if (!SalamanderSafeFile->SafeFileRead(&File, &BS, sizeof(BS), &read,
                                          hParent, BUTTONS_RETRYCANCEL, NULL, NULL))
    {
        Close();
        return FALSE;
    }

    // verify the consistency of the data
    if (read != sizeof(BS) ||
        (BS.JmpBoot[0] != 0xEB && BS.JmpBoot[0] != 0xE9) ||
        BS.BytsPerSec == 0 ||
        BS.SecPerClus == 0 ||
        BS.NumFATs == 0 ||
        (BS.TotSec16 == 0 && BS.TotSec32 == 0) ||
        (BS.TotSec16 != 0 && BS.TotSec32 != 0))
    {
        int id;
        if (VolumeStart.Value == 0)
        {
            id = IDS_ERROR_PARSING_FILE;
            if (0xFA == BS.JmpBoot[0])
            {
                BYTE marker[2];

                CQuadWord q1(0x200 - 2, 0);
                SalamanderSafeFile->SafeFileSeek(&File, &q1, FILE_BEGIN, NULL);
                SalamanderSafeFile->SafeFileRead(&File, marker, 2, &read, hParent, 0, NULL, NULL);
                if ((0x55 == marker[0]) && (0xAA == marker[1]))
                {
                    CPartitionEntry partitionTable[4];
                    CQuadWord q2(MBR_PARTITION_TABLE_OFFSET, 0);
                    SalamanderSafeFile->SafeFileSeek(&File, &q2, FILE_BEGIN, NULL);
                    SalamanderSafeFile->SafeFileRead(&File, partitionTable, sizeof(partitionTable), &read, hParent, 0, NULL, NULL);
                    if (PickFATVolume(partitionTable, 4, &VolumeStart))
                        goto restart;
                    id = IDS_ERROR_MBR_UNSUPPORTED;
                }
            }
        }
        else
        {
            id = IDS_ERROR_MBR_UNSUPPORTED;
        }
        Error(id, quiet, fileName, LangStr(IDS_ERROR_BS_CORRUPTED).c_str());
        Close();
        return FALSE;
    }

    if (BS.FATSz16 != 0)
    {
        if (!SalamanderSafeFile->SafeFileRead(&File, &FAT1216, sizeof(FAT1216), &read, hParent,
                                              SAFE_FILE_CHECK_SIZE | BUTTONS_RETRYCANCEL, NULL, NULL))
        {
            Close();
            return FALSE;
        }
    }
    else
    {
        if (!SalamanderSafeFile->SafeFileRead(&File, &FAT32, sizeof(FAT32), &read, hParent,
                                              SAFE_FILE_CHECK_SIZE | BUTTONS_RETRYCANCEL, NULL, NULL))
        {
            Close();
            return FALSE;
        }
    }

    if (BS.FATSz16 != 0)
        FATSz = BS.FATSz16;
    else
        FATSz = FAT32.FATSz32;

    if (BS.TotSec16 != 0)
        TotSec = BS.TotSec16;
    else
        TotSec = BS.TotSec32;

    RootDirSectors = ((BS.RootEntCnt * 32) + (BS.BytsPerSec - 1)) / BS.BytsPerSec;

    FirstDataSec = BS.RsvdSecCnt + (BS.NumFATs * FATSz) + RootDirSectors;
    DataSec = TotSec - (BS.RsvdSecCnt + (BS.NumFATs * FATSz) + RootDirSectors);

    CountOfClusters = DataSec / BS.SecPerClus;

    if (CountOfClusters < 4085)
        FATType = fteFAT12;
    else if (CountOfClusters < 65525)
        FATType = fteFAT16;
    else
        FATType = fteFAT32;

    // FAT Directory Structure
    if (FATType != fteFAT32)
        FirstRootDirSecNum = BS.RsvdSecCnt + (BS.NumFATs * BS.FATSz16);
    else
        FirstRootDirSecNum = FirstDataSec + (FAT32.RootClus - 2) * BS.SecPerClus;

    return TRUE;
}

#define ATTR_READ_ONLY 0x01
#define ATTR_HIDDEN 0x02
#define ATTR_SYSTEM 0x04
#define ATTR_VOLUME_ID 0x08
#define ATTR_DIRECTORY 0x10
#define ATTR_ARCHIVE 0x20
#define ATTR_LONG_NAME (ATTR_READ_ONLY | ATTR_HIDDEN | ATTR_SYSTEM | ATTR_VOLUME_ID)
#define ATTR_LONG_NAME_MASK (ATTR_READ_ONLY | ATTR_HIDDEN | ATTR_SYSTEM | ATTR_VOLUME_ID | ATTR_DIRECTORY | ATTR_ARCHIVE)
#define LAST_LONG_ENTRY 0x40
#define LONG_ENTRY_ORD_MASK 0x3F

#define FAT1216_ROOT_DIR -1

BOOL CFATImage::ListImage(CSalamanderDirectoryAbstract* dir, HWND hParent)
{
    TDirectArray<DWORD> rootDirFAT(50, 100);
    if (FATType != fteFAT32)
    {
        // FAT12 and FAT16 have the root directory stored contiguously
        rootDirFAT.Add(FAT1216_ROOT_DIR);
        if (!rootDirFAT.IsGood())
        {
            TRACE_E(LOW_MEMORY);
            return FALSE;
        }
    }
    else
    {
        // FAT32 keeps the root directory fragmented like any other file or directory
        if (!LoadFAT(FAT32.RootClus, &rootDirFAT, hParent, BUTTONS_RETRYCANCEL, NULL, NULL))
            return FALSE;
    }

    // the recursive AddDirectory function loads a directory and all of its subdirectories
    std::wstring root;
    return AddDirectory(root, &rootDirFAT, dir, FirstRootDirSecNum, hParent);
}

#pragma runtime_checks("c", off)
// Microsoft function for calculating the checksum of an 8.3 name
BYTE ChkSum(BYTE* pFcpName)
{
    BYTE sum = 0;
    int fcbNameLen;
    for (fcbNameLen = 11; fcbNameLen != 0; fcbNameLen--)
        sum = ((sum & 1) ? 0x80 : 0) + (sum >> 1) + *pFcpName++;
    return sum;
}
#pragma runtime_checks("", restore)

// convert a name in the 83 format to 8.3
BOOL ConvertFATName(const char* fatName, char* name)
{
    char* p = name;
    int i;
    for (i = 0; i < 11; i++)
    {
        if (i == 8)
        {
            // if an extension follows, insert a dot
            if (fatName[i] != ' ')
            {
                if (p == name) // invalid file name
                    return FALSE;
                *p = '.';
                p++;
            }
            else
                break; // otherwise we can exit
        }
        if (fatName[i] != ' ')
        {
            *p = fatName[i];
            if (i == 0 && *p == 0x05)
                *p = (char)0xE5; // 0x05 is used instead of 0xE5 in the Japan/KANJI
            p++;
        }
    }
    if (p == name)
        return FALSE; // invalid file name
    *p = 0;
    return TRUE;
}

// temporary storage for directory names; used to optimize AddFile/AddDir calls
struct CDirStore
{
    wchar_t* Name;
    DWORD Cluster;
};

BOOL CFATImage::AddDirectory(std::wstring& root, TDirectArray<DWORD>* fat,
                             CSalamanderDirectoryAbstract* dir, DWORD sector,
                             HWND hParent)
{

    CQuadWord seek;
    seek = VolumeStart;
    seek.Value += sector * BS.BytsPerSec;
    if (!SalamanderSafeFile->SafeFileSeekMsg(&File, &seek, FILE_BEGIN,
                                             hParent, BUTTONS_RETRYCANCEL, NULL, NULL, TRUE))
    {
        return FALSE;
    }

    int fatIndex = 0; // ignore the zeroth entry from the 'fat' array; we already received 'sector'

    CDirEntry dirEnt;
    wchar_t longName[63 * 13 + 1];
    DWORD longNameOrd = 0; // 0=long name not being read; greater than 0=we last read this Ord value
    BYTE longNameChksum;
    TDirectArray<CDirStore> dirStore(10, 50);

#ifdef TRACE_ENABLE
    char seekStr[50];
#endif                                             //TRACE_ENABLE
    DWORD remains = BS.BytsPerSec * BS.SecPerClus; // how much remains to the end of the cluster
    if (fat->Count > 0 && fat->At(0) == FAT1216_ROOT_DIR)
        remains = BS.BytsPerSec * RootDirSectors;

    BOOL ok = TRUE;
    while (fatIndex < fat->Count)
    {
        DWORD read;
        if (remains == 0)
        {
            fatIndex++;
            if (fatIndex >= fat->Count)
                break; // we have read all directory clusters; stop
            seek.Value = VolumeStart.Value + (FirstDataSec + (fat->At(fatIndex) - 2) * BS.SecPerClus) * BS.BytsPerSec;
            if (!SalamanderSafeFile->SafeFileSeekMsg(&File, &seek, FILE_BEGIN, hParent,
                                                     BUTTONS_RETRYCANCEL, NULL, NULL, TRUE))
            {
                ok = FALSE;
                break;
            }
            remains = BS.BytsPerSec * BS.SecPerClus;
        }

        if (!SalamanderSafeFile->SafeFileRead(&File, &dirEnt, sizeof(dirEnt), &read, hParent,
                                              SAFE_FILE_CHECK_SIZE | BUTTONS_RETRYCANCEL, NULL, NULL))
        {
            ok = FALSE;
            break;
        }
        seek.Value += read;
        remains -= read;

        // terminator -- stop processing
        if (dirEnt.Short.Name[0] == 0)
            break;

        // skip free directory entries
        if (dirEnt.Short.Name[0] == 0xE5)
        {
            longNameOrd = 0; // do not read long_name
            continue;
        }

        // skip the label
        if ((dirEnt.Short.Attr == ATTR_VOLUME_ID) || (dirEnt.Short.Attr == (ATTR_ARCHIVE | ATTR_VOLUME_ID)))
        {
            longNameOrd = 0; // do not read long_name
            continue;
        }

        if ((dirEnt.Short.Attr & ATTR_LONG_NAME_MASK) == ATTR_LONG_NAME)
        {
            // this is a long name entry
            BOOL lastEntry = ((dirEnt.Long.Ord & LAST_LONG_ENTRY) != 0);
            DWORD ord = dirEnt.Long.Ord & LONG_ENTRY_ORD_MASK;

            if (longNameOrd == 0 && !lastEntry)
            {
                // we are not in the middle of a long_name and a non-terminal part arrived
                TRACE_E("CFATImage::AddDirectory: Long name terminator was expected. offset=0x" << _i64toa(seek.Value, seekStr, 16));
                continue; // skip it
            }

            if (ord == 0)
            {
                // invalid data; abort reading
                longNameOrd = 0; // do not read long_name
                TRACE_E("CFATImage::AddDirectory: Invalid Ord. offset=0x" << _i64toa(seek.Value, seekStr, 16));
                continue;
            }

            if (!lastEntry)
            {
                if (ord != longNameOrd - 1)
                {
                    // invalid data; abort reading
                    longNameOrd = 0; // do not read long_name
                    TRACE_E("CFATImage::AddDirectory: Non continuous ord. offset=0x" << _i64toa(seek.Value, seekStr, 16));
                    continue;
                }
            }

            // all checksums must be equal
            if (lastEntry)
                longNameChksum = dirEnt.Long.Chksum; // store it for verification
            else
            {
                if (dirEnt.Long.Chksum != longNameChksum)
                {
                    // invalid data; abort reading
                    longNameOrd = 0; // do not read long_name
                    TRACE_E("CFATImage::AddDirectory: Different checksum in the long name. offset=0x" << _i64toa(seek.Value, seekStr, 16));
                    continue;
                }
            }

            longNameOrd = ord;
            ord--;
            CopyLongNameUnits(longName + ord * 13 + 0, dirEnt.Long.Name1, 5);
            CopyLongNameUnits(longName + ord * 13 + 5, dirEnt.Long.Name2, 6);
            CopyLongNameUnits(longName + ord * 13 + 11, dirEnt.Long.Name3, 2);
            if (lastEntry)
                longName[ord * 13 + 13] = 0; // if the name is exactly 13 characters it lacks a terminator -> create one
            continue;                        // move on to the next part of the long_name or to the short_name
        }

        if (longNameOrd > 1) // are we stuck in the middle (neither 0 nor 1)?
            longNameOrd = 0; // the long_name was not fully read -> discard it

        CFileData file;
        char name8_3[13];
        if (!ConvertFATName(dirEnt.Short.Name, name8_3))
        {
            longNameOrd = 0;
            TRACE_E("CFATImage::AddDirectory: Error converting to 8.3 name. offset=0x" << _i64toa(seek.Value, seekStr, 16));
            continue; // skip the nonsensical name
        }

        // skip . and ..
        if (name8_3[0] == '.' && (name8_3[1] == 0 || (name8_3[1] == '.' && name8_3[2] == 0)))
        {
            longNameOrd = 0;
            if (root.empty())
                TRACE_E("CFATImage::AddDirectory: . and .. in the root directory. offset=0x" << _i64toa(seek.Value, seekStr, 16)); // the root directory must not contain . and ..
            continue;
        }

        // verify the checksum of the long name part
        if (longNameOrd == 1)
        {
            BYTE sum = ChkSum((BYTE*)dirEnt.Short.Name);
            if (sum != longNameChksum)
            {
                TRACE_E("CFATImage::AddDirectory: Different checksum of short name. offset=0x" << _i64toa(seek.Value, seekStr, 16));
                longNameOrd = 0;
            }
        }

        // determine the length of the long name (UNICODE)
        int longNameLen = 0;
        if (longNameOrd == 1)
        {
            while (longName[longNameLen] != 0)
                longNameLen++;
            longNameOrd = 0;
        }

        if (longNameLen > 0)
        {
            // VFAT long-name directory entries are already native UTF-16 on disk (per the
            // VFAT spec), so this is a lossless DupStr, not a conversion - the old code path
            // downconverted 'longName' through CP_ACP first, which corrupted any character
            // outside the process's ANSI code page. See [[tests-that-pass-for-the-wrong-reason]].
            JoinSurrogates(longName);
            file.Name = SalamanderGeneral->DupStr(longName);
            if (file.Name == NULL)
            {
                TRACE_E(LOW_MEMORY);
                ok = FALSE;
                break;
            }
            // The short 8.3 name is on-disk OEM-code-page bytes per the FAT spec (matches
            // 7-Zip's own FatHandler.cpp precedent for this exact conversion).
            std::wstring shortName;
            if (!DecodeFatOemName(name8_3, shortName))
            { // the decode degrades rather than refuses; only an allocation can get here
                TRACE_E(LOW_MEMORY);
                SalamanderGeneral->Free(file.Name);
                ok = FALSE;
                break;
            }
            file.DosName = SalamanderGeneral->DupStr(shortName.c_str());
            if (file.DosName == NULL)
            {
                TRACE_E(LOW_MEMORY);
                SalamanderGeneral->Free(file.Name);
                ok = FALSE;
                break;
            }
        }
        else
        {
            std::wstring shortName;
            if (!DecodeFatShortName(name8_3, dirEnt.Short.NTRes, shortName))
            { // the decode degrades rather than refuses; only an allocation can get here
                TRACE_E(LOW_MEMORY);
                ok = FALSE;
                break;
            }
            file.Name = SalamanderGeneral->DupStr(shortName.c_str());
            if (file.Name == NULL)
            {
                TRACE_E(LOW_MEMORY);
                ok = FALSE;
                break;
            }
            file.DosName = NULL;
        }

        // FAT directory entries hold at most 255 UTF-16 name units.
        file.NameLen = static_cast<DWORD>(wcslen(file.Name));
        if (!SortByExtDirsAsFiles && (dirEnt.Short.Attr & ATTR_DIRECTORY))
        {
            // directories have no extension
            file.Ext = file.Name + file.NameLen;
        }
        else
        {
            // for files the extension is behind the last dot
            wchar_t* s = wcsrchr(file.Name, L'.');
            if (s != NULL)
                file.Ext = s + 1; // ".cvspass" is an extension in Windows
            else
                file.Ext = file.Name + file.NameLen;
        }
        file.Size = CQuadWord(dirEnt.Short.FileSize, 0);
        file.Attr = 0;
        if (dirEnt.Short.Attr & ATTR_READ_ONLY)
            file.Attr |= FILE_ATTRIBUTE_READONLY;
        if (dirEnt.Short.Attr & ATTR_HIDDEN)
            file.Attr |= FILE_ATTRIBUTE_HIDDEN;
        if (dirEnt.Short.Attr & ATTR_SYSTEM)
            file.Attr |= FILE_ATTRIBUTE_SYSTEM;
        if (dirEnt.Short.Attr & ATTR_ARCHIVE)
            file.Attr |= FILE_ATTRIBUTE_ARCHIVE;
        file.Hidden = 0;
        file.IsOffline = 0;
        file.PluginData = (((DWORD)dirEnt.Short.FstClusHI) << 16) | dirEnt.Short.FstClusLO;

        if (!SalDosDateTimeToFileTime(dirEnt.Short.WrtDate, dirEnt.Short.WrtTime, &file.LastWrite))
            TRACE_E("DosDateTimeToFileTime failed");
        if (!SalLocalFileTimeToFileTime(&file.LastWrite, &file.LastWrite))
            TRACE_E("LocalFileTimeToFileTime failed");

        if (dirEnt.Short.Attr & ATTR_DIRECTORY)
        {
            // directory

            // add to the listing
            file.IsLink = 0;
            if (!dir->AddDir(root.c_str(), file, NULL))
            {
                SalamanderGeneral->Free(file.Name);
                if (file.DosName != NULL)
                    SalamanderGeneral->Free(file.DosName);
                ok = FALSE;
                break;
            }

            // store so that we can traverse all directories at the end
            CDirStore ds;
            ds.Name = SalamanderGeneral->DupStr(file.Name);
            ds.Cluster = (DWORD)file.PluginData;
            if (ds.Name == NULL)
            {
                TRACE_E(LOW_MEMORY);
                ok = FALSE;
                break;
            }
            dirStore.Add(ds);
            if (!dirStore.IsGood())
            {
                TRACE_E(LOW_MEMORY);
                SalamanderGeneral->Free(ds.Name);
                dirStore.ResetState(); // ensure the array's destructor runs
                ok = FALSE;
                break;
            }
        }
        else
        {
            // add the file to the listing
            file.IsLink = SalamanderGeneral->IsFileLink(file.Ext);
            if (!dir->AddFile(root.c_str(), file, NULL))
            {
                SalamanderGeneral->Free(file.Name);
                if (file.DosName != NULL)
                    SalamanderGeneral->Free(file.DosName);
                ok = FALSE;
                break;
            }
        }
    }

    // finally call ourselves for all stored directories
    if (ok && dirStore.Count > 0)
    {
        int i;
        for (i = 0; i < dirStore.Count; i++)
        {
            CDirStore* ds = &dirStore[i];
            const size_t parentLength = root.size();
            root.append(ds->Name);
            root.push_back(L'\\');

            // firstSectorOfCluster = FirstDataSec + (N - 2) * SecPerClus
            DWORD newSector = FirstDataSec + (ds->Cluster - 2) * BS.SecPerClus;
            // we no longer need the FAT entries; we can use our own array
            if (!LoadFAT(ds->Cluster, fat, hParent, BUTTONS_RETRYCANCEL, NULL, NULL))
            {
                root.resize(parentLength);
                ok = FALSE;
                break;
            }
            if (!AddDirectory(root, fat, dir, newSector, hParent))
            {
                root.resize(parentLength);
                ok = FALSE;
                break;
            }
            root.resize(parentLength);
        }
    }

    // release the store on exit
    int j;
    for (j = 0; j < dirStore.Count; j++)
        SalamanderGeneral->Free(dirStore[j].Name);

    return ok;
}

BOOL CFATImage::LoadFAT(DWORD cluster, TDirectArray<DWORD>* fat, HWND hParent,
                        DWORD buttons, DWORD* pressedButton, DWORD* silentMask)
{
    if (pressedButton != NULL)          // if we return FALSE and do not change this value
        *pressedButton = DIALOG_CANCEL; // we meant cancellation of the entire operation

    fat->DetachMembers();

    if (cluster == 0) // size==0
        return TRUE;

    const uint64_t beginOfFAT = uint64_t(BS.RsvdSecCnt) * BS.BytsPerSec;
    const uint64_t tableBytes = uint64_t(FATSz) * BS.BytsPerSec;
    const auto type = FATType == fteFAT12   ? sally::fat::Type::Fat12
                      : FATType == fteFAT16 ? sally::fat::Type::Fat16
                      : FATType == fteFAT32 ? sally::fat::Type::Fat32
                                            : static_cast<sally::fat::Type>(-1);
    const auto result = sally::fat::ReadChain(type, CountOfClusters, tableBytes, cluster, [&](uint64_t offset, uint8_t* data, size_t bytes)
                                              {
            CQuadWord seek;
            seek.Value = VolumeStart.Value + beginOfFAT;
            if (seek.Value < VolumeStart.Value || offset > ~uint64_t{0} - seek.Value)
                return false;
            seek.Value += offset;
            if (!SalamanderSafeFile->SafeFileSeekMsg(&File, &seek, FILE_BEGIN, hParent,
                                                     buttons, pressedButton, silentMask, TRUE))
                return false;
            DWORD read = 0;
            return SalamanderSafeFile->SafeFileRead(&File, data, static_cast<DWORD>(bytes), &read, hParent,
                SAFE_FILE_CHECK_SIZE | buttons, pressedButton, silentMask) && read == bytes; }, [&](uint32_t entry)
                                              {
            fat->Add(entry);
            return fat->IsGood() != FALSE; });
    if (result == sally::fat::ChainResult::Complete)
        return TRUE;
    // Do not leave a plausible-looking truncated chain for any failed caller.
    fat->ResetState();
    fat->DetachMembers();
    if (result == sally::fat::ChainResult::NoMemory)
    {
        TRACE_E(LOW_MEMORY);
    }
    else if (result == sally::fat::ChainResult::Corrupt)
    {
        const std::wstring detail = SPLGetErrorTextOwned(SalamanderGeneral, ERROR_FILE_CORRUPT);
        Error(IDS_ERROR_PARSING_FILE, FALSE, File.FileName, detail.c_str());
        SetLastError(ERROR_FILE_CORRUPT);
    }
    return FALSE;
}

static std::wstring FormatLocalDateOrTime(const SYSTEMTIME& time, bool date)
{
    const int required = date ? SalGetDateFormat(LOCALE_USER_DEFAULT, DATE_SHORTDATE, &time, NULL, NULL, 0)
                              : SalGetTimeFormat(LOCALE_USER_DEFAULT, 0, &time, NULL, NULL, 0);
    if (required > 1)
    {
        std::wstring result(static_cast<size_t>(required), L'\0');
        const int written = date ? SalGetDateFormat(LOCALE_USER_DEFAULT, DATE_SHORTDATE, &time, NULL, result.data(), required)
                                 : SalGetTimeFormat(LOCALE_USER_DEFAULT, 0, &time, NULL, result.data(), required);
        if (written == required)
        {
            result.resize(static_cast<size_t>(written - 1));
            return result;
        }
    }
    if (date)
        return std::to_wstring(time.wDay) + L"." + std::to_wstring(time.wMonth) + L"." + std::to_wstring(time.wYear);
    return std::to_wstring(time.wHour) + L":" + (time.wMinute < 10 ? L"0" : L"") + std::to_wstring(time.wMinute) +
           L":" + (time.wSecond < 10 ? L"0" : L"") + std::to_wstring(time.wSecond);
}

// prepare a string for error messages; it contains the size, date, and time
std::wstring GetFileInfo(const CFileData* fileData)
{
    CALL_STACK_MESSAGE1("GetFileInfo()");
    SYSTEMTIME st;
    FILETIME ft;
    SalFileTimeToLocalFileTime(&fileData->LastWrite, &ft);
    SalFileTimeToSystemTime(&ft, &st);

    const std::wstring date = FormatLocalDateOrTime(st, true);
    const std::wstring time = FormatLocalDateOrTime(st, false);
    const std::wstring number = SPLNumberToStrOwned(SalamanderGeneral, fileData->Size);
    return number + L", " + date + L", " + time;
}

#define COPY_MIN_FILE_SIZE CQuadWord(1024, 0) // must not be less than 1 (otherwise the allocation test for required file space before copying in DoCopyFile would fail)

BOOL CFATImage::UnpackFile(CSalamanderForOperationsAbstract* salamander, const wchar_t* archiveName,
                           const wchar_t* nameInArchive, const CFileData* fileData,
                           const wchar_t* targetDir, DWORD* silentMask, BOOL allowSkip,
                           BOOL* skipped, std::wstring* skipPath, HWND hParent,
                           CAllocWholeFileEnum* allocWholeFileOnStart)
{
    if (skipped != NULL)
    {
        *skipped = FALSE;
        if (!allowSkip)
            skipped = NULL; // to shorten condition checks in this method
    }

    // read the cluster chain for the 'fileData' file
    TDirectArray<DWORD> fat(50, 100);
    DWORD pressedButton;
    if (!LoadFAT((DWORD)fileData->PluginData, &fat, hParent,
                 allowSkip ? BUTTONS_RETRYSKIPCANCEL : BUTTONS_RETRYCANCEL,
                 &pressedButton, silentMask))
    {
        if (allowSkip && skipped != NULL && (pressedButton == DIALOG_SKIP || pressedButton == DIALOG_SKIPALL))
            *skipped = TRUE;
        return FALSE;
    }

    std::wstring targetName(targetDir);
    SPLSalPathAppendOwned(targetName, fileData->Name);

    // for copying we will need a buffer the size of a cluster
    DWORD clusterSize = 1 * BS.SecPerClus * BS.BytsPerSec;
    BYTE* clusterBuffer = (BYTE*)malloc(clusterSize);
    if (clusterBuffer == NULL)
    {
        TRACE_E(LOW_MEMORY);
        return FALSE;
    }

    // "extracting: %s..."
    const std::wstring progressText =
        SPLFormatStringOwned(LangStr(IDS_EXTRACTING).c_str(), nameInArchive);
    salamander->ProgressDialogAddText(progressText.c_str(), TRUE);

    const std::wstring fileInfo = GetFileInfo(fileData);

    std::wstring currentImgPath(archiveName);
    SPLSalPathAppendOwned(currentImgPath, nameInArchive);

    // support for minimizing disk fragmentation
    CQuadWord minAllocFileSize = max(COPY_MIN_FILE_SIZE, CQuadWord(clusterSize, 0)); // files below this size will not be preallocated
    CQuadWord allocFileSize = fileData->Size;
    BOOL allocateWholeFile = FALSE;
    if (*allocWholeFileOnStart != awfDisabled &&  // preallocating the whole file is not disabled
        allocFileSize > minAllocFileSize &&       // fileSize validity condition + below the copy buffer size preallocation makes no sense (smaller files all use COPY_MIN_FILE_SIZE) (and there is no point below 1 byte)
        allocFileSize < CQuadWord(0, 0x80000000)) // the file size must be a positive number (otherwise seeking is impossible - these are numbers above 8EB, so this likely never happens)
    {
        allocateWholeFile = TRUE;
        if (*allocWholeFileOnStart == awfNeededTest) // perform a test on the first file
            allocFileSize = fileData->Size + CQuadWord(0, 0x80000000);
    }

    SAFE_FILE outFile;
    HANDLE hFile = SafeFileCreateWithOwnedSkipPath(targetName.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                                                    0, FALSE, hParent, currentImgPath.c_str(),
                                                    fileInfo.c_str(), silentMask,
                                                    allowSkip, skipped, skipPath,
                                                    allocateWholeFile ? &allocFileSize : NULL,
                                                    &outFile);
    if (hFile == INVALID_HANDLE_VALUE)
    {
        free(clusterBuffer);
        return FALSE;
    }

    // support for minimizing disk fragmentation
    if (allocateWholeFile && allocFileSize == CQuadWord(-1, 0))
        *allocWholeFileOnStart = awfDisabled; // preallocation failed and we should not attempt it again in this batch

    BOOL ok = TRUE;

    // store the target file cluster by cluster
    CQuadWord remains = fileData->Size;
    int i;
    for (i = 0; i < fat.Count; i++)
    {
        CQuadWord seek;
        seek.Value = VolumeStart.Value + (FirstDataSec + (fat[i] - 2) * BS.SecPerClus) * BS.BytsPerSec;
        if (!SalamanderSafeFile->SafeFileSeekMsg(&File, &seek, FILE_BEGIN, hParent,
                                                 allowSkip ? BUTTONS_RETRYSKIPCANCEL : BUTTONS_RETRYCANCEL,
                                                 &pressedButton, silentMask, TRUE))
        {
            if (skipped != NULL && (pressedButton == DIALOG_SKIP || pressedButton == DIALOG_SKIPALL))
                *skipped = TRUE;
            ok = FALSE;
            goto EXIT;
        }

        DWORD toRead = (remains.Value < (unsigned __int64)clusterSize) ? remains.LoDWord : clusterSize;

        // read the cluster
        DWORD read;
        if (!SalamanderSafeFile->SafeFileRead(&File, clusterBuffer, toRead, &read, hParent,
                                              allowSkip ? BUTTONS_RETRYSKIPCANCEL : BUTTONS_RETRYCANCEL,
                                              &pressedButton, silentMask))
        {
            if (skipped != NULL && (pressedButton == DIALOG_SKIP || pressedButton == DIALOG_SKIPALL))
                *skipped = TRUE;
            ok = FALSE;
            goto EXIT;
        }

        // write it to the output file
        DWORD written;
        if (!SalamanderSafeFile->SafeFileWrite(&outFile, clusterBuffer, read, &written, hParent,
                                               allowSkip ? BUTTONS_RETRYSKIPCANCEL : BUTTONS_RETRYCANCEL,
                                               &pressedButton, silentMask))
        {
            if (skipped != NULL && (pressedButton == DIALOG_SKIP || pressedButton == DIALOG_SKIPALL))
                *skipped = TRUE;
            ok = FALSE;
            goto EXIT;
        }

        // advance the progress
        if (!salamander->ProgressAddSize(read, TRUE)) // delayedPaint==TRUE so we do not slow things down
        {
            salamander->ProgressEnableCancel(FALSE);
            ok = FALSE;
            goto EXIT; // the operation was cancelled
        }

        remains.Value -= read;
    }

    if (fileData->Size < COPY_MIN_FILE_SIZE) // small file -- enlarge it for progress reporting
    {
        remains = COPY_MIN_FILE_SIZE - fileData->Size;
        if (!salamander->ProgressAddSize((int)remains.Value, TRUE))
        {
            ok = FALSE;
            goto EXIT; // the operation was cancelled
        }
    }

    // set the timestamp at the end
    if (!gFileSystem->SetHandleFileTime(outFile.HFile, &fileData->LastWrite, &fileData->LastWrite, &fileData->LastWrite).success)
        TRACE_E("SetFileTime failed");

EXIT:
    SalamanderSafeFile->SafeFileClose(&outFile);
    if (!ok)
    {
        // the file may have received a read-only attribute and DeleteFile would not be able to remove it
        SalamanderGeneral->ClearReadOnlyAttr(targetName.c_str());
        if (!gFileSystem->DeleteFile(targetName.c_str()).success)
            TRACE_E("DeleteFile failed");
    }
    else
    {
        // FIXME: (consult with Petr) I am not sure here
        // if the source has no attribute, SafeCreateFile assigned it 'A'
        // this guarantees an exact copy, but it is not compatible with Salamander's Copy command
        // every plugin behaves differently; it is a mess

        if (!gFileSystem->SetFileAttributes(targetName.c_str(), fileData->Attr).success)
            TRACE_E("SetFileAttributes failed");
    }
    free(clusterBuffer);
    return ok;
}

BOOL CFATImage::PickFATVolume(const CPartitionEntry* partitionTable, DWORD numEntries,
                              CQuadWord* volumeStart)
{
    DWORD i;
    for (i = 0; i < numEntries; i++)
    {
        const CPartitionEntry& partition = partitionTable[i];
        if (partition.Type == PARTITIONTYPE_FAT12 ||
            partition.Type == PARTITIONTYPE_FAT16 ||
            partition.Type == PARTITIONTYPE_FAT16_32M ||
            partition.Type == PARTITIONTYPE_FAT32 ||
            partition.Type == PARTITIONTYPE_FAT32_LBA)
        {
            volumeStart->SetUI64(partition.StartLBA * (unsigned __int64)512);
            return TRUE;
        }
    }

    return FALSE;
}
