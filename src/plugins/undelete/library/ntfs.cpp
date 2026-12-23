// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"

#include "..\undelete.rh2"
//#include "texts.rh2"

#include "undelete.h"
#include "miscstr.h"
#include "os.h"
#include "volume.h"
#include "snapshot.h"
#include "volenum.h"
#include "bitmap.h"

#include "../undelete.rh2"
#include "../dialogs.h"
#include "../undelete.h"

#include "dataruns.h"
#include "stream.h"
#include "ntfs.h"

// **************************************************************************************
//
//   CMFTSnapshot
//

template <>
const wchar_t* const CMFTSnapshot<wchar_t>::STRING_EMPTY = L"";

template <>
const wchar_t* const CMFTSnapshot<wchar_t>::STRING_DOT = L".";

template <>
const wchar_t* const CMFTSnapshot<wchar_t>::STRING_MFT = L"$MFT";

template <>
const wchar_t* const CMFTSnapshot<wchar_t>::STRING_EFS = L"$EFS";

template <>
const wchar_t* const CMFTSnapshot<wchar_t>::STRING_BITMAP = L"$Bitmap";
