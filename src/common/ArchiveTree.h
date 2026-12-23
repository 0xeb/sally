// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DiskListing.h"

#include <cstdint>
#include <cwctype>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace sally::archives
{
struct ArchiveNode
{
    DiskListingEntry entry;
    bool directory = false;
    std::uintptr_t pluginData = 0;
    std::vector<std::unique_ptr<ArchiveNode>> dirs;
    std::vector<std::unique_ptr<ArchiveNode>> files;
};

inline bool ArchiveNamesEqual(const std::wstring& a, const std::wstring& b, bool caseSensitive)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); i++)
        if (caseSensitive ? a[i] != b[i] : std::towlower(a[i]) != std::towlower(b[i]))
            return false;
    return true;
}

inline std::vector<std::wstring> ArchivePathParts(const std::wstring& path)
{
    std::vector<std::wstring> parts;
    std::wstring part;
    for (wchar_t c : path)
    {
        if (c == L'\\' || c == L'/')
        {
            if (!part.empty())
                parts.push_back(part);
            part.clear();
        }
        else
            part += c;
    }
    if (!part.empty())
        parts.push_back(part);
    return parts;
}

class ArchiveTree
{
public:
    ArchiveTree() { root_.directory = true; }

    void SetCaseSensitive(bool caseSensitive) { caseSensitive_ = caseSensitive; }
    bool CaseSensitive() const { return caseSensitive_; }

    bool AddFile(const std::wstring& path, const DiskListingEntry& file, std::uintptr_t pluginData = 0)
    {
        ArchiveNode* folder = MakeFolder(path, file);
        if (folder == nullptr || file.name.empty())
            return false;
        auto node = std::make_unique<ArchiveNode>();
        node->entry = file;
        node->pluginData = pluginData;
        folder->files.push_back(std::move(node));
        return true;
    }
    bool AddDir(const std::wstring& path, const DiskListingEntry& dir, std::uintptr_t pluginData = 0)
    {
        ArchiveNode* folder = MakeFolder(path, dir);
        if (folder == nullptr || dir.name.empty() || dir.name == L"..")
            return false;
        for (auto& existing : folder->dirs)
            if (ArchiveNamesEqual(existing->entry.name, dir.name, caseSensitive_))
            {
                existing->entry = dir;
                existing->entry.attributes |= FILE_ATTRIBUTE_DIRECTORY;
                existing->pluginData = pluginData;
                return true;
            }
        auto node = std::make_unique<ArchiveNode>();
        node->entry = dir;
        node->entry.attributes |= FILE_ATTRIBUTE_DIRECTORY;
        node->directory = true;
        node->pluginData = pluginData;
        folder->dirs.push_back(std::move(node));
        return true;
    }

    const ArchiveNode* Find(const std::wstring& path) const
    {
        const ArchiveNode* at = &root_;
        for (const std::wstring& part : ArchivePathParts(path))
        {
            const ArchiveNode* next = nullptr;
            for (const auto& dir : at->dirs)
                if (ArchiveNamesEqual(dir->entry.name, part, caseSensitive_))
                {
                    next = dir.get();
                    break;
                }
            if (next == nullptr)
                return nullptr;
            at = next;
        }
        return at;
    }
    std::wstring Existing(const std::wstring& path, bool& cut) const
    {
        cut = false;
        std::wstring out;
        const ArchiveNode* at = &root_;
        for (const std::wstring& part : ArchivePathParts(path))
        {
            const ArchiveNode* next = nullptr;
            for (const auto& dir : at->dirs)
                if (ArchiveNamesEqual(dir->entry.name, part, caseSensitive_))
                {
                    next = dir.get();
                    break;
                }
            if (next == nullptr)
            {
                cut = true;
                break;
            }
            out += (out.empty() ? L"" : L"\\") + next->entry.name;
            at = next;
        }
        return out;
    }
    const ArchiveNode& Root() const { return root_; }

    static DiskListing List(const ArchiveNode& folder)
    {
        DiskListing listing;
        listing.status = DiskListingStatus::Complete;
        for (const auto& dir : folder.dirs)
            listing.entries.push_back(dir->entry);
        for (const auto& file : folder.files)
            listing.entries.push_back(file->entry);
        return listing;
    }

private:
    ArchiveNode* MakeFolder(const std::wstring& path, const DiskListingEntry& from)
    {
        ArchiveNode* at = &root_;
        for (const std::wstring& part : ArchivePathParts(path))
        {
            if (part == L"..")
                return nullptr;
            ArchiveNode* next = nullptr;
            for (auto& dir : at->dirs)
                if (ArchiveNamesEqual(dir->entry.name, part, caseSensitive_))
                {
                    next = dir.get();
                    break;
                }
            if (next == nullptr)
            {
                auto node = std::make_unique<ArchiveNode>();
                node->entry.name = part;
                node->entry.attributes = FILE_ATTRIBUTE_DIRECTORY;
                node->entry.lastWriteTime = from.lastWriteTime;
                node->directory = true;
                next = node.get();
                at->dirs.push_back(std::move(node));
            }
            at = next;
        }
        return at;
    }

    ArchiveNode root_;
    bool caseSensitive_ = false;
    std::shared_ptr<void> pluginState_;

public:
    void SetPluginState(std::shared_ptr<void> state, void* data)
    {
        pluginState_ = std::move(state);
        pluginInterface_ = data;
    }
    void* PluginInterface() const { return pluginInterface_; }

private:
    void* pluginInterface_ = nullptr;
};

struct ArchiveWalkItem
{
    std::wstring name;
    bool directory = false;
    const ArchiveNode* node = nullptr;
};

inline std::vector<ArchiveWalkItem> ArchiveSelectionWalk(const ArchiveNode& folder, const std::vector<std::wstring>& names,
                                                         int mode, bool caseSensitive)
{
    std::vector<ArchiveWalkItem> out;
    struct Walker
    {
        std::vector<ArchiveWalkItem>& out;
        int mode;
        void Below(const ArchiveNode& dir, const std::wstring& prefix)
        {
            for (const auto& sub : dir.dirs)
            {
                out.push_back({prefix + L"\\" + sub->entry.name, true, sub.get()});
                Below(*sub, prefix + L"\\" + sub->entry.name);
            }
            if (mode == 1)
                for (const auto& file : dir.files)
                    out.push_back({prefix + L"\\" + file->entry.name, false, file.get()});
        }
    } walker{out, mode};
    for (const std::wstring& name : names)
    {
        const ArchiveNode* found = nullptr;
        for (const auto& dir : folder.dirs)
            if (found == nullptr && ArchiveNamesEqual(dir->entry.name, name, caseSensitive))
                found = dir.get();
        for (const auto& file : folder.files)
            if (found == nullptr && ArchiveNamesEqual(file->entry.name, name, caseSensitive))
                found = file.get();
        if (found == nullptr)
            continue;
        out.push_back({found->entry.name, found->directory, found});
        if (found->directory && mode != 0)
            walker.Below(*found, found->entry.name);
    }
    return out;
}

struct ArchiveSizes
{
    std::uint64_t size = 0, files = 0, dirs = 0;
    std::vector<std::uint64_t> sizes;
    std::vector<std::pair<std::wstring, std::uint64_t>> folders;
};

inline ArchiveSizes ArchiveSelectionSizes(const ArchiveNode& folder, const std::vector<std::wstring>& names, bool caseSensitive)
{
    ArchiveSizes out;
    for (const std::wstring& name : names)
    {
        const std::vector<ArchiveWalkItem> items = ArchiveSelectionWalk(folder, {name}, 1, caseSensitive);
        const std::uint64_t before = out.size;
        for (const ArchiveWalkItem& item : items)
            if (item.directory)
                out.dirs++;
            else
            {
                out.files++;
                out.size += item.node->entry.size;
                out.sizes.push_back(item.node->entry.size);
            }
        if (!items.empty() && items.front().directory)
            out.folders.emplace_back(items.front().name, out.size - before);
    }
    return out;
}

inline bool ArchiveExtensionMatches(const std::wstring& name, const std::wstring& extension)
{
    if (extension.empty() || name.size() < extension.size() + 1)
        return false;
    const size_t start = name.size() - extension.size();
    if (name[start - 1] != L'.')
        return false;
    for (size_t i = 0; i < extension.size(); i++)
    {
        const wchar_t e = extension[i], n = name[start + i];
        if (e == L'#' ? !(n >= L'0' && n <= L'9') : std::towlower(e) != std::towlower(n))
            return false;
    }
    return true;
}

inline std::vector<std::wstring> ArchiveExtensionList(const std::wstring& list)
{
    std::vector<std::wstring> out;
    std::wstring one;
    for (wchar_t c : list + L";")
    {
        if (c == L';')
        {
            while (!one.empty() && one.front() == L'.')
                one.erase(0, 1);
            if (!one.empty())
                out.push_back(one);
            one.clear();
        }
        else if (c != L' ')
            one += c;
    }
    return out;
}

struct ArchivePathSplit
{
    std::wstring archive;
    std::wstring inner;
};

template <class IsFile, class IsArchive>
std::optional<ArchivePathSplit> SplitArchivePath(const std::wstring& path, size_t rootLength, IsFile isFile,
                                                 IsArchive isArchive, bool backslashSeparatesDisk = true)
{
    size_t at = rootLength;
    while (at <= path.size())
    {
        size_t end = at;
        while (end < path.size() && path[end] != L'/' && !(backslashSeparatesDisk && path[end] == L'\\'))
            end++;
        if (end > at)
        {
            const std::wstring prefix = path.substr(0, end);
            if (isFile(prefix))
            {
                if (!isArchive(prefix))
                    return std::nullopt;
                ArchivePathSplit split;
                split.archive = prefix;
                std::wstring inner = end < path.size() ? path.substr(end + 1) : std::wstring();
                for (wchar_t& c : inner)
                    if (c == L'/')
                        c = L'\\';
                while (!inner.empty() && inner.back() == L'\\')
                    inner.pop_back();
                split.inner = inner;
                return split;
            }
        }
        at = end + 1;
    }
    return std::nullopt;
}
}
