// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// Winsock 2 must precede Windows headers.
#include <winsock2.h>
#include <ws2tcpip.h>
#include "common/SalSocket.h"
#include <windows.h>

// Platform wrappers (sal_platform): file, path and environment access go
// through the same interfaces as sally.exe.
#include "common/IFileSystem.h"
#include "common/IPathService.h"
#include "common/IEnvironment.h"
#include "common/IProcess.h"
#include "common/IModuleLoader.h"
#include "common/IShell.h"
#include "common/IClipboard.h"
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
#include "common/LegacyFileApi.h"
#include <tchar.h>
#include <commctrl.h>
#include <shlobj.h>
#include <crtdbg.h>
#include <limits.h>
#include <process.h>
#include <commctrl.h>
#include <ostream> // for version 2.5 beta 7 and newer
#include <optional>
#include <string>
#include <stdio.h>
#include <time.h>

#if defined(_DEBUG) && defined(_MSC_VER) // without passing file+line to 'new' operator, list of memory leaks shows only 'crtdbg.h(552)'
#define new new (_NORMAL_BLOCK, __FILE__, __LINE__)
#endif

#include "versinfo.rh2"

#include "spl_com.h"
#include "spl_base.h"
#include "spl_gen.h"
#include "spl_fs.h"
#include "spl_menu.h"
#include "spl_gui.h"
#include "spl_vers.h"
#include "spl_zlib.h"

#include "ftpcompat.h"

#include "dbg.h"
#include "mhandles.h"
#include "arraylt.h"
#include "winliblt.h"
#include "auxtools.h"
#include "ftp.rh"
#include "ftp.rh2"
#include "lang\lang.rh"
#include "ftputils.h"
#include "ftp_text_codec.h"
#include "ftp_owned_path.h"
#include "ftp.h"
#include "dialogs.h"
#include "ssl.h"
#include "sockets.h"
#include "ctrlcon.h"
#include "parser.h"
#include "operats.h"
#include "ftp_diskwork_core.h"
#include "datacon.h"
