// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SalWinTypes.h"

HANDLE SalCreateNamedMutex(const wchar_t* name, bool initialOwner, DWORD everyoneAccess,
                           bool* alreadyExisted = nullptr);

HANDLE SalOpenNamedMutex(const wchar_t* name);
