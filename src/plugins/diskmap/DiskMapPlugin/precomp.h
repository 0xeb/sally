// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

// stdafx.h : include file for standard system include files,
// or project specific include files that are used frequently, but
// are changed infrequently
//

#pragma once

#ifndef OPENSAL_VERSION // version built for Salamander distribution will not be backward compatible with version 5.0 (unnecessary complication)
#define SALSDK_COMPATIBLE_WITH_VER 103
// wide: only ever consumed narrow at DiskMapPlugin.cpp's version-check MessageBox
// (below) - safe to widen the macro itself since it's plugin-local, single-use, unlike the
// shared REQUIRE_LAST_VERSION_OF_SALAMANDER macro other plugins in this backlog use.
#define REQUIRE_COMPATIBLE_SAL_VERSION L"This plugin requires Open Salamander 5.0 or later."
#endif // OPENSAL_VERSION

//#define TIMINGTEST

#define SALAMANDER
//#define TRACE_ENABLE
#define WM_APP_ICONLOADED (WM_APP + 1)
#define WM_APP_DIRPOPULATED (WM_APP + 2) //wParam = 0; lParam = CZRoot
#define WM_APP_LOGUPDATED (WM_APP + 3)   //wParam = count; lParam = logger

#define WIN32_LEAN_AND_MEAN // exclude rarely-used stuff from Windows headers
// Windows Header Files:
#include <windows.h>

// Platform wrappers (sal_platform): file, path and environment access go
// through the same interfaces as sally.exe.
#include "common/IFileSystem.h"
#include "common/IPathService.h"
#include "common/IEnvironment.h"
#include "common/IProcess.h"
#include "common/IModuleLoader.h"
#include "common/SalLock.h"
#include "common/SalTime.h"
#include "common/SalThread.h"
#include "common/SalTimeConvert.h"
#include "common/SalSync.h"
#include "common/SalLocale.h"
#include "common/SalStr.h"
#include "common/SalText.h"
#include "common/SalCodePage.h"
#include "common/SalCrt.h"
#include "common/SalGuard.h"
#include "common/IRegistry.h"
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <windowsx.h> // helper macros

// C RunTime Header Files
#include <malloc.h>
#include <tchar.h>

// CRT diagnostics and utility headers
#include <crtdbg.h>
#include <limits.h>
#include <process.h>
#include <commctrl.h>
#include <ostream>
#include <stdio.h>
#include <time.h>

// Salamander headers
#include "versinfo.rh2"

#include "spl_com.h"
//#include "spl_arc.h"
#include "spl_base.h"
#include "spl_gen.h"
//#include "spl_fs.h"
#include "spl_menu.h"
//#include "spl_thum.h"
//#include "spl_view.h"
#include "spl_vers.h"
#include "spl_gui.h"

#include "dbg.h"
#include "auxtools.h"
//#include "mhandles.h"

//#include "DiskMapPlugin.rh"
//#include "arraylt.h"
//#include "winliblt.h"
//#include "dialogs.h"
//#include "demoplug.h"
//#include "demoplug.rh"

// TODO: reference additional headers your program requires here

#ifndef ARRAYSIZE
#define RTL_NUMBER_OF_V1(A) (sizeof(A) / sizeof((A)[0]))
#define RTL_NUMBER_OF_V2(A) RTL_NUMBER_OF_V1(A)
#define ARRAYSIZE(A) RTL_NUMBER_OF_V2(A)
#endif // ARRAYSIZE

#include "../DiskMap/Resources/DiskMap.rh2"
