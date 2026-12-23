// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

namespace sally::registry
{

bool WriteHistoryEntry(HKEY key, int index, const wchar_t* text);

std::wstring ReadHistoryEntry(HKEY key, int index);

bool HistoryEntryExists(HKEY key, int index);

std::wstring HonestValueName(int index);
std::string LegacyValueName(int index);

}
