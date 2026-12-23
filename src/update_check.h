// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

namespace UpdateCheck
{

void RemoveRetiredFiles();

BOOL RetireCheckVer(HWND parent, BOOL canDeletePluginKey);

void OnStarted();
void OnStopping();

void CheckNow(HWND parent);
void ShowWhatsNew(HWND parent);
void AppearanceChanged(HWND parent);
LRESULT HandleAppearanceRequest(HWND parent, WPARAM receiver);

}
