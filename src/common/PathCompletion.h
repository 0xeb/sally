// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "IFileEnumerator.h"

namespace Sally::PathCompletion
{

struct Target
{
    bool Complete = false;
    std::wstring Directory;
    std::wstring Head;
};

Target Resolve(const std::wstring& typedHead, const std::wstring& baseDirectory);

std::vector<std::wstring> Candidates(const std::wstring& head, std::vector<std::wstring> names, size_t maxCount);

enum class CandidateKinds
{
    Folders,
    FoldersAndFiles,
};

struct CandidateOptions
{
    CandidateKinds Kinds = CandidateKinds::Folders;
    bool AppendFolderSeparator = false;
    std::function<bool(const std::wstring& fileName)> ExcludeFile;
};

std::vector<std::wstring> ListCandidates(IFileEnumerator& enumerator, const Target& target, size_t maxCount,
                                         const CandidateOptions& options = {});

CandidateKinds SuggestionKindsFor(size_t operationItemCount, bool singleItemIsFile, bool sourceIsDisk);

constexpr size_t MaxSuggestions = 1000;

struct ArchiveFolderTree
{
    std::wstring Archive;
    std::map<std::wstring, std::vector<std::wstring>> Children;
};

std::wstring FoldArchiveKey(const std::wstring& path);

constexpr size_t MaxArchiveFolders = 50000;

class ArchiveFolderEnumerator : public IFileEnumerator
{
public:
    explicit ArchiveFolderEnumerator(std::vector<ArchiveFolderTree> archives);
    bool Claims(const std::wstring& directory) const;
    bool Empty() const { return Archives.empty(); }

    HENUM StartEnum(const wchar_t* path, const wchar_t* pattern = nullptr) override;
    EnumResult NextFile(HENUM handle, FileEnumEntry& entry) override;
    void EndEnum(HENUM handle) override;

private:
    const std::vector<std::wstring>* Find(const std::wstring& directory) const;
    std::vector<ArchiveFolderTree> Archives;
};

}
