// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "../common/SalWinTypes.h"

#include <string>
#include <sys/stat.h>
#include <time.h>

std::string SalUtf8FromWide(const wchar_t* text);
std::string SalUtf8FromWide(const std::wstring& text);
std::wstring SalWideFromUtf8(const char* text);
std::wstring SalWideFromUtf8(const std::string& text);

bool SalIsWindowsShapedPath(const wchar_t* path);

bool SalPosixPathFromWide(const wchar_t* path, std::string& posixPath);

std::wstring SalWidePathFromPosix(const char* posixPath);
std::wstring SalWidePathFromPosix(const std::string& posixPath);

DWORD SalWin32ErrorFromErrno(int error);

FILETIME SalFileTimeFromTimespec(const timespec& time);
timespec SalTimespecFromFileTime(const FILETIME& time);

DWORD SalAttributesFromStat(const struct stat& info, const char* name, const struct stat* linkInfo = nullptr);
