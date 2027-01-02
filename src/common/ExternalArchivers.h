// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The external archivers Sally drives (JAR, RAR, ARJ, LHA, UC2, PKZIP, ACE): the commands that list, extract, pack and
// delete, how each one's listing is read (PackerListingParser.h) and what its exit codes mean. Data only, for native and
// the Qt frontend. The order is the configuration's: an archive association names an archiver by its index.

#include "../texts.rh2"

// an exit code and the text that explains it; {-1, -1} ends a table
struct TPackReturnCode
{
    int Code;
    int Text;
};

// constants used for SPackModifyTable::DelEmptyDir
#define PMT_EMPDIRS_DONOTDELETE 0        // no need to delete the empty directory separately
#define PMT_EMPDIRS_DELETE 1             // delete the empty directory explicitly - specify the path only
#define PMT_EMPDIRS_DELETEWITHASTERISK 2 // delete the empty directory explicitly - specify path with '*'

//
// Structure for the table of external packer definitions – modifying operations
//
struct SPackModifyTable
{
    //
    // general items
    //
    const TPackReturnCode* ErrorTable; // pointer to the table of return codes
    bool SupportLongNames;       // TRUE if long file names are supported

    //
    // items for compression
    //
    const wchar_t* CompressInitDir; // directory in which the pack command will run
    const wchar_t* CompressCommand; // command used to pack the archive
    bool CanPackToDir;           // TRUE if the archiver program supports packing to a directory

    //
    // items for deletion from the archive
    //
    const wchar_t* DeleteInitDir; // directory in which the delete command will be executed
    const wchar_t* DeleteCommand; // command for deleting a file from the archive
    int DelEmptyDir;           // see constants PMT_EMPDIRS_XXX

    //
    // items for moving to the archive
    //
    const wchar_t* MoveInitDir; // directory in which the move command will be executed; NULL if unsupported
    const wchar_t* MoveCommand; // command for moving files into the archive; NULL if the program does not support move

    bool NeedANSIListFile; // should the list of files remain in ANSI (no conversion to OEM)
};

// Structure for the definition table of external packers - non-modifying operations
struct SPackBrowseTable
{
    //
    // general items
    //
    const TPackReturnCode* ErrorTable; // pointer to the table of return codes
    bool SupportLongNames;       // TRUE if long file names are supported

    //
    // items for listing archive contents
    //
    const wchar_t* ListInitDir; // directory where the listing command is executed
    const wchar_t* ListCommand; // command for listing archive contents
    const char* StartString; // how the last header line begins in the archiver's byte output
    int LinesToSkip;         // number of lines to ignore after StartString
    int AlwaysSkip;          // number of lines to always ignore after StartString (stop string not checked)
    int LinesPerFile;        // number of data lines in the listing for one file
    const char* StopString;  // how the first footer line begins in the archiver's byte output
    unsigned char Separator; // if the archiver uses a special separator, it is stored here (otherwise e.g. a space)
    // indices of items in the listing; the number is the item's order on the line
    // (the first is 1); zero means the item does not exist
    short NameIdx;  // index of the name on the listing line
    short SizeIdx;  // index of the file size on the listing line
    short TimeIdx;  // index of the time on the listing line
    short DateIdx;  // index of the date on the listing line
    short AttrIdx;  // index of the attribute on the listing line
    short DateYIdx; // index of the year in the date (first, second or third)
    short DateMIdx; // index of the month in the date (first, second or third)

    //
    // items for decompression
    //
    const wchar_t* UncompressInitDir; // directory where unpacking the archive begins
    const wchar_t* UncompressCommand; // command for unpacking the archive

    //
    // items for extracting a single file without its path
    //
    const wchar_t* ExtractInitDir; // directory used when extracting a single file
    const wchar_t* ExtractCommand; // command for extracting a single file without path

    bool NeedANSIListFile; // should the list of files remain in ANSI (no conversion to OEM)
};

//
// Return code tables for individual supported packers
// error code 0 always means success
//

// JAR
inline constexpr TPackReturnCode JARErrors[] =
    {
        {1, IDS_PACKRET_WARNING},
        {2, IDS_PACKRET_FATAL},
        {3, IDS_PACKRET_CRC},
        {5, IDS_PACKRET_DISK},
        {6, IDS_PACKRET_FOPEN},
        {7, IDS_PACKRET_PARAMS},
        {8, IDS_PACKRET_MEMORY},
        {9, IDS_PACKRET_NOTARC},
        {10, IDS_PACKRET_INTERN},
        {11, IDS_PACKRET_BREAK},
        {-1, -1}};
// RAR
inline constexpr TPackReturnCode RARErrors[] =
    {
        {1, IDS_PACKRET_WARNING},
        {2, IDS_PACKRET_FATAL},
        {3, IDS_PACKRET_CRC},
        {4, IDS_PACKRET_SECURITY},
        {5, IDS_PACKRET_DISK},
        {6, IDS_PACKRET_FOPEN},
        {7, IDS_PACKRET_PARAMS},
        {8, IDS_PACKRET_MEMORY},
        {255, IDS_PACKRET_BREAK},
        {-1, -1}};
// ARJ
inline constexpr TPackReturnCode ARJErrors[] =
    {
        {1, IDS_PACKRET_WARNING},
        {2, IDS_PACKRET_FATAL},
        {3, IDS_PACKRET_CRC},
        {4, IDS_PACKRET_SECURITY},
        {5, IDS_PACKRET_DISK},
        {6, IDS_PACKRET_FOPEN},
        {7, IDS_PACKRET_PARAMS},
        {8, IDS_PACKRET_MEMORY},
        {9, IDS_PACKRET_NOTARC},
        {10, IDS_PACKRET_XMSMEM},
        {11, IDS_PACKRET_BREAK},
        {12, IDS_PACKRET_CHAPTERS},
        {-1, -1}};
// ACE
inline constexpr TPackReturnCode ACEErrors[] =
    {
        {1, IDS_PACKRET_MEMORY},
        {2, IDS_PACKRET_FOPEN},
        {3, IDS_PACKRET_FOPEN},
        {4, IDS_PACKRET_DISK},
        {5, IDS_PACKRET_FOPEN},
        {6, IDS_PACKRET_FOPEN},
        {7, IDS_PACKRET_DISK},
        {8, IDS_PACKRET_PARAMS},
        {9, IDS_PACKRET_CRC},
        {10, IDS_PACKRET_FATAL},
        {11, IDS_PACKRET_FOPEN},
        {255, IDS_PACKRET_BREAK2},
        {-1, -1}};

// Table of archive definitions and handling - non-modifying operations
// !!! WARNING: when changing the order of external archivers you must also change
// the order in the externalArchivers array inside CPlugins::FindViewEdit method
inline constexpr SPackBrowseTable PackBrowseTable[] =
    {
        // JAR 1.02 Win32
        {
            JARErrors, true,
            L"$(ArchivePath)", L"$(Jar32bitExecutable) v -ju- \"$(ArchiveFileName)\"",
            "Analyzing", 4, 0, 3, "Total files listed:", ' ', 2, 3, 9, 8, 4, 1, 2,
            L"$(TargetPath)", L"$(Jar32bitExecutable) x -r- -jyc \"$(ArchiveFullName)\" !\"$(ListFullName)\"",
            L"$(TargetPath)", L"$(Jar32bitExecutable) e -r- \"$(ArchiveFullName)\" \"$(ExtractFullName)\"", false},
        // RAR 4.20 & 5.0 Win x86/x64
        {
            RARErrors, true,
            L"$(ArchivePath)", L"$(Rar32bitExecutable) v -c- \"$(ArchiveFileName)\"",
            "--------", 0, 0, 2, "--------", ' ', 1, 2, 6, 5, 7, 3, 2,                                      // modern RAR banners select the single-line layout at runtime
            L"$(TargetPath)", L"$(Rar32bitExecutable) x -scol \"$(ArchiveFullName)\" @\"$(ListFullName)\"", // since version 5.0 we must enforce the -scol switch; version 4.20 is fine; appears elsewhere and in the registry
            L"$(TargetPath)", L"$(Rar32bitExecutable) e \"$(ArchiveFullName)\" \"$(ExtractFullName)\"", false},
        // ARJ 3.00c Win32
        {
            ARJErrors, true,
            L"$(ArchivePath)", L"$(Arj32bitExecutable) v -ja1 \"$(ArchiveFileName)\"",
            "--------", 0, 0, 0, "--------", ' ', 2, 5, 9, 8, 11, 1, 2,
            L"$(TargetPath)", L"$(Arj32bitExecutable) x -p -va -hl -jyc \"$(ArchiveFullName)\" !\"$(ListFullName)\"",
            L"$(TargetPath)", L"$(Arj32bitExecutable) e -p -va -hl \"$(ArchiveFullName)\" \"$(ExtractFullName)\"", false},
        // ACE 1.2b Win32
        {
            ACEErrors, true,
            L"$(ArchivePath)", L"$(Ace32bitExecutable) v \"$(ArchiveFileName)\"",
            "Date    ", 0, 1, 1, "        ", 0xB3, 6, 4, 2, 1, 0, 3, 2,
            L"$(TargetPath)", L"$(Ace32bitExecutable) x -f \"$(ArchiveFullName)\" @\"$(ListFullName)\"",
            L"$(TargetPath)", L"$(Ace32bitExecutable) e -f \"$(ArchiveFullName)\" \"$(ExtractFullName)\"", true}};

// Table of archive definitions and how to handle them - modifying operations
// !!! WARNING: when changing the order of external archivers, the order in the
// externalArchivers array in the CPlugins::FindViewEdit method must be changed
// as well
inline constexpr SPackModifyTable PackModifyTable[] =
    {
        // JAR 1.02 Win32
        {
            JARErrors, true,
            L"$(SourcePath)", L"$(Jar32bitExecutable) a -hl \"$(ArchiveFullName)\" -o\"$(TargetPath)\" !\"$(ListFullName)\"", true,
            L"$(ArchivePath)", L"$(Jar32bitExecutable) d -r- \"$(ArchiveFileName)\" !\"$(ListFullName)\"", PMT_EMPDIRS_DELETE,
            L"$(SourcePath)", L"$(Jar32bitExecutable) m -hl \"$(ArchiveFullName)\" -o\"$(TargetPath)\" !\"$(ListFullName)\"", false},
        // RAR 4.20 & 5.0 Win x86/x64
        {
            RARErrors, true,
            L"$(SourcePath)", L"$(Rar32bitExecutable) a -scol \"$(ArchiveFullName)\" -ap\"$(TargetPath)\" @\"$(ListFullName)\"", true, // since version 5.0 we must enforce the -scol switch, version 4.20 is fine; it appears elsewhere and in the registry
            L"$(ArchivePath)", L"$(Rar32bitExecutable) d -scol \"$(ArchiveFileName)\" @\"$(ListFullName)\"", PMT_EMPDIRS_DELETE,
            L"$(SourcePath)", L"$(Rar32bitExecutable) m -scol \"$(ArchiveFullName)\" -ap\"$(TargetPath)\" @\"$(ListFullName)\"", false},
        // ARJ 3.00c Win32
        {
            ARJErrors, true,
            L"$(SourcePath)", L"$(Arj32bitExecutable) a -p -va -hl -a \"$(ArchiveFullName)\" !\"$(ListFullName)\"", false,
            L"$(ArchivePath)", L"$(Arj32bitExecutable) d -p -va -hl \"$(ArchiveFileName)\" !\"$(ListFullName)\"", PMT_EMPDIRS_DONOTDELETE,
            L"$(SourcePath)", L"$(Arj32bitExecutable) m -p -va -hl -a \"$(ArchiveFullName)\" !\"$(ListFullName)\"", false},
        // ACE 1.2b Win32
        {
            ACEErrors, true,
            L"$(SourcePath)", L"$(Ace32bitExecutable) a -o -f \"$(ArchiveFullName)\" @\"$(ListFullName)\"", false,
            L"$(ArchivePath)", L"$(Ace32bitExecutable) d -f \"$(ArchiveFileName)\" @\"$(ListFullName)\"", PMT_EMPDIRS_DONOTDELETE,
            L"$(SourcePath)", L"$(Ace32bitExecutable) m -o -f \"$(ArchiveFullName)\" @\"$(ListFullName)\"", true}};
