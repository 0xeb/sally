// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <string>

namespace sally::tabs
{
    struct Preferences
    {
        bool openAtEnd = false;
        bool showFoldersInCompanion = false;
        bool selectNewFolder = true;
        unsigned typingFollow = 0;
        int destinationPolicy = 0;
        std::wstring fixedFolder;
    };
}
