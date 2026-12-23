// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>
#include <string>

void SalPathAppendW(std::wstring& path, const wchar_t* name);
BOOL SalPathAppendW(wchar_t* path, const wchar_t* name, int pathSize);

void SalPathAddBackslashW(std::wstring& path);
BOOL SalPathAddBackslashW(wchar_t* path, int pathSize);

void SalPathRemoveBackslashW(std::wstring& path);
void SalPathRemoveBackslashW(wchar_t* path);

void SalPathStripPathW(std::wstring& path);
void SalPathStripPathW(wchar_t* path);

const wchar_t* SalPathFindFileNameW(const wchar_t* path);

void SalPathRemoveExtensionW(std::wstring& path);
void SalPathRemoveExtensionW(wchar_t* path);

bool SalPathAddExtensionW(std::wstring& path, const wchar_t* extension);
BOOL SalPathAddExtensionW(wchar_t* path, const wchar_t* extension, int pathSize);

bool SalPathRenameExtensionW(std::wstring& path, const wchar_t* extension);
BOOL SalPathRenameExtensionW(wchar_t* path, const wchar_t* extension, int pathSize);

BOOL CutSpacesFromBothSidesW(wchar_t* path);

BOOL MakeValidFileNameW(std::wstring& name);

bool CutDirectoryW(std::wstring& path, std::wstring* cutDir = nullptr);

size_t AppendNextPathComponentW(const std::wstring& source, size_t& sourceEnd,
                                std::wstring& result);
void ReplacePathComponentW(std::wstring& path, size_t componentSeparator,
                           const wchar_t* correctedName);
