// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>
#include <cstring>
#include <string>

#include "common/Win32TextCodec.h"

inline bool ImportLegacyLogFont(const LOGFONTA& legacy, LOGFONTW& wide)
{
    wide.lfHeight = legacy.lfHeight;
    wide.lfWidth = legacy.lfWidth;
    wide.lfEscapement = legacy.lfEscapement;
    wide.lfOrientation = legacy.lfOrientation;
    wide.lfWeight = legacy.lfWeight;
    wide.lfItalic = legacy.lfItalic;
    wide.lfUnderline = legacy.lfUnderline;
    wide.lfStrikeOut = legacy.lfStrikeOut;
    wide.lfCharSet = legacy.lfCharSet;
    wide.lfOutPrecision = legacy.lfOutPrecision;
    wide.lfClipPrecision = legacy.lfClipPrecision;
    wide.lfQuality = legacy.lfQuality;
    wide.lfPitchAndFamily = legacy.lfPitchAndFamily;

    size_t length = 0;
    while (length < sizeof(legacy.lfFaceName) && legacy.lfFaceName[length] != '\0')
        ++length;

    std::wstring face;
    if (!Win32DecodeAcpPermissive(legacy.lfFaceName, length, face).Succeeded())
        return false;

    if (face.size() >= (sizeof(wide.lfFaceName) / sizeof(wchar_t)))
        return false;

    memset(wide.lfFaceName, 0, sizeof(wide.lfFaceName));
    if (!face.empty())
        memcpy(wide.lfFaceName, face.data(), face.size() * sizeof(wchar_t));
    return true;
}
