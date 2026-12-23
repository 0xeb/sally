// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IFileEnumerator.h"
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>
#include <functional>

namespace sally::tree
{

std::wstring Normalize(const std::wstring& path);
std::wstring Parent(const std::wstring& path);
std::wstring Root(const std::wstring& path);
std::wstring Join(const std::wstring& parent, const std::wstring& name);
struct FolderSubject
{
    std::wstring path, parent, name;
    bool root;
};
FolderSubject DescribeFolderSubject(const std::wstring& path);
std::wstring RelocatedPath(const std::wstring& path, const std::wstring& oldFolder, const std::wstring& newFolder);
bool IsLocalSyntax(const std::wstring& path);
bool IsLocalTreeLocation(const std::wstring& path);
bool IsPlaceholder(DWORD attributes, DWORD reparseTag);

struct Request
{
    std::uint64_t Pair = 0, Lifetime = 0, Generation = 0, Branch = 0;
    std::wstring Path;
    bool Files = false;
    bool Recovery = false;
    bool IncludeDirectories = false;
    bool ValidateOnly = false;
};

enum class ChildNameCasePolicy { Unknown, Insensitive, Sensitive };

enum class SortKey { Name, Modified };
struct SortOrder
{
    SortKey Key = SortKey::Name;
    bool Descending = false;
    bool operator==(const SortOrder& other) const { return Key == other.Key && Descending == other.Descending; }
    bool operator!=(const SortOrder& other) const { return !(*this == other); }
};

struct Listing
{
    Request Identity;
    std::vector<FileEnumEntry> Entries;
    DWORD Error = ERROR_SUCCESS;
    bool Cancelled = false;
    bool BackingUnavailable = false;
    ChildNameCasePolicy ChildrenCasePolicy = ChildNameCasePolicy::Unknown;
};

enum class LoadState { Dormant, Settling, Loading, Ready, Failed, Stopped };

class FollowController
{
public:
    FollowController(std::uint64_t pair, std::uint64_t lifetime) : Pair(pair), Lifetime(lifetime) {}
    void Select(std::wstring path, std::uint64_t now, bool immediate = false, bool recovery = false);
    void SetVisible(bool visible) { Visible = visible; }
    std::optional<Request> Due(std::uint64_t now) const;
    bool Started(const Request& request);
    bool Accepts(const Listing& result) const;
    bool Complete(const Listing& result);
    void Stop();
    LoadState State() const { return Phase; }
    const std::wstring& Desired() const { return Wanted; }
    const std::wstring& Accepted() const { return Readable; }
    std::uint64_t Generation() const { return Version; }
    bool IsRecovering() const { return Recovery; }

private:
    std::uint64_t Pair, Lifetime, Version = 0, Deadline = 0;
    std::wstring Wanted, Readable;
    bool Visible = false;
    bool Recovery = false;
    LoadState Phase = LoadState::Dormant;
};

struct Node
{
    std::uint64_t Id = 0, ParentId = 0, Generation = 0, RequestPair = 0, RequestLifetime = 0;
    std::wstring Path;
    std::vector<std::uint64_t> Children;
    DWORD Attributes = FILE_ATTRIBUTE_DIRECTORY, ReparseTag = 0, Error = ERROR_SUCCESS;
    bool Expanded = false, Loaded = false, Dirty = false;
    bool ProvisionalName = true;
    FILETIME LastWrite{};
    bool LastWriteKnown = false;
    ChildNameCasePolicy ChildrenCasePolicy = ChildNameCasePolicy::Unknown;
};

inline bool AcceptsDrop(const Node& node)
{
    return !node.Error && (!(node.Attributes & FILE_ATTRIBUTE_REPARSE_POINT) || IsPlaceholder(node.Attributes, node.ReparseTag) || node.Loaded);
}

class FolderTreeModel
{
public:
    std::uint64_t Reveal(const std::wstring& path);
    Node* Find(std::uint64_t id);
    const Node* Find(std::uint64_t id) const;
    std::uint64_t FindPath(const std::wstring& path) const;
    Request Prepare(std::uint64_t id, std::uint64_t pair, std::uint64_t lifetime) const;
    bool Started(const Request& request) noexcept;
    std::vector<std::uint64_t> BranchDemand() const;
    bool Complete(const Listing& result, bool hideHidden,
        const std::function<int(const wchar_t*, const wchar_t*)>& compare = {});
    void SetSort(SortOrder order, const std::function<int(const wchar_t*, const wchar_t*)>& compare = {});
    SortOrder Sorting() const { return Order; }
    void DirtyAll();
    void Clear();
    std::uint64_t RootId() const { return RootNode; }
    const std::wstring& Selected() const { return Selection; }
    std::vector<std::uint64_t> DisplayedNodes() const;
    std::vector<std::wstring> ExpandedPaths() const;
    void RestoreExpansion(const std::vector<std::wstring>& paths);

private:
    std::map<std::uint64_t, Node> Nodes;
    std::wstring Selection;
    std::uint64_t NextId = 1, RootNode = 0;
    SortOrder Order;
    std::function<int(const wchar_t*, const wchar_t*)> NameCompare;
    void SortChildren(std::vector<std::uint64_t>& children, SortOrder order,
        const std::function<int(const wchar_t*, const wchar_t*)>& compare) const;
    std::uint64_t Add(std::wstring path, std::uint64_t parent, bool sort = true);
    void RemoveSubtree(std::uint64_t id);
    std::uint64_t FindChild(std::uint64_t parent, const std::wstring& name) const;
    void Rebase(std::uint64_t id, const std::wstring& path);
    void MergeAlias(std::uint64_t target, std::uint64_t alias,
        const std::function<int(const wchar_t*, const wchar_t*)>& compare);
    bool CompleteInPlace(const Listing& result, bool hideHidden,
        const std::function<int(const wchar_t*, const wchar_t*)>& compare);
};

}
