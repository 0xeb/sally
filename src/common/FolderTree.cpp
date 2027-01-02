// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "FolderTree.h"
#include "PathModel.h"
#include "SalText.h"
#include "text/CaseFolding.h"
#include <algorithm>
#include <utility>
#include <limits>

namespace sally::tree
{
namespace
{
constexpr auto Flavor = NativePathFlavor();
constexpr auto Separator = PathSeparator(Flavor);

bool SameInsensitiveName(const std::wstring& left, const std::wstring& right)
{
    if (left.size() > static_cast<std::size_t>((std::numeric_limits<int>::max)()) || right.size() > static_cast<std::size_t>((std::numeric_limits<int>::max)())) return left == right;
    return SalCompareStringOrdinal(left.data(), static_cast<int>(left.size()), right.data(), static_cast<int>(right.size()), TRUE) == CSTR_EQUAL;
}

bool SameRoot(const std::wstring& left, const std::wstring& right)
{
    if constexpr (Flavor == PathFlavor::Posix) return left == right;
    return left.size() == right.size() && SameInsensitiveName(left, right);
}

bool IsShareSyntax(const std::wstring& path)
{
    if (path.size() < 5 || path[0] != L'\\' || path[1] != L'\\') return false;
    const auto serverEnd = path.find(L'\\', 2);
    if (serverEnd == std::wstring::npos || serverEnd == 2) return false;
    const auto server = path.substr(2, serverEnd - 2);
    if (server == L"?" || server == L".") return false;
    const auto shareEnd = path.find(L'\\', serverEnd + 1);
    const auto share = path.substr(serverEnd + 1, (shareEnd == std::wstring::npos ? path.size() : shareEnd) - serverEnd - 1);
    return !share.empty() && share != L"." && share != L"..";
}
}

bool IsLocalSyntax(const std::wstring& path)
{
    if constexpr (Flavor == PathFlavor::Posix)
        return PathIsAbsolute(Flavor, path);
    return (path.size() >= 3 && ((path[0] >= L'A' && path[0] <= L'Z') || (path[0] >= L'a' && path[0] <= L'z')) &&
        path[1] == L':' && path[2] == L'\\') || IsShareSyntax(path);
}

std::wstring Normalize(const std::wstring& path)
{
    std::wstring input = path;
    if constexpr (Flavor == PathFlavor::Windows)
        std::replace(input.begin(), input.end(), L'/', Separator);
    if (!IsLocalSyntax(input)) return {};
    if constexpr (Flavor == PathFlavor::Windows)
        if (input[0] >= L'a' && input[0] <= L'z') input[0] -= L'a' - L'A';
    const auto rootLength = PathRootLength(Flavor, input);
    std::vector<std::wstring> parts;
    for (std::size_t at = rootLength; at < input.size();)
    {
        const auto end = input.find(Separator, at);
        const auto part = input.substr(at, end == std::wstring::npos ? input.size() - at : end - at);
        if (part == L"..") { if (!parts.empty()) parts.pop_back(); }
        else if (!part.empty() && part != L".") parts.push_back(part);
        if (end == std::wstring::npos) break;
        at = end + 1;
    }
    std::wstring output = input.substr(0, rootLength);
    if (output.back() != Separator) output += Separator;
    for (const auto& part : parts)
    {
        if (output.back() != Separator) output += Separator;
        output += part;
    }
    return output;
}

std::wstring Root(const std::wstring& path)
{
    const auto normalized = Normalize(path);
    return normalized.substr(0, PathRootLength(Flavor, normalized));
}

std::wstring Parent(const std::wstring& path)
{
    const auto normalized = Normalize(path);
    const auto parent = PathParent(Flavor, normalized);
    return parent ? Normalize(*parent) : normalized;
}

std::wstring Join(const std::wstring& parent, const std::wstring& name)
{
    return Normalize(PathJoin(Flavor, parent, name));
}

FolderSubject DescribeFolderSubject(const std::wstring& path)
{
    const auto parent = Parent(path);
    const bool root = parent.empty() || parent == Normalize(path);
    return {path, root ? path : parent, root ? std::wstring() : PathLeaf(Flavor, path), root};
}

std::wstring RelocatedPath(const std::wstring& path, const std::wstring& oldFolder, const std::wstring& newFolder)
{
    if (!oldFolder.empty() && !newFolder.empty() && path.compare(0, oldFolder.size(), oldFolder) == 0 &&
        (path.size() == oldFolder.size() || path[oldFolder.size()] == Separator))
        return newFolder + path.substr(oldFolder.size());
    return path;
}

bool IsPlaceholder(DWORD attributes, DWORD tag)
{
    return (attributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
        (tag == 0x80000015UL || (tag & ~0x0000f000UL) == 0x9000001aUL);
}

void FollowController::Select(std::wstring path, std::uint64_t now, bool immediate, bool recovery)
{
    Wanted = Normalize(path);
    Recovery = recovery;
    ++Version;
    Deadline = now + (immediate ? 0 : 150);
    Phase = LoadState::Settling;
}

std::optional<Request> FollowController::Due(std::uint64_t now) const
{
    if (!Visible || Phase != LoadState::Settling || now < Deadline) return std::nullopt;
    return Request{Pair, Lifetime, Version, 0, Wanted, true, Recovery};
}

bool FollowController::Started(const Request& request)
{
    if (Phase != LoadState::Settling || request.Pair != Pair || request.Lifetime != Lifetime ||
        request.Generation != Version || request.Path != Wanted || !request.Files || request.Recovery != Recovery) return false;
    Phase = LoadState::Loading;
    return true;
}

bool FollowController::Accepts(const Listing& result) const
{
    const auto& request = result.Identity;
    return Phase == LoadState::Loading && !result.Cancelled && request.Files &&
        request.Pair == Pair && request.Lifetime == Lifetime && request.Generation == Version && request.Path == Wanted && request.Recovery == Recovery;
}

bool FollowController::Complete(const Listing& result)
{
    if (!Accepts(result)) return false;
    Phase = result.Error == ERROR_SUCCESS ? LoadState::Ready : LoadState::Failed;
    if (result.Error == ERROR_SUCCESS) { Readable = result.Identity.Path; Recovery = false; }
    return true;
}

void FollowController::Stop()
{
    ++Version;
    Recovery = false;
    Phase = LoadState::Stopped;
}

std::uint64_t FolderTreeModel::Add(std::wstring path, std::uint64_t parent, bool sort)
{
    const auto id = NextId++;
    Node node;
    node.Id = id;
    node.ParentId = parent;
    node.Path = std::move(path);
    Nodes.emplace(id, std::move(node));
    if (auto* p = Find(parent))
    {
        p->Children.push_back(id);
        if (sort) SortChildren(p->Children, Order, NameCompare);
    }
    return id;
}

Node* FolderTreeModel::Find(std::uint64_t id)
{
    const auto found = Nodes.find(id);
    return found == Nodes.end() ? nullptr : &found->second;
}

const Node* FolderTreeModel::Find(std::uint64_t id) const
{
    const auto found = Nodes.find(id);
    return found == Nodes.end() ? nullptr : &found->second;
}

std::uint64_t FolderTreeModel::FindPath(const std::wstring& path) const
{
    const auto normalized = Normalize(path);
    const auto* root = Find(RootNode);
    if (!root || !SameRoot(Root(normalized), root->Path)) return 0;
    auto id = RootNode;
    for (size_t at = root->Path.size(); at < normalized.size();)
    {
        const auto end = normalized.find(Separator, at);
        id = FindChild(id, normalized.substr(at, end == std::wstring::npos ? end : end - at));
        if (!id) return 0;
        if (end == std::wstring::npos) break;
        at = end + 1;
    }
    return id;
}

std::uint64_t FolderTreeModel::FindChild(std::uint64_t parent, const std::wstring& name) const
{
    const auto* node = Find(parent);
    if (!node) return 0;
    std::uint64_t folded = 0;
    bool ambiguous = false;
    for (const auto id : node->Children)
    {
        const auto* child = Find(id);
        if (!child) continue;
        const auto actual = PathLeaf(Flavor, child->Path);
        if (actual == name) return id;
        if (node->ChildrenCasePolicy == ChildNameCasePolicy::Insensitive &&
            SameInsensitiveName(actual, name))
        {
            ambiguous |= folded != 0;
            folded = id;
        }
    }
    return ambiguous ? 0 : folded;
}

std::uint64_t FolderTreeModel::Reveal(const std::wstring& input)
{
    const auto path = Normalize(input);
    const auto root = Root(path);
    if (root.empty()) return 0;
    if (!Find(RootNode) || !SameRoot(Find(RootNode)->Path, root)) { Clear(); RootNode = Add(root, 0); }
    std::vector<std::wstring> chain;
    for (auto part = path; part != root; part = Parent(part)) chain.push_back(part);
    std::reverse(chain.begin(), chain.end());
    auto id = RootNode;
    for (const auto& part : chain)
    {
        Find(id)->Expanded = true;
        const auto name = PathLeaf(Flavor, part);
        const auto existing = FindChild(id, name);
        id = existing ? existing : Add(Join(Find(id)->Path, name), id);
    }
    Selection = Find(id)->Path;
    return id;
}

Request FolderTreeModel::Prepare(std::uint64_t id, std::uint64_t pair, std::uint64_t lifetime) const
{
    const auto* node = Find(id);
    if (!node) return {};
    return {pair, lifetime, node->Generation + 1, id, node->Path, false};
}

bool FolderTreeModel::Started(const Request& request) noexcept
{
    auto* node = Find(request.Branch);
    if (!node || request.Files || node->Path != request.Path || request.Generation != node->Generation + 1) return false;
    node->Generation = request.Generation;
    node->RequestPair = request.Pair;
    node->RequestLifetime = request.Lifetime;
    node->Dirty = false;
    return true;
}

std::vector<std::uint64_t> FolderTreeModel::BranchDemand() const
{
    std::vector<std::uint64_t> demand;
    const auto visit = [&](const auto& self, std::uint64_t id) -> void {
        const auto* node = Find(id);
        if (!node || !node->Expanded) return;
        if (node->Dirty || (!node->Loaded && node->Error == ERROR_SUCCESS)) demand.push_back(id);
        for (auto child : node->Children) self(self, child);
    };
    visit(visit, RootNode);
    return demand;
}

void FolderTreeModel::RemoveSubtree(std::uint64_t id)
{
    const auto* node = Find(id);
    if (!node) return;
    const auto children = node->Children;
    for (const auto child : children) RemoveSubtree(child);
    Nodes.erase(id);
}

bool FolderTreeModel::Complete(const Listing& result, bool hideHidden,
    const std::function<int(const wchar_t*, const wchar_t*)>& compare)
{
    FolderTreeModel staged(*this);
    if (!staged.CompleteInPlace(result, hideHidden, compare)) return false;
    Nodes.swap(staged.Nodes);
    Selection.swap(staged.Selection);
    NextId = staged.NextId;
    RootNode = staged.RootNode;
    return true;
}

void FolderTreeModel::Rebase(std::uint64_t id, const std::wstring& path)
{
    auto* node = Find(id);
    const auto old = node->Path;
    if (old == path) return;
    if (Selection == old || Selection.compare(0, old.size() + 1, old + Separator) == 0)
        Selection = path + Selection.substr(old.size());
    node->Path = path;
    ++node->Generation;
    node->Dirty = true;
    const auto children = node->Children;
    for (const auto child : children)
    {
        const auto childPath = Find(child)->Path;
        Rebase(child, path + childPath.substr(old.size()));
    }
}

void FolderTreeModel::MergeAlias(std::uint64_t target, std::uint64_t alias,
    const std::function<int(const wchar_t*, const wchar_t*)>& compare)
{
    auto* into = Find(target);
    auto* from = Find(alias);
    Rebase(alias, into->Path);
    into->Expanded |= from->Expanded;
    if (!into->LastWriteKnown && from->LastWriteKnown)
    {
        into->LastWrite = from->LastWrite;
        into->LastWriteKnown = true;
    }
    if (into->ChildrenCasePolicy == ChildNameCasePolicy::Unknown) into->ChildrenCasePolicy = from->ChildrenCasePolicy;
    const auto children = from->Children;
    for (auto child : children)
    {
        const auto childPath = Find(child)->Path;
        const auto match = FindChild(target, PathLeaf(Flavor, childPath));
        if (match) MergeAlias(match, child, compare);
        else
        {
            Find(child)->ParentId = target;
            into->Children.push_back(child);
        }
    }
    Nodes.erase(alias);
    SortChildren(into->Children, Order, compare);
}

bool FolderTreeModel::CompleteInPlace(const Listing& result, bool hideHidden,
    const std::function<int(const wchar_t*, const wchar_t*)>& compare)
{
    auto* node = Find(result.Identity.Branch);
    if (!node || result.Cancelled || result.Identity.Files || node->Generation != result.Identity.Generation ||
        node->RequestPair != result.Identity.Pair || node->RequestLifetime != result.Identity.Lifetime || node->Path != result.Identity.Path) return false;
    node->Error = result.Error;
    if (result.Error != ERROR_SUCCESS) { node->Loaded = false; return true; }
    node->ChildrenCasePolicy = result.ChildrenCasePolicy;
    const auto selectedChild = [&](const std::wstring& name) {
        if (Selection.size() <= node->Path.size()) return false;
        if (node->Path.back() != Separator && Selection[node->Path.size()] != Separator) return false;
        const auto at = node->Path.size() + (node->Path.back() == Separator ? 0 : 1);
        const auto end = Selection.find(Separator, at);
        const auto selectedName = Selection.substr(at, end == std::wstring::npos ? end : end - at);
        if (Selection.compare(0, node->Path.size(), node->Path) != 0) return false;
        if (selectedName == name) return true;
        return node->ChildrenCasePolicy == ChildNameCasePolicy::Insensitive &&
            SameInsensitiveName(selectedName, name);
    };
    std::vector<FileEnumEntry> directories;
    for (const auto& entry : result.Entries)
        if (entry.IsDirectory() && entry.name != L"." && entry.name != L".." &&
            (!hideHidden || !(entry.attributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) || IsPlaceholder(entry.attributes, entry.reparseTag) ||
                selectedChild(entry.name)))
            directories.push_back(entry);
    const auto oldChildren = node->Children;
    std::vector<std::uint64_t> children;
    for (const auto& entry : directories)
    {
        const auto path = Join(node->Path, entry.name);
        std::uint64_t id = 0;
        for (const auto old : oldChildren)
            if (const auto* child = Find(old); child && child->Path == path) { id = old; break; }
        if (node->ChildrenCasePolicy == ChildNameCasePolicy::Insensitive)
        {
            const auto count = std::count_if(directories.begin(), directories.end(), [&](const auto& e) {
                return SameInsensitiveName(e.name, entry.name);
            });
            if (count == 1)
                for (const auto old : oldChildren)
                {
                    const auto* child = Find(old);
                    if (!child || old == id) continue;
                    const auto name = PathLeaf(Flavor, child->Path);
                    const bool reserved = std::any_of(directories.begin(), directories.end(), [&](const auto& e) { return e.name == name; });
                    if (!reserved && SameInsensitiveName(name, entry.name))
                    {
                        if (id) MergeAlias(id, old, compare ? compare : NameCompare);
                        else { id = old; Rebase(id, path); }
                    }
                }
        }
        if (!id) id = Add(path, node->Id, false);
        auto* child = Find(id);
        child->ProvisionalName = false;
        child->Attributes = entry.attributes;
        child->ReparseTag = entry.reparseTag;
        child->LastWrite.dwLowDateTime = static_cast<DWORD>(entry.lastWriteTime);
        child->LastWrite.dwHighDateTime = static_cast<DWORD>(entry.lastWriteTime >> 32);
        child->LastWriteKnown = true;
        children.push_back(id);
    }
    for (const auto old : oldChildren)
        if (std::find(children.begin(), children.end(), old) == children.end())
        {
            const auto* child = Find(old);
            if (child && (Selection == child->Path || Selection.compare(0, child->Path.size() + 1, child->Path + Separator) == 0)) children.push_back(old);
            else RemoveSubtree(old);
        }
    SortChildren(children, Order, compare ? compare : NameCompare);
    node->Children = std::move(children);
    node->Loaded = true;
    return true;
}

void FolderTreeModel::SortChildren(std::vector<std::uint64_t>& children, SortOrder order,
    const std::function<int(const wchar_t*, const wchar_t*)>& compare) const
{
    std::sort(children.begin(), children.end(), [&](auto first, auto second) {
        const auto* a = Find(first); const auto* b = Find(second);
        if (!a || !b) return first < second;
        if (order.Key == SortKey::Modified)
        {
            if (a->LastWriteKnown != b->LastWriteKnown) return a->LastWriteKnown;
            if (a->LastWriteKnown)
            {
                const auto left = (static_cast<std::uint64_t>(a->LastWrite.dwHighDateTime) << 32) | a->LastWrite.dwLowDateTime;
                const auto right = (static_cast<std::uint64_t>(b->LastWrite.dwHighDateTime) << 32) | b->LastWrite.dwLowDateTime;
                if (left != right) return order.Descending ? left > right : left < right;
            }
        }
        const auto* leftName = a->Path.c_str() + (a->Path.find_last_of(Separator) + 1);
        const auto* rightName = b->Path.c_str() + (b->Path.find_last_of(Separator) + 1);
        auto result = compare ? compare(leftName, rightName) : sally::text::CompareFolded(leftName, rightName);
        if (!result) result = wcscmp(leftName, rightName);
        if (!result) return first < second;
        return order.Key == SortKey::Name && order.Descending ? result > 0 : result < 0;
    });
}

void FolderTreeModel::SetSort(SortOrder order, const std::function<int(const wchar_t*, const wchar_t*)>& compare)
{
    auto preparedCompare = compare;
    std::vector<std::pair<std::uint64_t, std::vector<std::uint64_t>>> prepared;
    prepared.reserve(Nodes.size());
    for (const auto& item : Nodes)
        if (item.second.Children.size() > 1)
        {
            auto children = item.second.Children;
            SortChildren(children, order, preparedCompare);
            prepared.emplace_back(item.first, std::move(children));
        }
    for (auto& item : prepared) Nodes.at(item.first).Children.swap(item.second);
    NameCompare.swap(preparedCompare);
    Order = order;
}

void FolderTreeModel::DirtyAll()
{
    for (auto& item : Nodes) { item.second.Dirty = true; ++item.second.Generation; }
}

void FolderTreeModel::Clear()
{
    Nodes.clear();
    Selection.clear();
    RootNode = 0;
}

std::vector<std::uint64_t> FolderTreeModel::DisplayedNodes() const
{
    std::vector<std::uint64_t> displayed;
    std::vector<std::uint64_t> pending;
    if (RootNode)
        pending.push_back(RootNode);
    while (!pending.empty())
    {
        const auto id = pending.back();
        pending.pop_back();
        const auto* node = Find(id);
        if (!node)
            continue;
        displayed.push_back(id);
        if (node->Expanded)
            pending.insert(pending.end(), node->Children.rbegin(), node->Children.rend());
    }
    return displayed;
}

std::vector<std::wstring> FolderTreeModel::ExpandedPaths() const
{
    std::vector<std::wstring> paths;
    for (const auto& item : Nodes) if (item.second.Expanded) paths.push_back(item.second.Path);
    return paths;
}

void FolderTreeModel::RestoreExpansion(const std::vector<std::wstring>& paths)
{
    const auto selected = Selection;
    for (const auto& path : paths)
        if (SameRoot(Root(path), Root(selected))) { const auto id = Reveal(path); if (auto* node = Find(id)) node->Expanded = true; }
    if (!selected.empty()) Reveal(selected);
}

}
