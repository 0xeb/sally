// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PosixUpdateFileOps.h"

#include "../common/update/UpdatePlatform.h"
#include "PosixPath.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <algorithm>
#include <vector>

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

bool RenameNoReplace(const char* from, const char* to)
{
#if defined(__APPLE__)
    if (renamex_np(from, to, RENAME_EXCL) == 0)
        return true;
    if (errno != ENOTSUP && errno != EINVAL)
        return false;
#elif defined(SYS_renameat2)
    if (syscall(SYS_renameat2, AT_FDCWD, from, AT_FDCWD, to, 1u  ) == 0)
        return true;
    if (errno != ENOSYS && errno != EINVAL)
        return false;
#endif
    struct stat info;
    if (lstat(to, &info) == 0)
    {
        errno = EEXIST;
        return false;
    }
    return rename(from, to) == 0;
}

}

PathKind PosixUpdateFileOps::Query(const std::wstring& path)
{
    const DWORD attributes = UpdatePathAttributes(path);
    if (attributes == INVALID_FILE_ATTRIBUTES)
        return PathKind::Missing;
    return (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0 ? PathKind::Folder : PathKind::File;
}

bool PosixUpdateFileOps::List(const std::wstring& root, std::vector<std::wstring>& files,
                              std::vector<std::wstring>& folders, DWORD& error)
{
    files.clear();
    folders.clear();
    error = 0;
    std::vector<std::wstring> pending(1, std::wstring());
    while (!pending.empty())
    {
        const std::wstring relative = pending.back();
        pending.pop_back();
        std::string native;
        if (!Native(JoinPath(root, relative), native, error))
            return false;
        DIR* dir = opendir(native.c_str());
        if (dir == nullptr)
        {
            error = LastError();
            if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND)
            {
                error = 0;
                continue;
            }
            return false;
        }
        std::vector<std::wstring> subfolders;
        while (dirent* entry = readdir(dir))
        {
            const std::string name = entry->d_name;
            if (name == "." || name == "..")
                continue;
            const std::wstring wide = SalWidePathFromPosix(name);
            if (!IsRelativeNamePart(wide))
            {
                closedir(dir);
                error = ERROR_INVALID_NAME;
                return false;
            }
            const std::wstring child = ChildRelativeName(relative, wide);
            struct stat info;
            const std::string path = native + "/" + name;
            if (lstat(path.c_str(), &info) != 0)
                continue;
            if (S_ISDIR(info.st_mode))
            {
                folders.push_back(child);
                subfolders.push_back(child);
            }
            else if (S_ISLNK(info.st_mode))
            {
                struct stat target;
                if (stat(path.c_str(), &target) == 0 && S_ISDIR(target.st_mode))
                    folders.push_back(child);
                else
                    files.push_back(child);
            }
            else
            {
                files.push_back(child);
            }
        }
        closedir(dir);
        std::sort(subfolders.rbegin(), subfolders.rend());
        pending.insert(pending.end(), subfolders.begin(), subfolders.end());
    }
    error = 0;
    return true;
}

bool PosixUpdateFileOps::Rename(const std::wstring& from, const std::wstring& to, DWORD& error)
{
    std::string source;
    std::string target;
    if (!Native(from, source, error) || !Native(to, target, error))
        return false;
    if (RenameNoReplace(source.c_str(), target.c_str()))
        return true;
    error = LastError();
    return false;
}

bool PosixUpdateFileOps::Copy(const std::wstring& from, const std::wstring& to, DWORD& error)
{
    std::string source;
    std::string target;
    if (!Native(from, source, error) || !Native(to, target, error))
        return false;
    const int in = open(source.c_str(), O_RDONLY | O_CLOEXEC);
    if (in < 0)
    {
        error = LastError();
        return false;
    }
    struct stat info;
    if (fstat(in, &info) != 0)
    {
        error = LastError();
        close(in);
        return false;
    }
    if (S_ISDIR(info.st_mode))
    {
        error = ERROR_ACCESS_DENIED;
        close(in);
        return false;
    }
    const mode_t mode = static_cast<mode_t>((info.st_mode & 0777) | 0600);
    const int out = open(target.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, mode);
    if (out < 0)
    {
        error = LastError();
        close(in);
        return false;
    }
    std::vector<char> buffer(256 * 1024);
    bool ok = true;
    while (ok)
    {
        const ssize_t got = read(in, buffer.data(), buffer.size());
        if (got < 0 && errno == EINTR)
            continue;
        if (got <= 0)
        {
            ok = got == 0;
            break;
        }
        for (ssize_t done = 0; ok && done < got;)
        {
            const ssize_t put = write(out, buffer.data() + done, static_cast<size_t>(got - done));
            if (put < 0 && errno == EINTR)
                continue;
            ok = put > 0;
            done += put > 0 ? put : 0;
        }
    }
    ok = ok && fchmod(out, mode) == 0 && fsync(out) == 0;
    if (!ok)
        error = errno != 0 ? LastError() : ERROR_WRITE_FAULT;
    close(out);
    close(in);
    if (!ok)
        unlink(target.c_str());
    return ok;
}

bool PosixUpdateFileOps::RemoveFile(const std::wstring& path, DWORD& error)
{
    return DeleteUpdateFile(path, error);
}

bool PosixUpdateFileOps::CreateFolder(const std::wstring& path, DWORD& error)
{
    return CreateUpdateFolder(path, error);
}

bool PosixUpdateFileOps::RemoveFolder(const std::wstring& path, DWORD& error)
{
    std::string native;
    if (!Native(path, native, error))
        return false;
    if (rmdir(native.c_str()) == 0)
        return true;
    error = LastError();
    return false;
}

bool PosixUpdateFileOps::AppendLine(const std::wstring& path, const std::string& utf8Line, DWORD& error)
{
    std::string native;
    if (!Native(path, native, error))
        return false;
    const int fd = open(native.c_str(), O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0644);
    if (fd < 0)
    {
        error = LastError();
        return false;
    }
    const std::string line = utf8Line + "\r\n";
    bool ok = true;
    for (size_t done = 0; ok && done < line.size();)
    {
        const ssize_t put = write(fd, line.data() + done, line.size() - done);
        if (put < 0 && errno == EINTR)
            continue;
        ok = put > 0;
        done += put > 0 ? static_cast<size_t>(put) : 0;
    }
    ok = ok && fsync(fd) == 0;
    if (!ok)
        error = errno != 0 ? LastError() : ERROR_WRITE_FAULT;
    close(fd);
    return ok;
}

bool PosixUpdateFileOps::ReadText(const std::wstring& path, std::string& utf8, DWORD& error)
{
    utf8.clear();
    UpdateFile file;
    if (!file.Open(path, UpdateFile::Mode::Read, error))
        return false;
    uint64_t size = 0;
    if (!file.Size(size, error))
        return false;
    if (size >= 16 * 1024 * 1024)
    {
        error = ERROR_FILE_TOO_LARGE;
        return false;
    }
    utf8.resize(static_cast<size_t>(size));
    size_t read = 0;
    if (!file.Read(utf8.empty() ? nullptr : &utf8[0], utf8.size(), read, error))
        return false;
    if (read != utf8.size())
    {
        error = ERROR_HANDLE_EOF;
        return false;
    }
    return true;
}

}
