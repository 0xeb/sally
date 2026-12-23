// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IShell.h"

#include <string>

#if defined(_WIN32)
#include <knownfolders.h>
#endif

inline bool DocumentsOrDesktopPath(IShell& shell, std::wstring& path)
{
#if defined(_WIN32)
    const GUID& documents = FOLDERID_Documents;
    const GUID& desktop = FOLDERID_Desktop;
#else
    static const GUID documents = {0xFDD39AD0, 0x238F, 0x46AF, {0xAD, 0xB4, 0x6C, 0x85, 0x48, 0x03, 0x69, 0xC7}};
    static const GUID desktop = {0xB4BFCC3A, 0xDB2C, 0x424C, {0xB0, 0x29, 0x7F, 0xE9, 0x9A, 0x87, 0xC6, 0x41}};
#endif
    path.clear();
    return shell.GetKnownFolderPath(documents, path).success || shell.GetKnownFolderPath(desktop, path).success;
}
