// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#ifdef _WIN32
#include "Win32UpdateFileOps.h"
#else
#include "../../linux/PosixUpdateFileOps.h"
#endif

namespace Sally::Update
{
#ifdef _WIN32
using PlatformUpdateFileOps = Win32UpdateFileOps;
#else
using PlatformUpdateFileOps = PosixUpdateFileOps;
#endif
}
