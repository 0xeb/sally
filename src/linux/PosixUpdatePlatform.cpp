// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "../common/update/UpdatePlatform.h"

#include "../common/update/ReleaseChecksums.h"
#include "../common/update/UpdatePackage.h"
#include "../common/update/UpdateProcesses.h"
#include "PosixPath.h"

#include <sodium.h>

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#include <chrono>
#include <cstdlib>
#include <vector>

#ifdef __APPLE__
#include <libproc.h>
#include <mach-o/dyld.h>
#endif

namespace Sally::Update
{

namespace
{

bool Native(const std::wstring& path, std::string& native, DWORD& error)
{
    if (SalPosixPathFromWide(path.c_str(), native))
        return true;
    error = ERROR_PATH_NOT_FOUND;
    return false;
}

DWORD LastError()
{
    return SalWin32ErrorFromErrno(errno);
}

void SyncParentFolder(const std::string& path)
{
    const size_t slash = path.find_last_of('/');
    const std::string parent = slash == std::string::npos ? std::string(".") : slash == 0 ? std::string("/") : path.substr(0, slash);
    const int fd = open(parent.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd >= 0)
    {
        fsync(fd);
        close(fd);
    }
}

}

bool UpdateFile::Open(const std::wstring& path, Mode mode, DWORD& error)
{
    Close();
    std::string native;
    if (!Native(path, native, error))
        return false;
    int flags = O_CLOEXEC;
    switch (mode)
    {
    case Mode::Read:
        flags |= O_RDONLY;
        break;
    case Mode::CreateNew:
        flags |= O_WRONLY | O_CREAT | O_EXCL;
        break;
    case Mode::Replace:
        flags |= O_WRONLY | O_CREAT | O_TRUNC;
        break;
    }
    do
        m_fd = open(native.c_str(), flags, 0644);
    while (m_fd < 0 && errno == EINTR);
    if (m_fd < 0)
    {
        error = LastError();
        return false;
    }
    struct stat info;
    if (mode == Mode::Read && fstat(m_fd, &info) == 0 && S_ISDIR(info.st_mode))
    {
        Close();
        error = ERROR_ACCESS_DENIED;
        return false;
    }
    return true;
}

bool UpdateFile::IsOpen() const
{
    return m_fd >= 0;
}

bool UpdateFile::Size(uint64_t& size, DWORD& error)
{
    struct stat info;
    if (fstat(m_fd, &info) != 0)
    {
        error = LastError();
        return false;
    }
    size = static_cast<uint64_t>(info.st_size);
    return true;
}

bool UpdateFile::ReadAt(uint64_t offset, void* buffer, size_t size, DWORD& error)
{
    unsigned char* out = static_cast<unsigned char*>(buffer);
    while (size > 0)
    {
        const ssize_t got = pread(m_fd, out, size, static_cast<off_t>(offset));
        if (got < 0 && errno == EINTR)
            continue;
        if (got < 0)
        {
            error = LastError();
            return false;
        }
        if (got == 0)
        {
            error = ERROR_HANDLE_EOF;
            return false;
        }
        out += got;
        offset += static_cast<uint64_t>(got);
        size -= static_cast<size_t>(got);
    }
    return true;
}

bool UpdateFile::Read(void* buffer, size_t size, size_t& read, DWORD& error)
{
    read = 0;
    unsigned char* out = static_cast<unsigned char*>(buffer);
    while (read < size)
    {
        const ssize_t got = ::read(m_fd, out + read, size - read);
        if (got < 0 && errno == EINTR)
            continue;
        if (got < 0)
        {
            error = LastError();
            return false;
        }
        if (got == 0)
            break;
        read += static_cast<size_t>(got);
    }
    return true;
}

bool UpdateFile::Write(const void* data, size_t size, DWORD& error)
{
    const unsigned char* in = static_cast<const unsigned char*>(data);
    while (size > 0)
    {
        const ssize_t put = write(m_fd, in, size);
        if (put < 0 && errno == EINTR)
            continue;
        if (put <= 0)
        {
            error = put < 0 ? LastError() : ERROR_WRITE_FAULT;
            return false;
        }
        in += put;
        size -= static_cast<size_t>(put);
    }
    return true;
}

bool UpdateFile::Flush(DWORD& error)
{
    if (fsync(m_fd) == 0)
        return true;
    error = LastError();
    return false;
}

void UpdateFile::Close()
{
    if (m_fd >= 0)
        close(m_fd);
    m_fd = -1;
}

bool DeleteUpdateFile(const std::wstring& path, DWORD& error)
{
    std::string native;
    if (!Native(path, native, error))
        return false;
    if (unlink(native.c_str()) == 0)
        return true;
    error = LastError();
    return false;
}

bool CreateUpdateFolder(const std::wstring& path, DWORD& error)
{
    std::string native;
    if (!Native(path, native, error))
        return false;
    if (mkdir(native.c_str(), 0755) == 0)
        return true;
    error = LastError();
    return false;
}

DWORD UpdatePathAttributes(const std::wstring& path)
{
    std::string native;
    DWORD error = 0;
    struct stat info;
    if (!Native(path, native, error) || lstat(native.c_str(), &info) != 0)
        return INVALID_FILE_ATTRIBUTES;
    if (S_ISLNK(info.st_mode))
    {
        struct stat target;
        const bool folder = stat(native.c_str(), &target) == 0 && S_ISDIR(target.st_mode);
        return FILE_ATTRIBUTE_REPARSE_POINT | (folder ? FILE_ATTRIBUTE_DIRECTORY : 0);
    }
    return S_ISDIR(info.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_ARCHIVE;
}

bool ReplaceUpdateFile(const std::wstring& from, const std::wstring& to, DWORD& error)
{
    std::string source;
    std::string target;
    if (!Native(from, source, error) || !Native(to, target, error))
        return false;
    if (rename(source.c_str(), target.c_str()) != 0)
    {
        error = LastError();
        return false;
    }
    SyncParentFolder(target);
    return true;
}

bool SetUpdateFileMode(const std::wstring& path, uint32_t unixMode, DWORD& error)
{
    std::string native;
    if (!Native(path, native, error))
        return false;
    if (chmod(native.c_str(), static_cast<mode_t>((unixMode & 0777) | 0600)) == 0)
        return true;
    error = LastError();
    return false;
}

std::wstring UpdateWorkFolder()
{
    const char* cache = std::getenv("XDG_CACHE_HOME");
    std::string base;
    if (cache != nullptr && cache[0] == '/')
        base = cache;
    else
    {
        const char* home = std::getenv("HOME");
        if (home == nullptr || home[0] != '/')
            return std::wstring();
        base = std::string(home) + "/.cache";
    }
    for (const std::string& folder : {base, base + "/sally", base + "/sally/update"})
        mkdir(folder.c_str(), 0700);
    struct stat info;
    const std::string folder = base + "/sally/update";
    if (stat(folder.c_str(), &info) != 0 || !S_ISDIR(info.st_mode))
        return std::wstring();
    return SalWidePathFromPosix(folder);
}

bool ComputeFileSha256(const std::wstring& path, std::string& sha256, DWORD& error)
{
    sha256.clear();
    error = 0;
    UpdateFile file;
    if (!file.Open(path, UpdateFile::Mode::Read, error))
        return false;
    crypto_hash_sha256_state state;
    crypto_hash_sha256_init(&state);
    std::vector<unsigned char> buffer(256 * 1024);
    while (true)
    {
        size_t read = 0;
        if (!file.Read(buffer.data(), buffer.size(), read, error))
            return false;
        if (read == 0)
            break;
        crypto_hash_sha256_update(&state, buffer.data(), static_cast<unsigned long long>(read));
    }
    unsigned char digest[crypto_hash_sha256_BYTES];
    crypto_hash_sha256_final(&state, digest);
    static const char kHex[] = "0123456789abcdef";
    for (unsigned char byte : digest)
    {
        sha256.push_back(kHex[byte >> 4]);
        sha256.push_back(kHex[byte & 0x0F]);
    }
    return true;
}

namespace
{

std::string ProcessImage(pid_t pid)
{
#ifdef __APPLE__
    char path[PROC_PIDPATHINFO_MAXSIZE];
    const int length = proc_pidpath(pid, path, sizeof(path));
    return length > 0 ? std::string(path, static_cast<size_t>(length)) : std::string();
#else
    std::vector<char> path(4096);
    const std::string link = "/proc/" + std::to_string(pid) + "/exe";
    while (true)
    {
        const ssize_t length = readlink(link.c_str(), path.data(), path.size());
        if (length < 0)
            return std::string();
        if (static_cast<size_t>(length) < path.size())
        {
            std::string image(path.data(), static_cast<size_t>(length));
            const std::string deleted = " (deleted)";
            if (image.size() > deleted.size() && image.compare(image.size() - deleted.size(), deleted.size(), deleted) == 0)
                image.erase(image.size() - deleted.size());
            return image;
        }
        if (path.size() >= (1u << 20))
            return std::string();
        path.resize(path.size() * 2);
    }
#endif
}

std::vector<pid_t> AllProcesses()
{
    std::vector<pid_t> pids;
#ifdef __APPLE__
    std::vector<pid_t> buffer(4096);
    while (true)
    {
        const int count = proc_listallpids(buffer.data(), static_cast<int>(buffer.size() * sizeof(pid_t)));
        if (count <= 0)
            return pids;
        if (static_cast<size_t>(count) < buffer.size())
        {
            pids.assign(buffer.begin(), buffer.begin() + count);
            return pids;
        }
        buffer.resize(buffer.size() * 2);
    }
#else
    DIR* proc = opendir("/proc");
    if (proc == nullptr)
        return pids;
    while (dirent* entry = readdir(proc))
    {
        char* end = nullptr;
        const long pid = std::strtol(entry->d_name, &end, 10);
        if (end != entry->d_name && *end == '\0' && pid > 0)
            pids.push_back(static_cast<pid_t>(pid));
    }
    closedir(proc);
    return pids;
#endif
}

}

std::vector<RunningProcess> FindProcessesInFolder(const std::wstring& folder, DWORD excludePid)
{
    std::vector<RunningProcess> found;
    for (pid_t pid : AllProcesses())
    {
        if (pid <= 0 || static_cast<DWORD>(pid) == excludePid)
            continue;
        const std::string image = ProcessImage(pid);
        if (image.empty())
            continue;
        const std::wstring wide = SalWidePathFromPosix(image);
        if (IsPathInsideFolder(wide, folder))
            found.push_back({static_cast<DWORD>(pid), wide});
    }
    return found;
}

std::wstring ModuleFilePath(HMODULE module)
{
    if (module != NULL)
        return std::wstring();
#ifdef __APPLE__
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::vector<char> path(size + 1, '\0');
    if (_NSGetExecutablePath(path.data(), &size) != 0)
        return std::wstring();
    char* resolved = realpath(path.data(), nullptr);
    if (resolved == nullptr)
        return SalWidePathFromPosix(std::string(path.data()));
    const std::wstring wide = SalWidePathFromPosix(std::string(resolved));
    free(resolved);
    return wide;
#else
    const std::string image = ProcessImage(getpid());
    return image.empty() ? std::wstring() : SalWidePathFromPosix(image);
#endif
}

bool WaitForProcessesToExit(const std::vector<DWORD>& pids, DWORD timeoutMs)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    for (DWORD pid : pids)
    {
        while (kill(static_cast<pid_t>(pid), 0) == 0 || errno == EPERM)
        {
            if (std::chrono::steady_clock::now() >= deadline)
                return false;
            const timespec pause = {0, 50 * 1000 * 1000};
            nanosleep(&pause, nullptr);
        }
    }
    return true;
}

}
