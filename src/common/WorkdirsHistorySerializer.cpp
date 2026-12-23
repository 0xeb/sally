// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "WorkdirsHistorySerializer.h"

#include <cstdio>
#include <utility>

namespace sally::path::history
{
namespace
{
std::wstring IndexValueNameW(int oneBasedIndex)
{
    return std::to_wstring(oneBasedIndex);
}
}

std::wstring SerializeEntry(const Entry& entry)
{
    std::wstring payload = entry.nameW;
    if (entry.kind == EntryKind::Archive || entry.kind == EntryKind::PluginFS)
    {
        payload.push_back(L':');
        payload += entry.userPartW;
    }
    return payload;
}

bool ParseEntry(const std::wstring& payloadW, Entry& outEntry, PluginFSPathDetector detector)
{
    if (payloadW.size() < 2)
        return false;

    if ((payloadW[0] == L'\\' && payloadW[1] == L'\\') || payloadW[1] == L':')
    {
        size_t sep = payloadW.find(L':', 2);
        if (sep == std::wstring::npos)
        {
            outEntry.kind = EntryKind::Disk;
            outEntry.nameW = payloadW;
            outEntry.userPartW.clear();
        }
        else
        {
            outEntry.kind = EntryKind::Archive;
            outEntry.nameW = payloadW.substr(0, sep);
            outEntry.userPartW = payloadW.substr(sep + 1);
        }
        return true;
    }

    if (payloadW[0] == L'/')
    {
        outEntry.kind = EntryKind::Disk;
        outEntry.nameW = payloadW;
        outEntry.userPartW.clear();
        return true;
    }

    if (detector == nullptr)
        return false;

    std::wstring fsName;
    std::wstring userPart;
    if (!detector(payloadW.c_str(), fsName, userPart))
        return false;

    outEntry.kind = EntryKind::PluginFS;
    outEntry.nameW = std::move(fsName);
    outEntry.userPartW = std::move(userPart);
    return true;
}

bool WriteEntries(IRegistry* reg, HKEY historyKey, const std::vector<Entry>& entries)
{
    if (reg == nullptr || historyKey == nullptr)
        return false;

    for (size_t i = 0; i < entries.size(); ++i)
    {
        const std::wstring payload = SerializeEntry(entries[i]);
        const std::wstring name = IndexValueNameW(static_cast<int>(i) + 1);
        if (!reg->SetString(historyKey, name.c_str(), payload.c_str()).success)
            return false;
    }
    return true;
}

void ReadEntries(IRegistry* reg, HKEY historyKey, std::vector<Entry>& outEntries,
                 PluginFSPathDetector detector)
{
    outEntries.clear();
    if (reg == nullptr || historyKey == nullptr)
        return;

    for (int i = 1;; ++i)
    {
        const std::wstring name = IndexValueNameW(i);
        std::wstring payload;
        RegistryResult result = reg->GetString(historyKey, name.c_str(), payload);
        if (!result.success)
            break;

        Entry entry;
        if (ParseEntry(payload, entry, detector))
            outEntries.push_back(std::move(entry));
    }
}
}
