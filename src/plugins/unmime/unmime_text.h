// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <vector>

bool DecodeUnmimeNameBytes(const std::string& bytes, std::wstring& name);
bool EqualUnmimeNameBytesAndWide(const std::string& bytes, const wchar_t* name);

bool DecodeUnmimeAsciiToken(const std::string& bytes, std::wstring& token);
bool EncodeUnmimeAsciiToken(const std::wstring& token, std::string& bytes);

std::vector<std::wstring> SplitUnmimeMasks(const wchar_t* masks);
