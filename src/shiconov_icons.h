// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

typedef HRESULT(STDAPICALLTYPE* ShellIconExtractFn)(PCSTR pszIconFile, int iIndex, UINT uFlags,
                                                    HICON* phiconLarge, HICON* phiconSmall,
                                                    UINT nIconSize);

int LoadShellOverlayIcons(const char* iconFile, int iconIndex, const int* sizes, int sizeCount,
                          HICON* icons, ShellIconExtractFn extract = NULL);

typedef HRESULT(STDAPICALLTYPE* ShellIconExtractFnW)(PCWSTR pszIconFile, int iIndex, UINT uFlags,
                                                     HICON* phiconLarge, HICON* phiconSmall,
                                                     UINT nIconSize);

int LoadShellOverlayIconsW(const wchar_t* iconFile, int iconIndex, const int* sizes, int sizeCount,
                           HICON* icons, ShellIconExtractFnW extract = NULL);
