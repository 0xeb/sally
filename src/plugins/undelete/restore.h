// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

BOOL PrepareRestoreDirectory(const wchar_t* targetPath, HWND parent);

BOOL RestoreEncryptedFiles(const wchar_t* targetPath, HWND parent, bool* fullSuccess = nullptr);
