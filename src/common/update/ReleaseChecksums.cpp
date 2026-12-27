// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "update/ReleaseChecksums.h"

#include <vector>

namespace Sally::Update
{

namespace
{

bool NormalizeHex(const std::string& text, std::string& hex)
{
    if (text.size() != 64)
        return false;
    hex.clear();
    for (char ch : text)
    {
        if (ch >= '0' && ch <= '9')
            hex.push_back(ch);
        else if (ch >= 'a' && ch <= 'f')
            hex.push_back(ch);
        else if (ch >= 'A' && ch <= 'F')
            hex.push_back(static_cast<char>(ch - 'A' + 'a'));
        else
            return false;
    }
    return true;
}

}

bool ParseSha256Sums(const std::string& text, std::vector<ChecksumEntry>& entries, std::string& error)
{
    entries.clear();
    error.clear();
    size_t start = 0;
    int lineNumber = 0;
    while (start < text.size())
    {
        size_t end = text.find('\n', start);
        if (end == std::string::npos)
            end = text.size();
        std::string line = text.substr(start, end - start);
        start = end + 1;
        ++lineNumber;
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.empty())
            continue;
        if (line.size() < 67 || line[64] != ' ' || (line[65] != ' ' && line[65] != '*'))
        {
            error = "line " + std::to_string(lineNumber) + " is not a checksum line";
            return false;
        }
        ChecksumEntry entry;
        if (!NormalizeHex(line.substr(0, 64), entry.Sha256))
        {
            error = "line " + std::to_string(lineNumber) + " has an invalid checksum";
            return false;
        }
        entry.FileName = line.substr(66);
        if (entry.FileName.empty() || entry.FileName.find_first_of("/\\") != std::string::npos)
        {
            error = "line " + std::to_string(lineNumber) + " has an invalid file name";
            return false;
        }
        if (FindChecksum(entries, entry.FileName) != nullptr)
        {
            error = "the file " + entry.FileName + " is listed twice";
            return false;
        }
        entries.push_back(entry);
    }
    if (entries.empty())
    {
        error = "no checksums";
        return false;
    }
    return true;
}

const ChecksumEntry* FindChecksum(const std::vector<ChecksumEntry>& entries, const std::string& fileName)
{
    for (const ChecksumEntry& entry : entries)
    {
        if (entry.FileName == fileName)
            return &entry;
    }
    return nullptr;
}

bool ParseGitHubSha256Digest(const std::string& digest, std::string& sha256)
{
    const std::string prefix = "sha256:";
    if (digest.compare(0, prefix.size(), prefix) != 0)
        return false;
    return NormalizeHex(digest.substr(prefix.size()), sha256);
}

}
