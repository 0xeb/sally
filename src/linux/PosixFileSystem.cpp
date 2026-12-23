// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "../common/IFileSystem.h"
#include "PosixFileServices.h"
#include "PosixHandle.h"
#include "PosixPath.h"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <cwchar>
#include <dirent.h>
#include <fcntl.h>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <sys/mman.h>
#include <sys/stat.h>
#ifdef __APPLE__
#include <sys/mount.h>
#else
#include <sys/statfs.h>
#endif
#include <sys/statvfs.h>
#include <unistd.h>

#ifdef __APPLE__
#define st_atim st_atimespec
#define st_mtim st_mtimespec
#define AT_EMPTY_PATH 0
#endif
#include <unordered_set>

namespace
{
const DWORD kFileReadData = 0x0001, kFileWriteData = 0x0002, kFileAppendData = 0x0004;
const DWORD kGenericAll = 0x10000000, kMaximumAllowed = 0x02000000;
const DWORD kFlagDeleteOnClose = 0x04000000;
const DWORD kReparseTagSymlink = 0xA000000C;
const DWORD kErrorNegativeSeek = 131, kErrorInvalidAddress = 487, kErrorFileInvalid = 1006, kErrorNotAReparsePoint = 4390;
const DWORD kCaseSensitiveSearch = 0x1, kCasePreservedNames = 0x2, kUnicodeOnDisk = 0x4;

enum class HandleKind
{
    Find,
    Mapping,
};

struct PosixHandle
{
    HandleKind Kind;
    int Fd = -1;
    std::string Path;
    DIR* Dir = nullptr;
    std::wstring Pattern;
    int Stage = 0;
    bool Root = false;
    uint64_t Size = 0;
    FileMapAccess Access = FileMapAccess::Read;
};

std::mutex g_lock;
std::unordered_set<PosixHandle*> g_handles;
std::map<const void*, size_t> g_views;

HANDLE Register(PosixHandle* h)
{
    std::lock_guard<std::mutex> guard(g_lock);
    g_handles.insert(h);
    return reinterpret_cast<HANDLE>(h);
}

PosixHandle* Lookup(HANDLE handle, HandleKind kind)
{
    std::lock_guard<std::mutex> guard(g_lock);
    PosixHandle* h = reinterpret_cast<PosixHandle*>(handle);
    auto it = g_handles.find(h);
    return it != g_handles.end() && h->Kind == kind ? h : nullptr;
}

PosixHandle* Unregister(HANDLE handle, HandleKind kind)
{
    std::lock_guard<std::mutex> guard(g_lock);
    PosixHandle* h = reinterpret_cast<PosixHandle*>(handle);
    auto it = g_handles.find(h);
    if (it == g_handles.end() || h->Kind != kind)
        return nullptr;
    g_handles.erase(it);
    return h;
}

std::string Parent(const std::string& path)
{
    const size_t slash = path.find_last_of('/');
    if (slash == std::string::npos)
        return ".";
    return slash == 0 ? "/" : path.substr(0, slash);
}

DWORD PathError(int error, const std::string& path)
{
    if (error == ENOENT)
    {
        struct stat info;
        const std::string parent = Parent(path);
        return stat(parent.c_str(), &info) == 0 && S_ISDIR(info.st_mode) ? ERROR_FILE_NOT_FOUND : ERROR_PATH_NOT_FOUND;
    }
    if (error == ENOTDIR)
        return ERROR_PATH_NOT_FOUND;
    return SalWin32ErrorFromErrno(error);
}

FileResult Fail(int error, const std::string& path) { return FileResult::Error(PathError(error, path)); }

bool Native(const wchar_t* path, std::string& native)
{
    if (path == nullptr || path[0] == 0)
    {
        SalSetLastError(ERROR_INVALID_PARAMETER);
        return false;
    }
    if (!SalPosixPathFromWide(path, native))
    {
        SalSetLastError(ERROR_PATH_NOT_FOUND);
        return false;
    }
    return true;
}

FILETIME BirthTime(int dirFd, const char* path, int flags, const struct stat& info)
{
#if defined(__APPLE__)
    (void)dirFd;
    (void)path;
    (void)flags;
    return SalFileTimeFromTimespec(info.st_birthtimespec);
#elif defined(STATX_BTIME)
    struct statx extended;
    if (statx(dirFd, path, flags, STATX_BTIME, &extended) == 0 && (extended.stx_mask & STATX_BTIME) != 0)
    {
        timespec birth;
        birth.tv_sec = extended.stx_btime.tv_sec;
        birth.tv_nsec = extended.stx_btime.tv_nsec;
        return SalFileTimeFromTimespec(birth);
    }
#else
    (void)dirFd;
    (void)path;
    (void)flags;
#endif
    return SalFileTimeFromTimespec(info.st_mtim);
}

struct EntryInfo
{
    DWORD Attributes = 0;
    DWORD ReparseTag = 0;
    uint64_t Size = 0;
    FILETIME Creation = {};
    FILETIME Access = {};
    FILETIME Write = {};
};

int StatEntry(int dirFd, const char* name, EntryInfo& entry)
{
    struct stat link;
    if (fstatat(dirFd, name, &link, AT_SYMLINK_NOFOLLOW) != 0)
        return errno;
    struct stat info = link;
    const bool isLink = S_ISLNK(link.st_mode);
    if (isLink && fstatat(dirFd, name, &info, 0) != 0)
        info = link;
    entry.Attributes = SalAttributesFromStat(info, name, &link);
    entry.ReparseTag = isLink ? kReparseTagSymlink : 0;
    entry.Size = S_ISDIR(info.st_mode) ? 0 : uint64_t(info.st_size);
    entry.Creation = BirthTime(dirFd, name, 0, info);
    entry.Access = SalFileTimeFromTimespec(info.st_atim);
    entry.Write = SalFileTimeFromTimespec(info.st_mtim);
    return 0;
}

void FillFindData(const std::wstring& name, const EntryInfo& entry, WIN32_FIND_DATAW* data)
{
    std::memset(data, 0, sizeof(*data));
    data->dwFileAttributes = entry.Attributes;
    data->ftCreationTime = entry.Creation;
    data->ftLastAccessTime = entry.Access;
    data->ftLastWriteTime = entry.Write;
    data->nFileSizeHigh = DWORD(entry.Size >> 32);
    data->nFileSizeLow = DWORD(entry.Size & 0xFFFFFFFFu);
    data->dwReserved0 = entry.ReparseTag;
    const size_t n = std::min(name.size(), size_t(MAX_PATH - 1));
    std::copy(name.begin(), name.begin() + long(n), data->cFileName);
    data->cFileName[n] = 0;
}

bool NextMatch(PosixHandle* find, WIN32_FIND_DATAW* data)
{
    const int dirFd = dirfd(find->Dir);
    while (find->Stage < 2)
    {
        const char* name = find->Stage == 0 ? "." : "..";
        const std::wstring wide = find->Stage == 0 ? L"." : L"..";
        find->Stage++;
        EntryInfo entry;
        if (!find->Root && SalPosixWildcardMatch(find->Pattern.c_str(), wide.c_str()) && StatEntry(dirFd, name, entry) == 0)
        {
            FillFindData(wide, entry, data);
            return true;
        }
    }
    while (dirent* d = readdir(find->Dir))
    {
        if (std::strcmp(d->d_name, ".") == 0 || std::strcmp(d->d_name, "..") == 0)
            continue;
        const std::wstring wide = SalWideFromUtf8(d->d_name);
        if (!SalPosixWildcardMatch(find->Pattern.c_str(), wide.c_str()))
            continue;
        EntryInfo entry;
        if (StatEntry(dirFd, d->d_name, entry) != 0)
            continue;
        FillFindData(wide, entry, data);
        return true;
    }
    return false;
}

void CloseHandleObject(PosixHandle* h)
{
    if (h->Dir != nullptr)
        closedir(h->Dir);
    if (h->Fd >= 0)
        close(h->Fd);
    delete h;
}

int CopyContents(int in, int out, const struct stat& info, IFileCopyProgress* progress = nullptr)
{
    const std::uint64_t total = static_cast<std::uint64_t>(info.st_size);
    auto report = [&](off_t done) {
        if (progress == nullptr)
            return true;
        progress->OnProgress(static_cast<std::uint64_t>(done), total);
        return !progress->IsCancellationRequested();
    };
    if (!report(0))
        return ECANCELED;
    const size_t piece = progress != nullptr ? size_t(1) << 20 : SIZE_MAX;
    off_t offset = 0;
    while (offset < info.st_size)
    {
#ifdef __APPLE__
        (void)piece;
        const ssize_t n = -1;
        errno = ENOSYS;
#else
        const ssize_t n = copy_file_range(in, &offset, out, nullptr, std::min(piece, size_t(info.st_size - offset)), 0);
#endif
        if (n > 0)
        {
            if (!report(offset))
                return ECANCELED;
            continue;
        }
        if (n == 0)
            break;
        if (errno != EXDEV && errno != ENOSYS && errno != EINVAL && errno != EOPNOTSUPP)
            return errno;
        char buffer[65536];
        for (;;)
        {
            const ssize_t got = pread(in, buffer, sizeof(buffer), offset);
            if (got < 0)
                return errno;
            if (got == 0)
                break;
            for (ssize_t done = 0; done < got;)
            {
                const ssize_t put = write(out, buffer + done, size_t(got - done));
                if (put < 0)
                    return errno;
                done += put;
            }
            offset += got;
            if (!report(offset))
                return ECANCELED;
        }
        break;
    }
    if (fchmod(out, info.st_mode & 07777) != 0)
        return errno;
    const timespec times[2] = {info.st_atim, info.st_mtim};
    return futimens(out, times) == 0 ? 0 : errno;
}

FileResult CopyNative(const std::string& source, const std::string& target, bool failIfExists,
                      IFileCopyProgress* progress = nullptr)
{
    const int in = open(source.c_str(), O_RDONLY | O_CLOEXEC);
    if (in < 0)
        return Fail(errno, source);
    struct stat info;
    if (fstat(in, &info) != 0 || S_ISDIR(info.st_mode))
    {
        close(in);
        return FileResult::Error(ERROR_ACCESS_DENIED);
    }
    struct stat existing;
    if (stat(target.c_str(), &existing) == 0)
    {
        if (failIfExists)
        {
            close(in);
            return FileResult::Error(ERROR_FILE_EXISTS);
        }
        if (existing.st_dev == info.st_dev && existing.st_ino == info.st_ino)
        {
            close(in);
            return FileResult::Error(ERROR_SHARING_VIOLATION);
        }
        if (S_ISDIR(existing.st_mode) || (existing.st_mode & S_IWUSR) == 0)
        {
            close(in);
            return FileResult::Error(ERROR_ACCESS_DENIED);
        }
    }
    const int out = open(target.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | (failIfExists ? O_EXCL : 0),
                         S_IRUSR | S_IWUSR);
    if (out < 0)
    {
        const int error = errno;
        close(in);
        return error == EEXIST ? FileResult::Error(ERROR_FILE_EXISTS) : Fail(error, target);
    }
    const int error = CopyContents(in, out, info, progress);
    close(in);
    if (error == ECANCELED)
    {
        close(out);
        unlink(target.c_str());
        return FileResult::Error(ERROR_REQUEST_ABORTED);
    }
    if (close(out) != 0 && error == 0)
    {
        unlink(target.c_str());
        return Fail(errno, target);
    }
    if (error != 0)
    {
        unlink(target.c_str());
        return Fail(error, target);
    }
    return FileResult::Ok();
}

FileResult MoveNative(const std::string& source, const std::string& target, bool replace, bool copyAllowed,
                      bool writeThrough)
{
    struct stat from;
    if (lstat(source.c_str(), &from) != 0)
        return Fail(errno, source);
    struct stat to;
    const bool targetExists = lstat(target.c_str(), &to) == 0;
    const bool sameFile = targetExists && to.st_dev == from.st_dev && to.st_ino == from.st_ino;
    if (targetExists && !sameFile && !replace)
        return FileResult::Error(ERROR_ALREADY_EXISTS);
    if (targetExists && !sameFile && S_ISDIR(to.st_mode))
        return FileResult::Error(ERROR_ACCESS_DENIED);
    if (rename(source.c_str(), target.c_str()) == 0)
        return FileResult::Ok();
    if (errno != EXDEV)
        return Fail(errno, errno == ENOENT ? target : source);
    if (!copyAllowed || S_ISDIR(from.st_mode))
        return FileResult::Error(ERROR_NOT_SAME_DEVICE);
    FileResult copied = CopyNative(source, target, !replace);
    if (!copied.success)
        return copied;
    if (writeThrough)
    {
        const int fd = open(target.c_str(), O_RDONLY | O_CLOEXEC);
        if (fd >= 0)
        {
            fsync(fd);
            close(fd);
        }
    }
    if (unlink(source.c_str()) != 0)
        return Fail(errno, source);
    return FileResult::Ok();
}

std::string MountPointOf(std::string path)
{
    struct stat info;
    while (path != "/" && stat(path.c_str(), &info) != 0)
        path = Parent(path);
    if (stat(path.c_str(), &info) != 0)
        return "/";
    while (path != "/")
    {
        const std::string parent = Parent(path);
        struct stat up;
        if (stat(parent.c_str(), &up) != 0 || up.st_dev != info.st_dev)
            break;
        path = parent;
    }
    return path;
}

std::wstring WithTrailingSeparator(std::wstring path)
{
    if (path.empty() || path.back() != L'/')
        path.push_back(L'/');
    return path;
}

const wchar_t* FileSystemName(long type)
{
    switch (type)
    {
    case 0xEF53: return L"ext4";
    case 0x9123683E: return L"btrfs";
    case 0x58465342: return L"xfs";
    case 0x01021994: return L"tmpfs";
    case 0x2FC12FC1: return L"zfs";
    case 0x6969: return L"nfs";
    case 0xFF534D42: return L"cifs";
    case 0x4D44: return L"vfat";
    case 0x2011BAB0: return L"exfat";
    case 0x5346544E: return L"ntfs";
    case 0x65735546: return L"fuse";
    case 0x794C7630: return L"overlay";
    case 0x9660: return L"iso9660";
    default: return L"unknown";
    }
}

class PosixFileSystem : public IFileSystem
{
public:
    FileResult ResolvePathForComparison(const wchar_t* path, std::wstring& key) override
    {
        key.clear();
        std::string native;
        if (!Native(path, native))
            return FileResult::Error(SalGetLastError());
        std::error_code ec;
        const auto resolved = std::filesystem::weakly_canonical(native, ec);
        if (ec)
            return Fail(ec.value(), native);
        key = SalWidePathFromPosix(resolved.native());
        return FileResult::Ok();
    }

    bool FileExists(const wchar_t* path) override
    {
        struct stat info;
        std::string p;
        return Native(path, p) && stat(p.c_str(), &info) == 0 && !S_ISDIR(info.st_mode);
    }

    bool DirectoryExists(const wchar_t* path) override
    {
        struct stat info;
        std::string p;
        return Native(path, p) && stat(p.c_str(), &info) == 0 && S_ISDIR(info.st_mode);
    }

    FileResult GetFileInfo(const wchar_t* path, FileInfo& info) override
    {
        std::string p;
        if (!Native(path, p))
            return FileResult::Error(SalGetLastError());
        EntryInfo entry;
        if (const int error = StatEntry(AT_FDCWD, p.c_str(), entry))
            return Fail(error, p);
        info.name = path;
        info.size = entry.Size;
        info.creationTime = SalFileTimeValue(entry.Creation);
        info.lastWriteTime = SalFileTimeValue(entry.Write);
        info.attributes = entry.Attributes;
        info.isDirectory = (entry.Attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        return FileResult::Ok();
    }

    DWORD GetFileAttributes(const wchar_t* path) override
    {
        std::string p;
        if (!Native(path, p))
            return INVALID_FILE_ATTRIBUTES;
        EntryInfo entry;
        if (const int error = StatEntry(AT_FDCWD, p.c_str(), entry))
        {
            SalSetLastError(PathError(error, p));
            return INVALID_FILE_ATTRIBUTES;
        }
        return entry.Attributes;
    }

    FileResult SetFileAttributes(const wchar_t* path, DWORD attributes) override
    {
        std::string p;
        if (!Native(path, p))
            return FileResult::Error(SalGetLastError());
        struct stat info;
        if (stat(p.c_str(), &info) != 0)
            return Fail(errno, p);
        if (S_ISDIR(info.st_mode))
            return FileResult::Ok();
        mode_t mode = info.st_mode & 07777;
        if ((attributes & FILE_ATTRIBUTE_READONLY) != 0)
            mode &= ~mode_t(S_IWUSR | S_IWGRP | S_IWOTH);
        else
            mode |= S_IWUSR;
        if (mode != (info.st_mode & 07777) && chmod(p.c_str(), mode) != 0)
            return Fail(errno, p);
        return FileResult::Ok();
    }

    FileResult DeleteFile(const wchar_t* path) override
    {
        std::string p;
        if (!Native(path, p))
            return FileResult::Error(SalGetLastError());
        struct stat info;
        if (lstat(p.c_str(), &info) != 0)
            return Fail(errno, p);
        if (S_ISDIR(info.st_mode))
            return FileResult::Error(ERROR_ACCESS_DENIED);
        if (S_ISREG(info.st_mode) && (info.st_mode & S_IWUSR) == 0)
            return FileResult::Error(ERROR_ACCESS_DENIED);
        if (unlink(p.c_str()) != 0)
            return Fail(errno, p);
        return FileResult::Ok();
    }

    FileResult MoveFile(const wchar_t* source, const wchar_t* target) override
    {
        std::string from, to;
        if (!Native(source, from) || !Native(target, to))
            return FileResult::Error(SalGetLastError());
        return MoveNative(from, to, false, true, false);
    }

    FileResult MoveFileWithFlags(const wchar_t* source, const wchar_t* target, MoveFlags flags) override
    {
        if (HasFlag(flags, MoveFlags::DelayUntilReboot))
            return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED);
        std::string from, to;
        if (!Native(source, from) || !Native(target, to))
            return FileResult::Error(SalGetLastError());
        return MoveNative(from, to, HasFlag(flags, MoveFlags::ReplaceExisting), HasFlag(flags, MoveFlags::CopyAllowed),
                          HasFlag(flags, MoveFlags::WriteThrough));
    }

    FileResult CopyFile(const wchar_t* source, const wchar_t* target, bool failIfExists) override
    {
        std::string from, to;
        if (!Native(source, from) || !Native(target, to))
            return FileResult::Error(SalGetLastError());
        return CopyNative(from, to, failIfExists);
    }

    FileResult CopyFileWithProgress(const wchar_t* source, const wchar_t* target, bool failIfExists,
                                    IFileCopyProgress* progress) override
    {
        std::string from, to;
        if (!Native(source, from) || !Native(target, to))
            return FileResult::Error(SalGetLastError());
        return CopyNative(from, to, failIfExists, progress);
    }

    FileResult CreateDirectory(const wchar_t* path) override
    {
        std::string p;
        if (!Native(path, p))
            return FileResult::Error(SalGetLastError());
        if (mkdir(p.c_str(), 0777) != 0)
            return errno == ENOENT ? FileResult::Error(ERROR_PATH_NOT_FOUND) : Fail(errno, p);
        return FileResult::Ok();
    }

    FileResult RemoveDirectory(const wchar_t* path) override
    {
        std::string p;
        if (!Native(path, p))
            return FileResult::Error(SalGetLastError());
        if (rmdir(p.c_str()) != 0)
        {
            const int error = errno;
            if (error == ENOTEMPTY || error == EEXIST)
                return FileResult::Error(ERROR_DIR_NOT_EMPTY);
            if (error == ENOTDIR)
            {
                struct stat info;
                if (lstat(p.c_str(), &info) == 0)
                    return FileResult::Error(ERROR_DIRECTORY);
            }
            return Fail(error, p);
        }
        return FileResult::Ok();
    }

    HANDLE CreateFile(const wchar_t* path, DWORD desiredAccess, DWORD shareMode, LPSECURITY_ATTRIBUTES securityAttributes,
                      DWORD creationDisposition, DWORD flagsAndAttributes, HANDLE templateFile) override
    {
        (void)shareMode;
        (void)securityAttributes;
        (void)templateFile;
        std::string p;
        if (!Native(path, p))
            return INVALID_HANDLE_VALUE;
        const bool read = (desiredAccess & (GENERIC_READ | kGenericAll | kMaximumAllowed | kFileReadData)) != 0;
        const bool write = (desiredAccess & (GENERIC_WRITE | kGenericAll | kFileWriteData | kFileAppendData)) != 0;
        int flags = O_CLOEXEC | (write ? (read ? O_RDWR : O_WRONLY) : O_RDONLY);
        switch (creationDisposition)
        {
        case CREATE_NEW: flags |= O_CREAT | O_EXCL; break;
        case CREATE_ALWAYS: flags |= O_CREAT | O_TRUNC; break;
        case OPEN_EXISTING: break;
        case OPEN_ALWAYS: flags |= O_CREAT; break;
        case TRUNCATE_EXISTING: flags |= O_TRUNC; break;
        default: SalSetLastError(ERROR_INVALID_PARAMETER); return INVALID_HANDLE_VALUE;
        }
        struct stat before;
        const bool existed = stat(p.c_str(), &before) == 0;
        if (existed && S_ISDIR(before.st_mode) && (flagsAndAttributes & FILE_FLAG_BACKUP_SEMANTICS) != 0 &&
            creationDisposition == OPEN_EXISTING)
        {
            const int fd = open(p.c_str(), O_CLOEXEC | O_RDONLY | O_DIRECTORY);
            if (fd < 0)
            {
                SalSetLastError(PathError(errno, p));
                return INVALID_HANDLE_VALUE;
            }
            SalSetLastError(ERROR_SUCCESS);
            return SalPosixWrapFd(fd, p, false);
        }
        if (existed && S_ISREG(before.st_mode) && (before.st_mode & S_IWUSR) == 0 &&
            (write || (flags & O_TRUNC) != 0))
        {
            SalSetLastError(ERROR_ACCESS_DENIED);
            return INVALID_HANDLE_VALUE;
        }
        const mode_t mode = (flagsAndAttributes & FILE_ATTRIBUTE_READONLY) != 0 ? 0444 : 0666;
        const int fd = open(p.c_str(), flags, mode);
        if (fd < 0)
        {
            const int error = errno;
            SalSetLastError(error == EEXIST ? ERROR_FILE_EXISTS : error == EISDIR ? ERROR_ACCESS_DENIED : PathError(error, p));
            return INVALID_HANDLE_VALUE;
        }
        SalSetLastError(existed && (creationDisposition == CREATE_ALWAYS || creationDisposition == OPEN_ALWAYS)
                            ? ERROR_ALREADY_EXISTS
                            : ERROR_SUCCESS);
        return SalPosixWrapFd(fd, p, (flagsAndAttributes & kFlagDeleteOnClose) != 0);
    }

    HANDLE FindFirstFile(const wchar_t* path, WIN32_FIND_DATAW* findData) override
    {
        std::string p;
        if (!Native(path, p))
            return INVALID_HANDLE_VALUE;
        const size_t slash = p.find_last_of('/');
        const std::string leaf = slash == std::string::npos ? p : p.substr(slash + 1);
        std::string directory = slash == std::string::npos ? "." : slash == 0 ? "/" : p.substr(0, slash);
        if (leaf.empty())
        {
            SalSetLastError(ERROR_FILE_NOT_FOUND);
            return INVALID_HANDLE_VALUE;
        }
        DIR* dir = opendir(directory.c_str());
        if (dir == nullptr)
        {
            const int error = errno;
            SalSetLastError(error == ENOENT || error == ENOTDIR ? ERROR_PATH_NOT_FOUND : SalWin32ErrorFromErrno(error));
            return INVALID_HANDLE_VALUE;
        }
        PosixHandle* h = new PosixHandle;
        h->Kind = HandleKind::Find;
        h->Dir = dir;
        h->Path = directory;
        h->Pattern = SalWideFromUtf8(leaf);
        h->Root = directory == "/";
        if (!NextMatch(h, findData))
        {
            CloseHandleObject(h);
            SalSetLastError(ERROR_FILE_NOT_FOUND);
            return INVALID_HANDLE_VALUE;
        }
        return Register(h);
    }

    BOOL FindNextFile(HANDLE findHandle, WIN32_FIND_DATAW* findData) override
    {
        PosixHandle* h = Lookup(findHandle, HandleKind::Find);
        if (h == nullptr)
        {
            SalSetLastError(ERROR_INVALID_HANDLE);
            return FALSE;
        }
        if (!NextMatch(h, findData))
        {
            SalSetLastError(ERROR_NO_MORE_FILES);
            return FALSE;
        }
        return TRUE;
    }

    FileResult CloseFind(HANDLE findHandle) override
    {
        PosixHandle* h = Unregister(findHandle, HandleKind::Find);
        if (h == nullptr)
            return FileResult::Error(ERROR_INVALID_HANDLE);
        CloseHandleObject(h);
        return FileResult::Ok();
    }

    HANDLE OpenFileForRead(const wchar_t* path, DWORD shareMode) override
    {
        return CreateFile(path, GENERIC_READ, shareMode, nullptr, OPEN_EXISTING, 0, nullptr);
    }

    HANDLE OpenRegularFileForRead(const wchar_t* path) override
    {
        std::string p;
        if (!Native(path, p))
            return INVALID_HANDLE_VALUE;
        const int fd = open(p.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOFOLLOW | O_NOCTTY);
        if (fd < 0)
        {
            SalSetLastError(PathError(errno, p));
            return INVALID_HANDLE_VALUE;
        }
        struct stat info{};
        const bool inspected = fstat(fd, &info) == 0;
        if (!inspected || !S_ISREG(info.st_mode))
        {
            const auto error = inspected ? ERROR_ACCESS_DENIED : PathError(errno, p);
            close(fd);
            SalSetLastError(error);
            return INVALID_HANDLE_VALUE;
        }
        return SalPosixWrapFd(fd, p, false);
    }

    HANDLE CreateFileForWrite(const wchar_t* path, bool failIfExists) override
    {
        return CreateFile(path, GENERIC_WRITE, 0, nullptr, failIfExists ? CREATE_NEW : CREATE_ALWAYS, 0, nullptr);
    }

    FileResult CloseFileHandle(HANDLE h) override
    {
        if (SalPosixFdHandleOf(h) == nullptr)
            return FileResult::Error(ERROR_INVALID_HANDLE);
        SalPosixCloseFdHandle(h);
        return FileResult::Ok();
    }

    FileResult ReadFromHandle(HANDLE h, void* buffer, DWORD toRead, DWORD* read) override
    {
        if (read != nullptr)
            *read = 0;
        const int fd = Fd(h);
        if (fd < 0)
            return FileResult::Error(ERROR_INVALID_HANDLE);
        DWORD done = 0;
        while (done < toRead)
        {
            const ssize_t n = ::read(fd, static_cast<char*>(buffer) + done, toRead - done);
            if (n < 0)
            {
                if (errno == EINTR)
                    continue;
                return FileResult::Error(errno == EISDIR ? ERROR_INVALID_FUNCTION : SalWin32ErrorFromErrno(errno));
            }
            if (n == 0)
                break;
            done += DWORD(n);
        }
        if (read != nullptr)
            *read = done;
        return FileResult::Ok();
    }

    FileResult WriteToHandle(HANDLE h, const void* buffer, DWORD toWrite, DWORD* written) override
    {
        if (written != nullptr)
            *written = 0;
        const int fd = Fd(h);
        if (fd < 0)
            return FileResult::Error(ERROR_INVALID_HANDLE);
        DWORD done = 0;
        while (done < toWrite)
        {
            const ssize_t n = ::write(fd, static_cast<const char*>(buffer) + done, toWrite - done);
            if (n < 0)
            {
                if (errno == EINTR)
                    continue;
                const DWORD error = errno == EBADF ? ERROR_ACCESS_DENIED : SalWin32ErrorFromErrno(errno);
                if (written != nullptr)
                    *written = done;
                SalSetLastError(error);
                return FileResult::Error(error);
            }
            done += DWORD(n);
        }
        if (written != nullptr)
            *written = done;
        return FileResult::Ok();
    }

    FileResult SeekHandle(HANDLE h, int64_t distance, DWORD moveMethod, uint64_t* newPos) override
    {
        const int fd = Fd(h);
        if (fd < 0)
            return FileResult::Error(ERROR_INVALID_HANDLE);
        const int whence = moveMethod == FILE_BEGIN ? SEEK_SET : moveMethod == FILE_CURRENT ? SEEK_CUR
                           : moveMethod == FILE_END ? SEEK_END : -1;
        if (whence < 0)
            return FileResult::Error(ERROR_INVALID_PARAMETER);
        const off_t position = lseek(fd, off_t(distance), whence);
        if (position < 0)
            return FileResult::Error(errno == EINVAL ? kErrorNegativeSeek : SalWin32ErrorFromErrno(errno));
        if (newPos != nullptr)
            *newPos = uint64_t(position);
        return FileResult::Ok();
    }

    FileResult SetHandleFileTime(HANDLE h, const FILETIME* creation, const FILETIME* lastAccess,
                                 const FILETIME* lastWrite) override
    {
        (void)creation;
        const int fd = Fd(h);
        if (fd < 0)
            return FileResult::Error(ERROR_INVALID_HANDLE);
        timespec times[2];
        times[0].tv_nsec = UTIME_OMIT;
        times[1].tv_nsec = UTIME_OMIT;
        if (lastAccess != nullptr)
            times[0] = SalTimespecFromFileTime(*lastAccess);
        if (lastWrite != nullptr)
            times[1] = SalTimespecFromFileTime(*lastWrite);
        if (futimens(fd, times) != 0)
            return FileResult::Error(SalWin32ErrorFromErrno(errno));
        if (CSalPosixFdHandle* handle = SalPosixFdHandleOf(h))
        {
            for (int i = 0; i < 2; i++)
                if (times[i].tv_nsec != UTIME_OMIT)
                    handle->Times[i] = times[i];
            handle->TimesSet = true;
        }
        return FileResult::Ok();
    }

    FileResult GetHandleFileTime(HANDLE h, FILETIME* creation, FILETIME* lastAccess, FILETIME* lastWrite) override
    {
        const int fd = Fd(h);
        struct stat info;
        if (fd < 0 || fstat(fd, &info) != 0)
            return FileResult::Error(ERROR_INVALID_HANDLE);
        if (creation != nullptr)
            *creation = BirthTime(fd, "", AT_EMPTY_PATH, info);
        if (lastAccess != nullptr)
            *lastAccess = SalFileTimeFromTimespec(info.st_atim);
        if (lastWrite != nullptr)
            *lastWrite = SalFileTimeFromTimespec(info.st_mtim);
        return FileResult::Ok();
    }

    FileResult CopyHandlePermissions(HANDLE from, HANDLE to) override
    {
        const int in = Fd(from), out = Fd(to);
        struct stat info;
        if (in < 0 || out < 0 || fstat(in, &info) != 0)
            return FileResult::Error(ERROR_INVALID_HANDLE);
        if (fchmod(out, (info.st_mode & 07777) | S_IWUSR) != 0)
            return FileResult::Error(SalWin32ErrorFromErrno(errno));
        return FileResult::Ok();
    }

    FileResult GetHandleFileSize(HANDLE h, uint64_t* size) override
    {
        const int fd = Fd(h);
        struct stat info;
        if (fd < 0 || fstat(fd, &info) != 0)
        {
            if (size != nullptr)
                *size = 0;
            return FileResult::Error(ERROR_INVALID_HANDLE);
        }
        if (size != nullptr)
            *size = S_ISDIR(info.st_mode) ? 0 : uint64_t(info.st_size);
        return FileResult::Ok();
    }

    FileResult QueryHandleInformation(HANDLE h, HandleInformation& info) override
    {
        CSalPosixFdHandle* file = SalPosixFdHandleOf(h);
        struct stat st;
        if (file == nullptr || fstat(file->Fd, &st) != 0)
            return FileResult::Error(ERROR_INVALID_HANDLE);
        info.attributes = SalAttributesFromStat(st, file->Path.c_str());
        info.creationTime = SalFileTimeValue(BirthTime(file->Fd, "", AT_EMPTY_PATH, st));
        info.lastAccessTime = SalFileTimeValue(SalFileTimeFromTimespec(st.st_atim));
        info.lastWriteTime = SalFileTimeValue(SalFileTimeFromTimespec(st.st_mtim));
        info.size = S_ISDIR(st.st_mode) ? 0 : uint64_t(st.st_size);
        info.volumeSerialNumber = DWORD(st.st_dev);
        info.linkCount = DWORD(st.st_nlink);
        info.fileIndex = uint64_t(st.st_ino);
        return FileResult::Ok();
    }

    FileResult CreateFileMapObject(HANDLE file, FileMapAccess access, HANDLE& mapping) override
    {
        mapping = nullptr;
        const int fd = Fd(file);
        struct stat info;
        if (fd < 0 || fstat(fd, &info) != 0)
            return FileResult::Error(ERROR_INVALID_HANDLE);
        if (info.st_size == 0)
            return FileResult::Error(kErrorFileInvalid);
        const int copy = fcntl(fd, F_DUPFD_CLOEXEC, 0);
        if (copy < 0)
            return FileResult::Error(SalWin32ErrorFromErrno(errno));
        PosixHandle* h = new PosixHandle;
        h->Kind = HandleKind::Mapping;
        h->Fd = copy;
        h->Size = uint64_t(info.st_size);
        h->Access = access;
        mapping = Register(h);
        return FileResult::Ok();
    }

    FileResult MapFileView(HANDLE mapping, FileMapAccess access, uint64_t offset, size_t length, void*& view) override
    {
        view = nullptr;
        PosixHandle* h = Lookup(mapping, HandleKind::Mapping);
        if (h == nullptr)
            return FileResult::Error(ERROR_INVALID_HANDLE);
        if (offset > h->Size || (length != 0 && length > h->Size - offset))
            return FileResult::Error(ERROR_ACCESS_DENIED);
        if (length == 0)
            length = size_t(h->Size - offset);
        const int protection = access == FileMapAccess::Read ? PROT_READ : PROT_READ | PROT_WRITE;
        const int flags = access == FileMapAccess::ReadWrite ? MAP_SHARED : MAP_PRIVATE;
        void* address = mmap(nullptr, length, protection, flags, h->Fd, off_t(offset));
        if (address == MAP_FAILED)
            return FileResult::Error(errno == EINVAL ? ERROR_INVALID_PARAMETER : SalWin32ErrorFromErrno(errno));
        std::lock_guard<std::mutex> guard(g_lock);
        g_views[address] = length;
        view = address;
        return FileResult::Ok();
    }

    FileResult UnmapFileView(const void* view) override
    {
        size_t length = 0;
        {
            std::lock_guard<std::mutex> guard(g_lock);
            auto it = g_views.find(view);
            if (it == g_views.end())
                return FileResult::Error(kErrorInvalidAddress);
            length = it->second;
            g_views.erase(it);
        }
        if (munmap(const_cast<void*>(view), length) != 0)
            return FileResult::Error(SalWin32ErrorFromErrno(errno));
        return FileResult::Ok();
    }

    FileResult CloseFileMapObject(HANDLE mapping) override
    {
        PosixHandle* h = Unregister(mapping, HandleKind::Mapping);
        if (h == nullptr)
            return FileResult::Error(ERROR_INVALID_HANDLE);
        CloseHandleObject(h);
        return FileResult::Ok();
    }

    FileResult FlushHandle(HANDLE h) override
    {
        const int fd = Fd(h);
        if (fd < 0)
            return FileResult::Error(ERROR_INVALID_HANDLE);
        if (fsync(fd) != 0 && errno != EINVAL)
            return FileResult::Error(SalWin32ErrorFromErrno(errno));
        return FileResult::Ok();
    }

    FileResult SetHandleEnd(HANDLE h) override
    {
        const int fd = Fd(h);
        if (fd < 0)
            return FileResult::Error(ERROR_INVALID_HANDLE);
        const off_t position = lseek(fd, 0, SEEK_CUR);
        if (position < 0 || ftruncate(fd, position) != 0)
            return FileResult::Error(errno == EBADF || errno == EINVAL ? ERROR_ACCESS_DENIED : SalWin32ErrorFromErrno(errno));
        return FileResult::Ok();
    }

    FileResult GetDiskFree(const wchar_t* path, uint64_t* freeForCaller, uint64_t* totalBytes) override
    {
        std::string p;
        if (!Native(path, p))
            return FileResult::Error(SalGetLastError());
        struct statvfs info;
        if (statvfs(p.c_str(), &info) != 0)
            return Fail(errno, p);
        if (freeForCaller != nullptr)
            *freeForCaller = uint64_t(info.f_bavail) * info.f_frsize;
        if (totalBytes != nullptr)
            *totalBytes = uint64_t(info.f_blocks) * info.f_frsize;
        return FileResult::Ok();
    }

    FileResult QueryVolumeCapabilities(const wchar_t* path, VolumeCapabilities& caps) override
    {
        VolumeInformation info;
        FileResult result = QueryVolumeInformation(path, VolumeInfoAll, info);
        if (!result.success)
            return result;
        std::string p;
        Native(path, p);
        struct statvfs vfs;
        caps.fileSystemName = info.fileSystemName;
        caps.flags = info.flags;
        caps.bytesPerCluster = statvfs(p.c_str(), &vfs) == 0 ? DWORD(vfs.f_frsize) : 0;
        return FileResult::Ok();
    }

    FileResult QueryVolumeInformation(const wchar_t* rootPath, unsigned fields, VolumeInformation& info) override
    {
        (void)fields;
        std::string p;
        if (!Native(rootPath, p))
            return FileResult::Error(SalGetLastError());
        struct statfs fs;
        if (statfs(p.c_str(), &fs) != 0)
            return Fail(errno, p);
        info.label.clear();
        int serial[2];
        std::memcpy(serial, &fs.f_fsid, sizeof(serial));
        info.serialNumber = DWORD(serial[0] ^ serial[1]);
#ifdef __APPLE__
        const long nameMax = pathconf(p.c_str(), _PC_NAME_MAX);
        info.maxComponentLength = DWORD(nameMax > 0 ? nameMax : 255);
        info.flags = kCasePreservedNames | kUnicodeOnDisk;
        if (pathconf(p.c_str(), _PC_CASE_SENSITIVE) != 0)
            info.flags |= kCaseSensitiveSearch;
        info.fileSystemName = SalWideFromUtf8(fs.f_fstypename);
#else
        info.maxComponentLength = DWORD(fs.f_namelen);
        info.flags = kCaseSensitiveSearch | kCasePreservedNames | kUnicodeOnDisk;
        info.fileSystemName = FileSystemName(long(fs.f_type));
#endif
        return FileResult::Ok();
    }

    FileResult QueryDiskGeometry(const wchar_t* rootPath, DiskGeometry& geometry) override
    {
        std::string p;
        if (!Native(rootPath, p))
            return FileResult::Error(SalGetLastError());
        struct statvfs info;
        if (statvfs(p.c_str(), &info) != 0)
            return Fail(errno, p);
        const uint64_t limit = 0xFFFFFFFFu;
        geometry.bytesPerSector = 512;
        geometry.sectorsPerCluster = DWORD(std::max<uint64_t>(1, info.f_frsize / 512));
        geometry.freeClusters = DWORD(std::min<uint64_t>(limit, info.f_bavail));
        geometry.totalClusters = DWORD(std::min<uint64_t>(limit, info.f_blocks));
        return FileResult::Ok();
    }

    FileResult QueryVolumePathName(const wchar_t* path, std::wstring& volumeRoot) override
    {
        std::string p;
        if (!Native(path, p))
            return FileResult::Error(SalGetLastError());
        if (p.empty() || p[0] != '/')
        {
            char* cwd = getcwd(nullptr, 0);
            if (cwd == nullptr)
                return FileResult::Error(SalWin32ErrorFromErrno(errno));
            p = std::string(cwd) + "/" + p;
            free(cwd);
        }
        volumeRoot = WithTrailingSeparator(SalWidePathFromPosix(MountPointOf(p)));
        return FileResult::Ok();
    }

    FileResult GetCompressedSize(const wchar_t* path, uint64_t* size) override
    {
        if (size != nullptr)
            *size = 0;
        std::string p;
        if (!Native(path, p))
            return FileResult::Error(SalGetLastError());
        struct stat info;
        if (stat(p.c_str(), &info) != 0)
            return Fail(errno, p);
        if (size != nullptr)
            *size = uint64_t(info.st_size);
        return FileResult::Ok();
    }

    FileResult DeleteDirectoryReparseData(const wchar_t* path) override
    {
        std::string p;
        if (!Native(path, p))
            return FileResult::Error(SalGetLastError());
        struct stat info;
        if (lstat(p.c_str(), &info) != 0)
            return Fail(errno, p);
        if (!S_ISLNK(info.st_mode))
            return FileResult::Error(kErrorNotAReparsePoint);
        if (unlink(p.c_str()) != 0)
            return Fail(errno, p);
        return FileResult::Ok();
    }

private:
    static int Fd(HANDLE h)
    {
        return SalPosixFdOf(h);
    }
};

PosixFileSystem g_posixFileSystem;
}

IFileSystem* GetPosixFileSystem() { return &g_posixFileSystem; }

bool SalPosixWildcardMatch(const wchar_t* pattern, const wchar_t* name)
{
    if (std::wcscmp(pattern, L"*.*") == 0)
        return true;
    const wchar_t* star = nullptr;
    const wchar_t* resume = nullptr;
    while (*name != 0)
    {
        if (*pattern == L'*')
        {
            star = pattern++;
            resume = name;
        }
        else if (*pattern == L'?' || *pattern == *name)
        {
            pattern++;
            name++;
        }
        else if (star != nullptr)
        {
            pattern = star + 1;
            name = ++resume;
        }
        else
            return false;
    }
    while (*pattern == L'*')
        pattern++;
    return *pattern == 0;
}
