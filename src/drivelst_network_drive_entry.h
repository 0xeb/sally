// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

inline bool ExtractNetworkDriveEntryW(const wchar_t* localName, const wchar_t* remoteName,
                                      int& driveIndexOut, std::wstring& remotePathOut)
{
    if (localName == nullptr || localName[0] == 0 || localName[1] != L':')
        return false;

    wchar_t drv = localName[0];
    if (drv >= L'A' && drv <= L'Z')
        drv = (wchar_t)(drv - L'A' + L'a');
    if (drv < L'a' || drv > L'z')
        return false;

    driveIndexOut = drv - L'a';

    remotePathOut = remoteName != nullptr ? remoteName : L"";
    return true;
}
