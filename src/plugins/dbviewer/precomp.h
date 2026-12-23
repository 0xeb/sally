// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#define WIN32_LEAN_AND_MEAN // exclude rarely-used stuff from Windows headers

#include <tchar.h>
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
#include <crtdbg.h>
#include <ostream>
#include <olectl.h>
#include <commctrl.h>
#include <limits.h>
#include <exdisp.h>
#include <process.h>
#include <objbase.h>
#include <stdio.h>
#include "../shared/actions/ActionEndpoint.h"
#include "../shared/actions/ActionState.h"
#include "../shared/actions/DialogActionWindow.h"
#include "../shared/actions/DynamicActionPublisher.h"
#include "encoding_actions.h"
#include <mutex>
#include <atomic>
#include <algorithm>
#include <map>

#if defined(_DEBUG) && defined(_MSC_VER) // without passing file+line to 'new' operator, list of memory leaks shows only 'crtdbg.h(552)'
#define new new (_NORMAL_BLOCK, __FILE__, __LINE__)
#endif

#include "versinfo.rh2"

#include "spl_com.h"
#include "spl_base.h"
#include "spl_arc.h"
#include "spl_gen.h"
#include "spl_view.h"
#include "spl_vers.h"
#include "spl_gui.h"
#include "dbg.h"
#include "arraylt.h"
#include "winliblt.h"

#include "const.h"
