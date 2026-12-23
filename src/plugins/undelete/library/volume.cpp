// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "..\undelete.rh2"
#include "snapshot.h"

#include "miscstr.h"
#include "os.h"
#include "volume.h"

template <>
const wchar_t* CVolume<wchar_t>::STRING_VOLUME_NT = L"\\\\.\\";

template <>
const wchar_t* CVolume<wchar_t>::STRING_VOLUME_95 = L"\\\\.\\vwin32";

template <>
const wchar_t* CVolume<wchar_t>::STRING_ROOT = L"?:\\";

template <>
const wchar_t* CVolume<wchar_t>::STRING_FAT32 = L"FAT32";

template <>
const wchar_t CVolume<wchar_t>::CHAR_A = L'A';

template <>
const wchar_t CVolume<wchar_t>::CHAR_BSLASH = L'\\';

template <>
const wchar_t CVolume<wchar_t>::CHAR_COLON = L':';
