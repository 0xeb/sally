// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

class IFileSystem;
class IFileEnumerator;
class IPathService;

IFileSystem* GetPosixFileSystem();
IFileEnumerator* GetPosixFileEnumerator();
IPathService* GetPosixPathService();

bool SalPosixWildcardMatch(const wchar_t* pattern, const wchar_t* name);
