// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

//****************************************************************************
//
// Copyright (c) 2023 Open Salamander Authors
//
// This is a part of the Open Salamander SDK library.
//
//****************************************************************************

#pragma once

#define WIN32_LEAN_AND_MEAN // exclude rarely-used stuff from Windows headers

#include <windows.h>

// Platform wrappers (sal_platform): file, path and environment access go
// through the same interfaces as sally.exe.
#include "common/IFileSystem.h"
#include "common/IPathService.h"
#include "common/IEnvironment.h"
#include "common/IProcess.h"
#include "common/IModuleLoader.h"
#include "common/IShell.h"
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
#ifdef _MSC_VER
#include <crtdbg.h>
#endif // _MSC_VER
#include <limits.h>
#include <process.h>
#include <commctrl.h>
#include <ostream>
#include <stdio.h>
#include <time.h>

#if defined(_DEBUG) && defined(_MSC_VER) // without passing file+line to 'new' operator, list of memory leaks shows only 'crtdbg.h(552)'
#define new new (_NORMAL_BLOCK, __FILE__, __LINE__)
#endif

// If DEMOPLUG_COMPATIBLE_WITH_500 is defined, plugin is compiled as compatible with Salamander 5.0
// (otherwise it is compiled for current version of Salamander and later).
// NOTE: the ideal is to define DEMOPLUG_COMPATIBLE_WITH_500 for whole plugin project
//       in Project Settings. DemoPlug defines it here just to make adding/removing easier.
#define DEMOPLUG_COMPATIBLE_WITH_500

#ifdef DEMOPLUG_COMPATIBLE_WITH_500
#define SALSDK_COMPATIBLE_WITH_VER 103 // 103 = Open Salamander 5.0 (SDK will be defined to be compatible with version 5.0)
#endif                                 // DEMOPLUG_COMPATIBLE_WITH_500

#include "versinfo.rh2"


#include "spl_com.h"
#include "spl_base.h"
#include "spl_arc.h"
#include "spl_gen.h"
#include "spl_fs.h"
#include "spl_menu.h"
#include "spl_thum.h"
#include "spl_view.h"
#include "spl_vers.h"
#include "spl_gui.h"

#include "common/unicode/helpers.h"

#include "dbg.h"
#include "mhandles.h"
#include "arraylt.h"
#include "winliblt.h"
#include "auxtools.h"
#include "dialogs.h"
#include "demoplug.h"
#include "demoplug.rh"
#include "demoplug.rh2"
#include "lang\lang.rh"

#ifdef __BORLANDC__
#define min(a, b) (((a) < (b)) ? (a) : (b))
#define max(a, b) (((a) > (b)) ? (a) : (b))
#endif // __BORLANDC__
