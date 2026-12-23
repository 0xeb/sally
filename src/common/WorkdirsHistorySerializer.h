// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/IRegistry.h"

#include <string>
#include <vector>

namespace sally::path::history
{
enum class EntryKind
{
    Disk = 0,
    Archive = 1,
    PluginFS = 2,
};

struct Entry
{
    EntryKind kind;
    std::wstring nameW;
    std::wstring userPartW;
};

std::wstring SerializeEntry(const Entry& entry);

using PluginFSPathDetector = bool (*)(const wchar_t* path,
                                     std::wstring& outFsName,
                                     std::wstring& outUserPart);

bool ParseEntry(const std::wstring& payloadW, Entry& outEntry,
                PluginFSPathDetector detector = nullptr);

bool WriteEntries(IRegistry* reg, HKEY historyKey, const std::vector<Entry>& entries);
void ReadEntries(IRegistry* reg, HKEY historyKey, std::vector<Entry>& outEntries,
                 PluginFSPathDetector detector = nullptr);
}
