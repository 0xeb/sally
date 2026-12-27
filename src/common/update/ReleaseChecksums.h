// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SalWinTypes.h"

#include <string>
#include <vector>

namespace Sally::Update
{

struct ChecksumEntry
{
    std::string FileName;
    std::string Sha256;
};

bool ParseSha256Sums(const std::string& text, std::vector<ChecksumEntry>& entries, std::string& error);
const ChecksumEntry* FindChecksum(const std::vector<ChecksumEntry>& entries, const std::string& fileName);

bool ParseGitHubSha256Digest(const std::string& digest, std::string& sha256);

bool ComputeFileSha256(const std::wstring& path, std::string& sha256, DWORD& error);

}
