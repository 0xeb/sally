// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/SalWinTypes.h"
#include "common/ui/MainFramePalette.h"

class QWidget;

bool QtChooseColor(QWidget* owner, SalRgb& colour, DWORD* custom  );
