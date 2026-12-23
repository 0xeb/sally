// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#define WIN32_LEAN_AND_MEAN // exclude rarely-used stuff from Windows headers

#include <windows.h>
#include <crtdbg.h>
#include <stdio.h>
#include <stdlib.h>
#include <conio.h>
#include <limits>
#include <ostream>
#include <string>
#include <vector>

// the sources shared with the ZIP plugin (chicon.cpp, iosfxset.cpp, plugcore/resedit.cpp) call the
// platform interfaces and helpers that the plugin's own precomp.h brings in
#include "common/IFileSystem.h"
#include "common/IModuleLoader.h"
#include "common/SalThread.h"
#include "common/SalStr.h"
#include "common/SalText.h"
#include "common/LegacyFileApi.h"

#if defined(_DEBUG) && defined(_MSC_VER) // without passing file+line to 'new' operator, list of memory leaks shows only 'crtdbg.h(552)'
#define new new (_NORMAL_BLOCK, __FILE__, __LINE__)
#endif
