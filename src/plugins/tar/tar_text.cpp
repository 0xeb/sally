// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "tar_text.h"
#include "archive_name.h"

#include "common/Win32TextCodec.h"

bool DecodeTarLegacyName(const char* bytes, std::wstring& name)
{
    return DecodeArchiveMemberNameLenient(bytes, false, name);
}

bool EncodeTarUtf8Name(const std::wstring& name, std::string& bytes)
{
    return Win32EncodeText(CP_UTF8, name, bytes).Succeeded();
}
