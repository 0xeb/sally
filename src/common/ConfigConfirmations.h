// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The Confirmations page of the configuration (CCfgPageConfirmations, IDD_CFGPAGE_CONFIRMATIONS),
// toolkit-neutral: the questions Sally asks (Configuration.Cnfrm*) with native's defaults, the page's tree in
// native's order (InitTree: "Confirm on" and "Show message", each question under its group) with the
// profile's names (the configuration's "Confirmation" key).

#include <cstddef>

struct ConfigConfirmationsValues
{
    // Confirm on
    bool fileDirDel = true;          // CnfrmFileDirDel
    bool neDirDel = false;           // CnfrmNEDirDel
    bool fileOver = true;            // CnfrmFileOver
    bool shFileDel = true;           // CnfrmSHFileDel
    bool shDirDel = false;           // CnfrmSHDirDel
    bool shFileOver = true;          // CnfrmSHFileOver
    bool dirOver = false;            // CnfrmDirOver
    bool ntfsPress = true;           // CnfrmNTFSPress
    bool ntfsCrypt = true;           // CnfrmNTFSCrypt
    bool dragDrop = false;           // CnfrmDragDrop
    bool showNamesToCompare = true;  // CnfrmShowNamesToCompare
    bool dstShiftsIgnored = true;    // CnfrmDSTShiftsIgnored
    bool dstShiftsOccured = true;    // CnfrmDSTShiftsOccured
    // Show message
    bool closeArchive = true;        // CnfrmCloseArchive
    bool closeFind = true;           // CnfrmCloseFind
    bool stopFind = true;            // CnfrmStopFind
    bool createPath = true;          // CnfrmCreatePath
    bool alwaysOnTop = true;         // CnfrmAlwaysOnTop
    bool onSalClose = false;         // CnfrmOnSalClose
    bool sendEmail = true;           // CnfrmSendEmail
    bool addToArchive = true;        // CnfrmAddToArchive
    bool createDir = true;           // CnfrmCreateDir
    bool copyMoveOptionsNS = true;   // CnfrmCopyMoveOptionsNS
};

// One question of the page's tree: its group (0 "Confirm on", 1 "Show message"), its text's string id
// (IDS_CNFRM_*, given by the caller's table in the same order), its value and its name in the profile
struct ConfigConfirmationItem
{
    int group;
    bool ConfigConfirmationsValues::*value;
    const wchar_t* profileName;
};

// InitTree's order
constexpr ConfigConfirmationItem ConfigConfirmationItems[] = {
    {0, &ConfigConfirmationsValues::fileDirDel, L"Files or Dirs Del"},
    {0, &ConfigConfirmationsValues::neDirDel, L"Non-empty Dir Del"},
    {0, &ConfigConfirmationsValues::fileOver, L"File Overwrite"},
    {0, &ConfigConfirmationsValues::shFileDel, L"SH File Del"},
    {0, &ConfigConfirmationsValues::shDirDel, L"SH Dir Del"},
    {0, &ConfigConfirmationsValues::shFileOver, L"SH File Overwrite"},
    {0, &ConfigConfirmationsValues::dirOver, L"Directory Overwrite"},
    {0, &ConfigConfirmationsValues::ntfsPress, L"NTFS Compress and Uncompress"},
    {0, &ConfigConfirmationsValues::ntfsCrypt, L"NTFS Encrypt and Decrypt"},
    {0, &ConfigConfirmationsValues::dragDrop, L"Drag and Drop"},
    {0, &ConfigConfirmationsValues::showNamesToCompare, L"Show Names To Compare"},
    {0, &ConfigConfirmationsValues::dstShiftsIgnored, L"DST Shifts Ignored"},
    {0, &ConfigConfirmationsValues::dstShiftsOccured, L"DST Shifts Occured"},
    {1, &ConfigConfirmationsValues::closeArchive, L"Close Archive"},
    {1, &ConfigConfirmationsValues::closeFind, L"Close Find"},
    {1, &ConfigConfirmationsValues::stopFind, L"Stop Find"},
    {1, &ConfigConfirmationsValues::createPath, L"Create Target Path"},
    {1, &ConfigConfirmationsValues::alwaysOnTop, L"Always on Top"},
    {1, &ConfigConfirmationsValues::onSalClose, L"Close Salamander"},
    {1, &ConfigConfirmationsValues::sendEmail, L"Send Email"},
    {1, &ConfigConfirmationsValues::addToArchive, L"Add To Archive"},
    {1, &ConfigConfirmationsValues::createDir, L"Create Dir"},
    {1, &ConfigConfirmationsValues::copyMoveOptionsNS, L"Copy Move Options Not Supported"},
};
constexpr std::size_t ConfigConfirmationCount = sizeof(ConfigConfirmationItems) / sizeof(ConfigConfirmationItems[0]);

constexpr const wchar_t* ConfigConfirmationKey = L"Confirmation";
