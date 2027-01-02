// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>

struct ConfigConfirmationsValues
{
    bool fileDirDel = true;
    bool neDirDel = false;
    bool fileOver = true;
    bool shFileDel = true;
    bool shDirDel = false;
    bool shFileOver = true;
    bool dirOver = false;
    bool ntfsPress = true;
    bool ntfsCrypt = true;
    bool dragDrop = false;
    bool showNamesToCompare = true;
    bool dstShiftsIgnored = true;
    bool dstShiftsOccured = true;
    bool closeArchive = true;
    bool closeFind = true;
    bool stopFind = true;
    bool createPath = true;
    bool alwaysOnTop = true;
    bool onSalClose = false;
    bool sendEmail = true;
    bool addToArchive = true;
    bool createDir = true;
    bool copyMoveOptionsNS = true;
};

struct ConfigConfirmationItem
{
    int group;
    bool ConfigConfirmationsValues::*value;
    const wchar_t* profileName;
};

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
