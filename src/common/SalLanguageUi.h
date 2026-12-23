// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

INT_PTR SalDialogBoxParam(HINSTANCE module, int resID, HWND parent, DLGPROC proc, LPARAM param);
HWND SalCreateDialogParam(HINSTANCE module, int resID, HWND parent, DLGPROC proc, LPARAM param);
const DLGTEMPLATE* SalDialogTemplate(HINSTANCE module, int resID);
HMENU SalLoadMenu(HINSTANCE module, int resID);
HACCEL SalLoadAccelerators(HINSTANCE module, int resID);
