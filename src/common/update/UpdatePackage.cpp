// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "update/UpdatePackage.h"

#include "SalText.h"
#include "update/UpdatePlatform.h"

#include <algorithm>
#include <vector>

#ifndef IMAGE_FILE_MACHINE_AMD64
#define IMAGE_FILE_MACHINE_I386 0x014c
#define IMAGE_FILE_MACHINE_AMD64 0x8664
#define IMAGE_FILE_MACHINE_ARM64 0xAA64
#endif

namespace Sally::Update
{

std::wstring StagingFolderFor(const std::wstring& workFolder, const std::wstring& version, const std::wstring& arch)
{
    std::wstring name = version;
    if (!name.empty() && (name[0] == L'v' || name[0] == L'V'))
        name.erase(0, 1);
    return JoinPath(workFolder, L"v" + name + L"-" + arch);
}

std::wstring StagedFilesFolder(const std::wstring& staging)
{
    return JoinPath(staging, L"files");
}

std::wstring UpdateResultPath(const std::wstring& workFolder)
{
    return JoinPath(workFolder, L"result.txt");
}

WORD MachineForArch(const std::wstring& arch)
{
    if (SalCompareStringOrdinal(arch.c_str(), -1, L"x64", -1, TRUE) == CSTR_EQUAL)
        return IMAGE_FILE_MACHINE_AMD64;
    if (SalCompareStringOrdinal(arch.c_str(), -1, L"x86", -1, TRUE) == CSTR_EQUAL)
        return IMAGE_FILE_MACHINE_I386;
    if (SalCompareStringOrdinal(arch.c_str(), -1, L"ARM64", -1, TRUE) == CSTR_EQUAL)
        return IMAGE_FILE_MACHINE_ARM64;
    return 0;
}

bool ReadPeMachine(const std::wstring& path, WORD& machine)
{
    machine = 0;
    UpdateFile file;
    DWORD error = 0;
    if (!file.Open(path, UpdateFile::Mode::Read, error))
        return false;
    unsigned char header[4096];
    size_t read = 0;
    const bool ok = file.Read(header, sizeof(header), read, error);
    file.Close();
    if (!ok || read < 0x40 || header[0] != 'M' || header[1] != 'Z')
        return false;
    const DWORD peOffset = header[0x3C] | (header[0x3D] << 8) | (header[0x3E] << 16) | (DWORD(header[0x3F]) << 24);
    if (peOffset > read - 6 || header[peOffset] != 'P' || header[peOffset + 1] != 'E' ||
        header[peOffset + 2] != 0 || header[peOffset + 3] != 0)
        return false;
    machine = static_cast<WORD>(header[peOffset + 4] | (header[peOffset + 5] << 8));
    return true;
}

bool VersionMatches(const std::wstring& actual, const std::wstring& expected)
{
    std::wstring wanted = expected;
    if (!wanted.empty() && (wanted[0] == L'v' || wanted[0] == L'V'))
        wanted.erase(0, 1);
    auto split = [](const std::wstring& text, std::vector<unsigned long>& parts) {
        parts.clear();
        size_t start = 0;
        while (start <= text.size())
        {
            size_t end = text.find(L'.', start);
            if (end == std::wstring::npos)
                end = text.size();
            const std::wstring part = text.substr(start, end - start);
            if (part.empty() || part.size() > 9 || part.find_first_not_of(L"0123456789") != std::wstring::npos)
                return false;
            parts.push_back(std::stoul(part));
            start = end + 1;
        }
        return true;
    };
    std::vector<unsigned long> have;
    std::vector<unsigned long> want;
    if (!split(actual, have) || !split(wanted, want) || want.empty() || want.size() > have.size())
        return false;
    for (size_t i = 0; i < want.size(); ++i)
    {
        if (have[i] != want[i])
            return false;
    }
    return true;
}

VersionOrder CompareVersionText(const std::wstring& installed, const std::wstring& package)
{
    auto split = [](const std::wstring& text, std::vector<unsigned long>& parts) {
        parts.clear();
        size_t start = 0;
        while (start <= text.size())
        {
            size_t end = text.find(L'.', start);
            if (end == std::wstring::npos)
                end = text.size();
            const std::wstring part = text.substr(start, end - start);
            if (part.empty() || part.size() > 9 || part.find_first_not_of(L"0123456789") != std::wstring::npos)
                return false;
            parts.push_back(std::stoul(part));
            start = end + 1;
        }
        return true;
    };
    std::vector<unsigned long> have;
    std::vector<unsigned long> offered;
    if (!split(installed, have) || !split(package, offered))
        return VersionOrder::Unknown;
    const size_t count = (std::max)(have.size(), offered.size());
    for (size_t i = 0; i < count; ++i)
    {
        const unsigned long a = i < have.size() ? have[i] : 0;
        const unsigned long b = i < offered.size() ? offered[i] : 0;
        if (a != b)
            return b > a ? VersionOrder::Newer : VersionOrder::Older;
    }
    return VersionOrder::Same;
}

std::wstring InstallRootOfUpdater(const std::wstring& updaterPath)
{
    const size_t file = updaterPath.find_last_of(L"\\/");
    if (file == std::wstring::npos || file == 0)
        return std::wstring();
    const std::wstring folder = updaterPath.substr(0, file);
    const size_t parent = folder.find_last_of(L"\\/");
    if (parent == std::wstring::npos)
        return std::wstring();
    const std::wstring name = folder.substr(parent + 1);
    if (SalCompareStringOrdinal(name.c_str(), -1, L"utils", -1, TRUE) != CSTR_EQUAL)
        return std::wstring();
    return folder.substr(0, parent);
}

}
