// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The archives' associations in the panels, toolkit-neutral: a line's shape (CPackerFormatConfigData: the
// extension list, whether it packs, the packer's and the unpacker's index - 0 and up an external archiver of
// CArchiverConfig, below 0 the plugin -index - 1), the profile's key ("Packers & Unpackers\Archive Association",
// CPackerFormatConfig::Save and Load), the match of a file name (PackIsArchive: the first line whose extension
// matches) and the external archivers' titles in CArchiverConfig::AddDefault's order.

#include "ArchiveTree.h"
#include "IRegistry.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace sally::archives
{
struct ArchiveAssociationLine
{
    std::wstring ext; // "zip;pk3;jar"
    bool usePacker = false;
    int packerIndex = 0;
    int unpackerIndex = 0;
    bool operator==(const ArchiveAssociationLine& o) const
    {
        return ext == o.ext && usePacker == o.usePacker && packerIndex == o.packerIndex && unpackerIndex == o.unpackerIndex;
    }
};

// CArchiverConfig::AddDefault: the external archivers' titles (IDS_EXT_JAR32 ... IDS_EXT_ACE16, consecutive), their
// index the archiver's
constexpr std::uint32_t ExternalArchiverTitleFirst = 10319;
constexpr int ExternalArchiverCount = 12;

// a plugin's index in a line (-index - 1) and back; -1: an external archiver
constexpr int PluginArchiverIndex(int plugin) { return -plugin - 1; }
constexpr int ArchiverPlugin(int index) { return index < 0 ? -index - 1 : -1; }

// PackIsArchive: the first line one of whose extensions 'name' ends with; -1: none
inline int FindArchiveAssociation(const std::vector<ArchiveAssociationLine>& lines, const std::wstring& name)
{
    for (size_t i = 0; i < lines.size(); i++)
        for (const std::wstring& ext : ArchiveExtensionList(lines[i].ext))
            if (ArchiveExtensionMatches(name, ext))
                return static_cast<int>(i);
    return -1;
}

constexpr const wchar_t* PackAndUnpackKey = L"Packers & Unpackers";
constexpr const wchar_t* ArchiveAssociationKey = L"Archive Association";

// LoadConfig's "Archive Association": "1", "2", ... each with "Extension List", "Packer Supported", "Packer Index" and
// "Unpacker Index" (CPackerFormatConfig::Load: a line missing a value ends the list); nothing when the key is not there
inline std::optional<std::vector<ArchiveAssociationLine>> SalReadArchiveAssociations(IRegistry& registry, HKEY root)
{
    HKEY pack = NULL, key = NULL;
    if (!registry.OpenKeyRead(root, PackAndUnpackKey, pack).success)
        return std::nullopt;
    const bool there = registry.OpenKeyRead(pack, ArchiveAssociationKey, key).success;
    registry.CloseKey(pack);
    if (!there)
        return std::nullopt;
    std::vector<ArchiveAssociationLine> lines;
    for (int i = 1;; i++)
    {
        HKEY sub = NULL;
        if (!registry.OpenKeyRead(key, std::to_wstring(i).c_str(), sub).success)
            break;
        ArchiveAssociationLine line;
        DWORD usePacker = 0, packer = 0, unpacker = 0;
        const bool good = registry.GetString(sub, L"Extension List", line.ext).success &&
                          registry.GetDWord(sub, L"Packer Supported", usePacker).success &&
                          registry.GetDWord(sub, L"Packer Index", packer).success &&
                          registry.GetDWord(sub, L"Unpacker Index", unpacker).success;
        registry.CloseKey(sub);
        if (!good)
            break;
        line.usePacker = usePacker != 0;
        line.packerIndex = static_cast<int>(packer);
        line.unpackerIndex = static_cast<int>(unpacker);
        lines.push_back(line);
    }
    registry.CloseKey(key);
    return lines;
}

// SaveConfig's "Archive Association": the key emptied (ClearKey), each line under its number
inline void SalWriteArchiveAssociations(IRegistry& registry, HKEY root, const std::vector<ArchiveAssociationLine>& lines)
{
    HKEY pack = NULL, key = NULL;
    if (!registry.CreateKey(root, PackAndUnpackKey, pack).success)
        return;
    const bool made = registry.CreateKey(pack, ArchiveAssociationKey, key).success;
    registry.CloseKey(pack);
    if (!made)
        return;
    std::vector<std::wstring> old;
    if (registry.EnumSubKeys(key, old).success)
        for (const std::wstring& name : old)
            registry.DeleteKeyRecursive(key, name.c_str());
    for (size_t i = 0; i < lines.size(); i++)
    {
        HKEY sub = NULL;
        if (!registry.CreateKey(key, std::to_wstring(i + 1).c_str(), sub).success)
            break;
        registry.SetString(sub, L"Extension List", lines[i].ext.c_str());
        registry.SetDWord(sub, L"Packer Supported", lines[i].usePacker ? 1 : 0);
        registry.SetDWord(sub, L"Packer Index", static_cast<DWORD>(lines[i].packerIndex));
        registry.SetDWord(sub, L"Unpacker Index", static_cast<DWORD>(lines[i].unpackerIndex));
        registry.CloseKey(sub);
    }
    registry.CloseKey(key);
}
} // namespace sally::archives
