// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

bool DragDropDiagEnabled();

void DragDropDiagRecord(const char* branch, DWORD keyState, DWORD effectIn, DWORD effectOut,
                        int tgtType, bool haveShellTarget, bool ownFolderDrop, bool tgtFile);

void DragDropDiagDataObject(IDataObject* dataObject, const wchar_t* curDir);
