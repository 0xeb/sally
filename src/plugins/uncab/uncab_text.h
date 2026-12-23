// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <vector>

bool ProjectCabBytesToWide(const char* source, std::wstring& target);
bool DecodeCabMemberName(const char* source, bool utf8, std::wstring& target);
bool ProjectWideToCabBytes(const wchar_t* source, std::string& target);
bool EqualCabBytesIgnoringCase(const char* left, const char* right);
bool EqualCabMemberNames(const std::wstring& left, const std::wstring& right) noexcept;

std::vector<std::wstring> SplitUnCabMasks(const wchar_t* masks);
