// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "../common/IModuleLoader.h"
#include "../common/IPathService.h"
#include "PosixFileServices.h"
#include "PosixPath.h"
#include "../common/PathModel.h"

#include <cerrno>
#include <climits>
#include <cwchar>
#include <cstdlib>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

namespace
{
constexpr PathFlavor kPosix = PathFlavor::Posix;

std::wstring CurrentDirectory()
{
    char* cwd = getcwd(nullptr, 0);
    if (cwd == nullptr)
        return std::wstring();
    std::wstring wide = SalWidePathFromPosix(cwd);
    free(cwd);
    return wide;
}

bool FullPath(const wchar_t* input, std::wstring& out)
{
    if (SalIsWindowsShapedPath(input))
        return false;
    std::wstring path(input);
    if (!PathIsAbsolute(kPosix, path))
    {
        const std::wstring cwd = CurrentDirectory();
        if (cwd.empty())
            return false;
        path = PathJoin(kPosix, cwd, path);
    }
    const bool trailing = path.size() > 1 && path.back() == L'/';
    std::vector<std::wstring> parts;
    size_t start = 1;
    while (start <= path.size())
    {
        size_t end = path.find(L'/', start);
        if (end == std::wstring::npos)
            end = path.size();
        const std::wstring part = path.substr(start, end - start);
        if (part == L"..")
        {
            if (!parts.empty())
                parts.pop_back();
        }
        else if (!part.empty() && part != L".")
            parts.push_back(part);
        start = end + 1;
    }
    out = L"/";
    for (size_t i = 0; i < parts.size(); i++)
    {
        if (i != 0)
            out += L'/';
        out += parts[i];
    }
    if (trailing && !parts.empty())
        out += L'/';
    return true;
}

bool HasWildcardInFinalComponent(const std::wstring& path)
{
    const size_t separator = path.find_last_of(L'/');
    return path.find_first_of(L"*?", separator == std::wstring::npos ? 0 : separator + 1) != std::wstring::npos;
}

int HexValue(wchar_t c)
{
    if (c >= L'0' && c <= L'9')
        return c - L'0';
    if (c >= L'a' && c <= L'f')
        return c - L'a' + 10;
    if (c >= L'A' && c <= L'F')
        return c - L'A' + 10;
    return -1;
}

class PosixPathService : public IPathService
{
public:
    PathResult PrepareForIo(const wchar_t* path, std::wstring& outPath) override
    {
        if (path == nullptr || path[0] == 0)
            return PathResult::Error(ERROR_INVALID_PARAMETER);
        std::wstring full;
        if (!FullPath(path, full))
            return PathResult::Error(ERROR_PATH_NOT_FOUND);
        std::string native;
        if (!SalPosixPathFromWide(full.c_str(), native))
            return PathResult::Error(ERROR_PATH_NOT_FOUND);
        outPath.swap(full);
        return PathResult::Ok();
    }

    PathResult PrepareEnumerationPattern(const wchar_t* path, const wchar_t* pattern, std::wstring& outPath) override
    {
        if (path == nullptr || path[0] == 0)
            return PathResult::Error(ERROR_INVALID_PARAMETER);
        std::wstring combined(path);
        if (!HasWildcardInFinalComponent(combined))
            combined = PathJoin(kPosix, combined, pattern != nullptr && pattern[0] != 0 ? pattern : L"*");
        const size_t separator = combined.find_last_of(L'/');
        const std::wstring leaf = combined.substr(separator == std::wstring::npos ? 0 : separator + 1);
        const std::wstring directory = separator == std::wstring::npos ? L"." : separator == 0 ? L"/" : combined.substr(0, separator);
        std::wstring prepared;
        const PathResult result = PrepareForIo(directory.c_str(), prepared);
        if (!result.success)
            return result;
        outPath = PathJoin(kPosix, prepared, leaf);
        return PathResult::Ok();
    }

    PathResult GetCurrentDirectory(std::wstring& outPath) override
    {
        const std::wstring cwd = CurrentDirectory();
        if (cwd.empty())
            return PathResult::Error(SalWin32ErrorFromErrno(errno));
        outPath = cwd;
        return PathResult::Ok();
    }

    PathResult GetModuleFileName(HMODULE module, std::wstring& outPath) override
    {
        if (module != nullptr)
        {
            std::wstring loaded;
            if (SalGetModulePath(module, loaded))
                return GetFullPathName(loaded.c_str(), outPath);
            if (module != GetPosixModuleLoader()->GetLoaded(nullptr))
                return PathResult::Error(ERROR_MOD_NOT_FOUND);
        }
#ifdef __APPLE__
        uint32_t size = 0;
        _NSGetExecutablePath(nullptr, &size);
        std::vector<char> path(size + 1);
        char real[PATH_MAX];
        if (_NSGetExecutablePath(path.data(), &size) != 0 || realpath(path.data(), real) == nullptr)
            return PathResult::Error(SalWin32ErrorFromErrno(errno != 0 ? errno : ENOENT));
        outPath = SalWidePathFromPosix(real);
        return PathResult::Ok();
#endif
        std::vector<char> buffer(256);
        for (;;)
        {
            const ssize_t n = readlink("/proc/self/exe", buffer.data(), buffer.size());
            if (n < 0)
                return PathResult::Error(SalWin32ErrorFromErrno(errno));
            if (size_t(n) < buffer.size())
            {
                outPath = SalWidePathFromPosix(std::string(buffer.data(), size_t(n)));
                return PathResult::Ok();
            }
            buffer.resize(buffer.size() * 2);
        }
    }

    PathResult GetTempPath(std::wstring& outPath) override
    {
        const char* tmp = std::getenv("TMPDIR");
        struct stat info;
        std::string directory = tmp != nullptr && tmp[0] == '/' && stat(tmp, &info) == 0 && S_ISDIR(info.st_mode) ? tmp : "/tmp";
        std::wstring wide = SalWidePathFromPosix(directory);
        if (wide.back() != L'/')
            wide.push_back(L'/');
        outPath.swap(wide);
        return PathResult::Ok();
    }

    PathResult GetFullPathName(const wchar_t* inputPath, std::wstring& outPath) override
    {
        if (inputPath == nullptr || inputPath[0] == 0)
            return PathResult::Error(ERROR_INVALID_PARAMETER);
        std::wstring full;
        if (!FullPath(inputPath, full))
            return PathResult::Error(ERROR_PATH_NOT_FOUND);
        outPath.swap(full);
        return PathResult::Ok();
    }

    PathResult QueryShortPath(const wchar_t* path, std::wstring& outPath) override
    {
        std::string native;
        struct stat info;
        if (path == nullptr || !SalPosixPathFromWide(path, native))
            return PathResult::Error(ERROR_PATH_NOT_FOUND);
        if (stat(native.c_str(), &info) != 0)
            return PathResult::Error(ERROR_FILE_NOT_FOUND);
        outPath = path;
        return PathResult::Ok();
    }

    PathResult QueryPathFromFileUrl(const wchar_t* url, std::wstring& outPath) override
    {
        if (url == nullptr)
            return PathResult::Error(ERROR_INVALID_PARAMETER);
        std::wstring rest(url);
        std::wstring scheme = rest.substr(0, 7);
        for (wchar_t& c : scheme)
            c = wchar_t(ToLowerAscii(c));
        if (scheme != L"file://")
            return PathResult::Error(ERROR_BAD_PATHNAME);
        rest.erase(0, 7);
        if (rest.compare(0, 9, L"localhost") == 0)
            rest.erase(0, 9);
        if (rest.empty() || rest[0] != L'/')
            return PathResult::Error(ERROR_BAD_PATHNAME);
        std::string bytes;
        for (size_t i = 0; i < rest.size(); i++)
        {
            if (rest[i] == L'%' && i + 2 < rest.size() && HexValue(rest[i + 1]) >= 0 && HexValue(rest[i + 2]) >= 0)
            {
                bytes += char(HexValue(rest[i + 1]) * 16 + HexValue(rest[i + 2]));
                i += 2;
            }
            else
                bytes += SalUtf8FromWide(rest.substr(i, 1));
        }
        outPath = SalWidePathFromPosix(bytes);
        return PathResult::Ok();
    }

    PathResult ParseIconLocation(std::wstring& location, int* iconIndex) override
    {
        if (iconIndex == nullptr)
            return PathResult::Error(ERROR_INVALID_PARAMETER);
        *iconIndex = 0;
        const size_t comma = location.find_last_of(L',');
        if (comma != std::wstring::npos)
        {
            const std::wstring number = location.substr(comma + 1);
            wchar_t* end = nullptr;
            const long value = std::wcstol(number.c_str(), &end, 10);
            if (end != number.c_str())
            {
                *iconIndex = int(value);
                location.erase(comma);
            }
        }
        while (!location.empty() && location.back() == L' ')
            location.pop_back();
        if (location.size() >= 2 && location.front() == L'"' && location.back() == L'"')
            location = location.substr(1, location.size() - 2);
        return PathResult::Ok();
    }

private:
    static wchar_t ToLowerAscii(wchar_t c) { return c >= L'A' && c <= L'Z' ? wchar_t(c + 32) : c; }
};

PosixPathService g_posixPathService;
}

IPathService* GetPosixPathService() { return &g_posixPathService; }
