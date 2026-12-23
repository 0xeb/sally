// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "common/IEnvironment.h"
#include "linux/PosixSettingsServices.h"

IEnvironment* gEnvironment = GetPosixEnvironment();
