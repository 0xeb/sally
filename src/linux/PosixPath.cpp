// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PosixPath.h"

#include <cerrno>
#include <cstring>

namespace
{
void AppendUtf8(std::string& out, unsigned c)
{
    if (c >= 0xDC80 && c <= 0xDCFF)
    {
        out += char(c - 0xDC00);
        return;
    }
    if (c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF))
        c = 0xFFFD;
    if (c < 0x80)
        out += char(c);
    else if (c < 0x800)
    {
        out += char(0xC0 | (c >> 6));
        out += char(0x80 | (c & 0x3F));
    }
    else if (c < 0x10000)
    {
        out += char(0xE0 | (c >> 12));
        out += char(0x80 | ((c >> 6) & 0x3F));
        out += char(0x80 | (c & 0x3F));
    }
    else
    {
        out += char(0xF0 | (c >> 18));
        out += char(0x80 | ((c >> 12) & 0x3F));
        out += char(0x80 | ((c >> 6) & 0x3F));
        out += char(0x80 | (c & 0x3F));
    }
}

}

std::string SalUtf8FromWide(const wchar_t* text)
{
    std::string out;
    for (; text != nullptr && *text != 0; text++)
        AppendUtf8(out, unsigned(*text));
    return out;
}

std::string SalUtf8FromWide(const std::wstring& text) { return SalUtf8FromWide(text.c_str()); }

std::wstring SalWideFromUtf8(const char* text)
{
    std::wstring out;
    const unsigned char* p = reinterpret_cast<const unsigned char*>(text);
    while (p != nullptr && *p != 0)
    {
        const unsigned lead = *p;
        int more = 0;
        unsigned c = lead, minimum = 0;
        if (lead >= 0xF0 && lead <= 0xF4)
            more = 3, c &= 0x07, minimum = 0x10000;
        else if (lead >= 0xE0 && lead <= 0xEF)
            more = 2, c &= 0x0F, minimum = 0x800;
        else if (lead >= 0xC2 && lead <= 0xDF)
            more = 1, c &= 0x1F, minimum = 0x80;
        else if (lead >= 0x80)
        {
            out += wchar_t(0xDC00 + lead);
            p++;
            continue;
        }
        int got = 0;
        for (; got < more && (p[1 + got] & 0xC0) == 0x80; got++)
            c = (c << 6) | (p[1 + got] & 0x3F);
        if (got != more || c < minimum || c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF))
        {
            out += wchar_t(0xDC00 + lead);
            p++;
            continue;
        }
        out += wchar_t(c);
        p += 1 + more;
    }
    return out;
}

std::wstring SalWideFromUtf8(const std::string& text) { return SalWideFromUtf8(text.c_str()); }

bool SalIsWindowsShapedPath(const wchar_t* path)
{
    if (path == nullptr || path[0] == 0)
        return false;
    const wchar_t c0 = path[0], c1 = path[1];
    if ((c0 == L'\\' && c1 == L'\\') || (c0 == L'/' && c1 == L'/' && path[2] == L'?' && path[3] == L'/'))
        return true;
    const bool letter = (c0 >= L'A' && c0 <= L'Z') || (c0 >= L'a' && c0 <= L'z');
    return letter && c1 == L':' && (path[2] == 0 || path[2] == L'\\' || path[2] == L'/');
}

bool SalPosixPathFromWide(const wchar_t* path, std::string& posixPath)
{
    posixPath.clear();
    if (path == nullptr || SalIsWindowsShapedPath(path))
        return false;
    posixPath = SalUtf8FromWide(path);
#ifdef SAL_POSIX_PLUGIN
    for (char& c : posixPath)
        if (c == '\\')
            c = '/';
#endif
    return true;
}

std::wstring SalWidePathFromPosix(const char* posixPath) { return SalWideFromUtf8(posixPath); }

std::wstring SalWidePathFromPosix(const std::string& posixPath) { return SalWidePathFromPosix(posixPath.c_str()); }

DWORD SalWin32ErrorFromErrno(int error)
{
    switch (error)
    {
    case 0: return ERROR_SUCCESS;
    case ENOENT: return ERROR_FILE_NOT_FOUND;
    case ENOTDIR: return ERROR_PATH_NOT_FOUND;
    case EACCES:
    case EPERM: return ERROR_ACCESS_DENIED;
    case EEXIST: return ERROR_ALREADY_EXISTS;
    case ENOTEMPTY: return ERROR_DIR_NOT_EMPTY;
    case EISDIR: return ERROR_DIRECTORY;
    case EXDEV: return ERROR_NOT_SAME_DEVICE;
    case EROFS: return ERROR_WRITE_PROTECT;
    case EIO: return ERROR_NOT_READY;
    case ENOSPC:
    case EDQUOT: return ERROR_DISK_FULL;
    case ENAMETOOLONG: return ERROR_FILENAME_EXCED_RANGE;
    case EMFILE:
    case ENFILE: return ERROR_TOO_MANY_OPEN_FILES;
    case EBUSY:
    case ETXTBSY: return ERROR_BUSY;
    case EBADF: return ERROR_INVALID_HANDLE;
    case EINVAL: return ERROR_INVALID_PARAMETER;
    case ENOMEM: return ERROR_NOT_ENOUGH_MEMORY;
    case ELOOP: return ERROR_CANT_RESOLVE_FILENAME;
    case ENOSYS:
    case EOPNOTSUPP: return ERROR_NOT_SUPPORTED;
    case ECANCELED: return ERROR_CANCELLED;
    default: return ERROR_INVALID_FUNCTION;
    }
}

namespace
{
const long long EpochDifference = 116444736000000000LL;
}

FILETIME SalFileTimeFromTimespec(const timespec& time)
{
    const unsigned long long ticks =
        (unsigned long long)((long long)time.tv_sec * 10000000LL + time.tv_nsec / 100 + EpochDifference);
    FILETIME ft;
    ft.dwLowDateTime = DWORD(ticks & 0xFFFFFFFFu);
    ft.dwHighDateTime = DWORD(ticks >> 32);
    return ft;
}

timespec SalTimespecFromFileTime(const FILETIME& time)
{
    const long long ticks = (long long)(((unsigned long long)time.dwHighDateTime << 32) | time.dwLowDateTime) -
                            EpochDifference;
    timespec ts;
    ts.tv_sec = time_t(ticks / 10000000LL);
    ts.tv_nsec = long((ticks % 10000000LL) * 100);
    if (ts.tv_nsec < 0)
    {
        ts.tv_sec -= 1;
        ts.tv_nsec += 1000000000L;
    }
    return ts;
}

DWORD SalAttributesFromStat(const struct stat& info, const char* name, const struct stat* linkInfo)
{
    DWORD attributes = 0;
    if (S_ISDIR(info.st_mode))
        attributes |= FILE_ATTRIBUTE_DIRECTORY;
    else
        attributes |= FILE_ATTRIBUTE_ARCHIVE;
    if ((info.st_mode & S_IWUSR) == 0)
        attributes |= FILE_ATTRIBUTE_READONLY;
    if (name != nullptr)
    {
        const char* base = std::strrchr(name, '/');
        base = base != nullptr ? base + 1 : name;
        if (base[0] == '.' && std::strcmp(base, ".") != 0 && std::strcmp(base, "..") != 0)
            attributes |= FILE_ATTRIBUTE_HIDDEN;
    }
    if (linkInfo != nullptr && S_ISLNK(linkInfo->st_mode))
        attributes |= FILE_ATTRIBUTE_REPARSE_POINT;
    return attributes;
}
