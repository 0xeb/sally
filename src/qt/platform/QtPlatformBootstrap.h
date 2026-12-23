// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#if defined(_WIN32)
#include "windows/QtWindowsBootstrap.h"
namespace sally::qt
{
using QtPlatformBootstrap = QtWindowsBootstrap;
}
#else
#include "linux/QtLinuxBootstrap.h"
namespace sally::qt
{
using QtPlatformBootstrap = QtLinuxBootstrap;
}
#endif
