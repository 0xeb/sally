// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/ArchiveTree.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace sally::qt::external_archivers
{
struct Services
{
    std::function<std::wstring(std::uint32_t id)> text;
    std::function<void(const std::wstring& text)> error;
    std::function<bool(const std::wstring& text)> confirm;
    std::function<std::wstring(const std::wstring& variable)> program;
    std::function<bool(const std::wstring& folder, std::uint64_t size)> enoughSpace;
    std::function<bool(const std::wstring& source, const std::wstring& target, const std::wstring& shown, const std::wstring& shownAs)>
        move;
};

struct CustomCommand
{
    std::wstring program;
    std::wstring arguments;
    bool ansiList = false;
};
bool PackCustom(const Services& services, const CustomCommand& command, const std::wstring& file, const std::wstring& sourceDir,
                const std::vector<std::wstring>& names);
bool UnpackCustom(const Services& services, const CustomCommand& command, const std::wstring& file, const std::wstring& masks,
                  const std::wstring& targetDir);

bool List(const Services& services, int archiver, const std::wstring& file, archives::ArchiveTree& tree);
bool Unpack(const Services& services, int archiver, const std::wstring& file, const archives::ArchiveNode& folder, bool caseSensitive,
            const std::wstring& root, const std::vector<std::wstring>& names, const std::wstring& targetDir);
bool UnpackOneFile(const Services& services, int archiver, const std::wstring& file, const std::wstring& nameInArchive,
                   const std::wstring& targetDir);
bool Pack(const Services& services, int archiver, const std::wstring& file, const std::wstring& root, bool move,
          const std::wstring& sourceDir, const std::vector<std::wstring>& names);
bool Delete(const Services& services, int archiver, const std::wstring& file, const archives::ArchiveNode& folder, bool caseSensitive,
            const std::wstring& root, const std::vector<std::wstring>& names);
}
