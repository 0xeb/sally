// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#ifdef _WIN32
#define SAL_TRY __try
#define SAL_EXCEPT(filter) __except (filter)
#else
#define SAL_TRY if (true)
#define SAL_EXCEPT(filter) else for (; false;)
#endif
