// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>
#include <commctrl.h>

#include <algorithm>
#include <ostream>
#include <string>
#include <utility>
#include <vector>
#include <stdlib.h>
#include <string.h>

#include "common/handles.h"
#include "common/array.h"
#include "common/widepath.h"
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
#include "plugins/shared/spl_com.h"

#ifndef CALL_STACK_MESSAGE_NONE
#define CALL_STACK_MESSAGE_NONE
#endif

#ifndef CALL_STACK_MESSAGE1
#define CALL_STACK_MESSAGE1(message)
#endif

#ifndef DEBUG_SLOW_CALL_STACK_MESSAGE1
#define DEBUG_SLOW_CALL_STACK_MESSAGE1(message)
#endif
