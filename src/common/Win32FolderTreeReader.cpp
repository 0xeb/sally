// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "FolderTreeService.h"
#include "IPathService.h"
#include "text/CaseFolding.h"
#include <utility>
#include <winioctl.h>
#include <set>
#include <algorithm>

namespace sally::tree
{
namespace
{
struct Handle
{
    HANDLE Value = INVALID_HANDLE_VALUE;
    ~Handle() { if (Value != INVALID_HANDLE_VALUE) CloseHandle(Value); }
};

DWORD ResolvedDirectory(IPathService& paths, const std::wstring& path, std::wstring& resolved,
    BY_HANDLE_FILE_INFORMATION* identity = nullptr, ChildNameCasePolicy* casePolicy = nullptr, bool validateOnly = false)
{
    std::wstring ioPath;
    const auto prepared = paths.PrepareForIo(path.c_str(), ioPath);
    if (!prepared.success) return prepared.errorCode;
    Handle handle;
    handle.Value = CreateFileW(ioPath.c_str(), FILE_READ_ATTRIBUTES | (validateOnly ? FILE_LIST_DIRECTORY : 0),
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (handle.Value == INVALID_HANDLE_VALUE) return GetLastError();
    if (identity && !GetFileInformationByHandle(handle.Value, identity)) return GetLastError();
    if (casePolicy)
    {
        *casePolicy = ChildNameCasePolicy::Unknown;
        FILE_CASE_SENSITIVE_INFO info{};
        if (GetFileInformationByHandleEx(handle.Value, static_cast<FILE_INFO_BY_HANDLE_CLASS>(23), &info, sizeof(info)))
            *casePolicy = (info.Flags & FILE_CS_FLAG_CASE_SENSITIVE_DIR) ? ChildNameCasePolicy::Sensitive : ChildNameCasePolicy::Insensitive;
        else
        {
            const auto error = GetLastError();
            if (error == ERROR_INVALID_PARAMETER || error == ERROR_NOT_SUPPORTED || error == ERROR_INVALID_FUNCTION)
            {
                DWORD flags = 0;
                if (GetVolumeInformationByHandleW(handle.Value, nullptr, 0, nullptr, nullptr, &flags, nullptr, 0) &&
                    !(flags & FILE_CASE_SENSITIVE_SEARCH)) *casePolicy = ChildNameCasePolicy::Insensitive;
            }
        }
    }
    DWORD needed = GetFinalPathNameByHandleW(handle.Value, nullptr, 0, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (!needed) return GetLastError();
    for (;;)
    {
        resolved.resize(needed);
        const DWORD copied = GetFinalPathNameByHandleW(handle.Value, resolved.data(), needed, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
        if (!copied) return GetLastError();
        if (copied < needed) { resolved.resize(copied); break; }
        needed = copied + 1;
    }
    if (_wcsnicmp(resolved.c_str(), L"\\\\?\\UNC\\", 8) == 0) resolved = L"\\\\" + resolved.substr(8);
    else if (resolved.compare(0, 4, L"\\\\?\\") == 0) resolved.erase(0, 4);
    return ERROR_SUCCESS;
}

bool IsUnavailable(DWORD error)
{
    switch (error)
    {
    case ERROR_NOT_READY: case ERROR_DEVICE_NOT_CONNECTED: case ERROR_NO_MEDIA_IN_DRIVE:
    case ERROR_BAD_NETPATH: case ERROR_NETNAME_DELETED: case ERROR_BAD_NET_NAME: case ERROR_UNEXP_NET_ERR:
    case ERROR_NETWORK_UNREACHABLE: case ERROR_HOST_UNREACHABLE: case ERROR_SEM_TIMEOUT: case ERROR_NO_NET_OR_BAD_PATH:
    case ERROR_NETWORK_BUSY: case ERROR_REM_NOT_LIST: case ERROR_BAD_NET_RESP: case ERROR_CONNECTION_REFUSED:
        return true;
    default:
        return false;
    }
}

bool IsVolumeGuidPath(const std::wstring& path)
{
    return _wcsnicmp(path.c_str(), L"\\\\?\\Volume{", 11) == 0;
}

std::wstring TargetRoot(const std::wstring& path)
{
    if (IsLocalSyntax(path)) return Root(path);
    if (IsVolumeGuidPath(path))
    {
        const auto end = path.find(L"}\\");
        if (end != std::wstring::npos) return path.substr(0, end + 2);
    }
    return {};
}

std::wstring NormalizeTarget(std::wstring path)
{
    std::replace(path.begin(), path.end(), L'/', L'\\');
    if (path.compare(0, 4, L"\\??\\") == 0) path = L"\\\\?\\" + path.substr(4);
    if (_wcsnicmp(path.c_str(), L"\\\\?\\UNC\\", 8) == 0) path = L"\\\\" + path.substr(8);
    if (path.size() >= 7 && path.compare(0, 4, L"\\\\?\\") == 0 && path[5] == L':') path.erase(0, 4);
    if (IsLocalSyntax(path)) return Normalize(path);
    const auto root = TargetRoot(path);
    if (root.empty()) return {};
    std::vector<std::wstring> parts;
    for (size_t at = root.size(); at < path.size();)
    {
        const auto end = path.find(L'\\', at);
        const auto part = path.substr(at, end == std::wstring::npos ? path.size() - at : end - at);
        if (part == L"..") { if (!parts.empty()) parts.pop_back(); }
        else if (!part.empty() && part != L".") parts.push_back(part);
        if (end == std::wstring::npos) break;
        at = end + 1;
    }
    auto result = root;
    for (const auto& part : parts) { if (result.back() != L'\\') result += L'\\'; result += part; }
    return result;
}

DWORD ReparseTarget(HANDLE handle, std::wstring& target, bool& relative)
{
    std::vector<BYTE> bytes(MAXIMUM_REPARSE_DATA_BUFFER_SIZE);
    DWORD returned = 0;
    if (!DeviceIoControl(handle, FSCTL_GET_REPARSE_POINT, nullptr, 0, bytes.data(), static_cast<DWORD>(bytes.size()), &returned, nullptr))
        return GetLastError();
    if (returned < 8) return ERROR_INVALID_REPARSE_DATA;
    DWORD tag = 0; memcpy(&tag, bytes.data(), sizeof(tag));
    if (tag != IO_REPARSE_TAG_MOUNT_POINT && tag != IO_REPARSE_TAG_SYMLINK) return ERROR_SUCCESS;
    const size_t prefix = tag == IO_REPARSE_TAG_MOUNT_POINT ? 16 : 20;
    if (returned < prefix) return ERROR_INVALID_REPARSE_DATA;
    const auto* words = reinterpret_cast<const WORD*>(bytes.data());
    const size_t at = prefix + words[4], count = words[5];
    if (at > returned || count > returned - at || count % sizeof(wchar_t)) return ERROR_INVALID_REPARSE_DATA;
    target.assign(reinterpret_cast<const wchar_t*>(bytes.data() + at), count / sizeof(wchar_t));
    DWORD flags = 0;
    if (tag == IO_REPARSE_TAG_SYMLINK) memcpy(&flags, bytes.data() + 16, sizeof(flags));
    relative = (flags & 1) != 0;
    return ERROR_SUCCESS;
}

DWORD ValidateTargets(IPathService& paths, const std::wstring& input, const std::atomic<bool>& cancelled,
    bool& unavailable, std::set<std::wstring>& visiting)
{
    const auto path = NormalizeTarget(input), root = TargetRoot(path);
    if (root.empty()) return ERROR_NOT_SUPPORTED;
    const auto kind = GetDriveTypeW(root.c_str());
    if (kind == DRIVE_NO_ROOT_DIR) { unavailable = true; return ERROR_PATH_NOT_FOUND; }
    if (!visiting.insert(path).second || visiting.size() > 64) return ERROR_CIRCULAR_DEPENDENCY;
    struct Visit { std::set<std::wstring>& Set; const std::wstring& Path; ~Visit() { Set.erase(Path); } } visit{visiting, path};
    for (size_t end = root.size();;)
    {
        if (cancelled.load()) return ERROR_CANCELLED;
        const auto candidate = path.substr(0, end);
        std::wstring io;
        if (IsVolumeGuidPath(root)) io = candidate;
        else
        {
            const auto prepared = paths.PrepareForIo(candidate.c_str(), io);
            if (!prepared.success) return prepared.errorCode;
        }
        Handle handle;
        handle.Value = CreateFileW(io.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (handle.Value == INVALID_HANDLE_VALUE)
        {
            const auto error = GetLastError();
            unavailable = unavailable || IsUnavailable(error) ||
                (end == root.size() && (error == ERROR_PATH_NOT_FOUND || error == ERROR_FILE_NOT_FOUND));
            return error;
        }
        BY_HANDLE_FILE_INFORMATION info{};
        if (!GetFileInformationByHandle(handle.Value, &info)) return GetLastError();
        if (!(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return ERROR_DIRECTORY;
        if (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)
        {
            std::wstring target; bool relative = false;
            const auto read = ReparseTarget(handle.Value, target, relative);
            if (read != ERROR_SUCCESS) return read;
            if (!target.empty())
            {
                if (relative)
                {
                    const auto slash = candidate.find_last_of(L'\\');
                    target = candidate.substr(0, slash + 1) + target;
                }
                const auto checked = ValidateTargets(paths, target, cancelled, unavailable, visiting);
                if (checked != ERROR_SUCCESS) return checked;
            }
        }
        if (end == path.size()) break;
        const auto next = path.find(L'\\', end == root.size() ? end : end + 1);
        end = next == std::wstring::npos ? path.size() : next;
    }
    return ERROR_SUCCESS;
}

class Win32TreeReader final : public DirectoryReader
{
    IFileEnumerator& Enumerator;
    IPathService& Paths;
    bool LocalOnly;
public:
    Win32TreeReader(IFileEnumerator& enumerator, IPathService& paths, bool localOnly = true) : Enumerator(enumerator), Paths(paths), LocalOnly(localOnly) {}
    Listing Read(const Request& request, const std::atomic<bool>& cancelled) override
    {
        Listing result;
        result.Identity = request;
        if (cancelled.load()) { result.Cancelled = true; return result; }
        if (LocalOnly && !IsLocalTreeLocation(request.Path)) { result.Error = ERROR_NOT_SUPPORTED; return result; }
        std::set<std::wstring> visiting;
        result.Error = LocalOnly ? ValidateTargets(Paths, request.Path, cancelled, result.BackingUnavailable, visiting) : ERROR_SUCCESS;
        if (result.Error != ERROR_SUCCESS) { result.Cancelled = result.Error == ERROR_CANCELLED; return result; }
        std::wstring resolved;
        BY_HANDLE_FILE_INFORMATION target{};
        result.Error = ResolvedDirectory(Paths, request.Path, resolved, &target, &result.ChildrenCasePolicy, request.ValidateOnly);
        if (result.Error != ERROR_SUCCESS)
        {
            result.BackingUnavailable = IsUnavailable(result.Error);
            return result;
        }
        if (LocalOnly && !IsLocalTreeLocation(resolved)) { result.Error = ERROR_NOT_SUPPORTED; return result; }
        const bool indexed = target.nFileIndexHigh != 0 || target.nFileIndexLow != 0;
        const auto self = Normalize(request.Path);
        for (auto parent = LocalOnly && indexed ? Parent(request.Path) : std::wstring(); !parent.empty() && parent != self; parent = Parent(parent))
        {
            if (cancelled.load()) { result.Cancelled = true; return result; }
            std::wstring ancestor;
            BY_HANDLE_FILE_INFORMATION identity{};
            if (ResolvedDirectory(Paths, parent, ancestor, &identity) == ERROR_SUCCESS &&
                identity.dwVolumeSerialNumber == target.dwVolumeSerialNumber &&
                identity.nFileIndexHigh == target.nFileIndexHigh && identity.nFileIndexLow == target.nFileIndexLow)
            { result.Error = ERROR_CIRCULAR_DEPENDENCY; return result; }
            if (parent == Parent(parent)) break;
        }
        if (request.ValidateOnly) return result;
        struct Enumeration
        {
            IFileEnumerator& Reader;
            HENUM Value;
            ~Enumeration() { if (Value != INVALID_HENUM) Reader.EndEnum(Value); }
        } scan{Enumerator, Enumerator.StartEnum(request.Path.c_str())};
        if (scan.Value == INVALID_HENUM)
        {
            result.Error = GetLastError();
            if (result.Error == ERROR_FILE_NOT_FOUND || result.Error == ERROR_NO_MORE_FILES) result.Error = ERROR_SUCCESS;
            return result;
        }
        for (;;)
        {
            if (cancelled.load()) { result.Cancelled = true; result.Entries.clear(); break; }
            FileEnumEntry entry{};
            const auto next = Enumerator.NextFile(scan.Value, entry);
            if (next.noMoreFiles) break;
            if (!next.success) { result.Error = next.errorCode; result.Entries.clear(); break; }
            if (entry.name.empty() || entry.name == L"." || entry.name == L"..") continue;
            if (!request.Files || request.IncludeDirectories || !entry.IsDirectory()) result.Entries.push_back(std::move(entry));
        }
        return result;
    }
};
}

bool IsLocalTreeLocation(const std::wstring& path)
{
    return !Root(path).empty();
}

std::shared_ptr<DirectoryReader> MakeWin32TreeReader()
{
    if (!gPathService) gPathService = GetWin32PathService();
    return std::make_shared<Win32TreeReader>(gFileEnumerator ? *gFileEnumerator : *GetWin32FileEnumerator(), *gPathService);
}

std::shared_ptr<DirectoryReader> MakeWin32PanelReader()
{
    if (!gPathService) gPathService = GetWin32PathService();
    return std::make_shared<Win32TreeReader>(gFileEnumerator ? *gFileEnumerator : *GetWin32FileEnumerator(), *gPathService, false);
}

}
