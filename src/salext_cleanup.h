// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/IRegistry.h"
#include "common/IFileSystem.h"

bool IsStaleSalextRegistration(const wchar_t* currentSalextPath, const wchar_t* registeredPath);

struct SalextCleanupStats
{
    int stale = 0;
    int keysRemoved = 0;
};

SalextCleanupStats ReclaimStaleSalextRegistrations(const wchar_t* currentSalextPath,
                                                   IRegistry* registry,
                                                   IFileSystem* fileSystem);
