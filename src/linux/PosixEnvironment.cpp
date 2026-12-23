// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PosixPath.h"
#include "PosixSettingsServices.h"

#include <cerrno>
#include <climits>
#include <cwchar>
#include <cstdlib>
#include <mutex>
#include <pwd.h>
#include <string>
#include <unistd.h>
#include <vector>

#ifndef HOST_NAME_MAX
#define HOST_NAME_MAX 255
#endif

extern char** environ;

namespace
{
std::mutex g_environmentLock;

bool ValidName(const wchar_t* name) { return name != nullptr && name[0] != 0 && std::wcschr(name, L'=') == nullptr; }

class PosixEnvironment : public IEnvironment
{
public:
    EnvResult GetVariable(const wchar_t* name, std::wstring& value) override
    {
        if (name == nullptr)
            return EnvResult::Error(ERROR_INVALID_PARAMETER);
        std::lock_guard<std::mutex> guard(g_environmentLock);
        const char* found = ValidName(name) ? std::getenv(SalUtf8FromWide(name).c_str()) : nullptr;
        if (found == nullptr)
            return EnvResult::Error(ERROR_ENVVAR_NOT_FOUND);
        value = SalWideFromUtf8(found);
        return EnvResult::Ok();
    }

    EnvResult SetVariable(const wchar_t* name, const wchar_t* value) override
    {
        if (!ValidName(name))
            return EnvResult::Error(ERROR_INVALID_PARAMETER);
        std::lock_guard<std::mutex> guard(g_environmentLock);
        const std::string key = SalUtf8FromWide(name);
        const int result = value == nullptr ? unsetenv(key.c_str()) : setenv(key.c_str(), SalUtf8FromWide(value).c_str(), 1);
        return result == 0 ? EnvResult::Ok() : EnvResult::Error(SalWin32ErrorFromErrno(errno));
    }

    EnvResult GetTempPath(std::wstring& path) override
    {
        std::string dir;
        {
            std::lock_guard<std::mutex> guard(g_environmentLock);
            const char* tmp = std::getenv("TMPDIR");
            dir = tmp != nullptr && tmp[0] == '/' ? tmp : "/tmp";
        }
        if (dir.back() != '/')
            dir += '/';
        path = SalWidePathFromPosix(dir);
        return EnvResult::Ok();
    }

    EnvResult GetSystemDirectory(std::wstring& path) override
    {
        path.clear();
        return EnvResult::Error(ERROR_NOT_SUPPORTED);
    }

    EnvResult GetWindowsDirectory(std::wstring& path) override
    {
        path.clear();
        return EnvResult::Error(ERROR_NOT_SUPPORTED);
    }

    EnvResult GetCurrentDirectory(std::wstring& path) override
    {
        std::vector<char> buffer(PATH_MAX);
        for (;;)
        {
            if (getcwd(buffer.data(), buffer.size()) != nullptr)
            {
                path = SalWidePathFromPosix(buffer.data());
                return EnvResult::Ok();
            }
            if (errno != ERANGE)
                return EnvResult::Error(SalWin32ErrorFromErrno(errno));
            buffer.resize(buffer.size() * 2);
        }
    }

    EnvResult SetCurrentDirectory(const wchar_t* path) override
    {
        if (path == nullptr)
            return EnvResult::Error(ERROR_INVALID_PARAMETER);
        std::string native;
        if (!SalPosixPathFromWide(path, native))
            return EnvResult::Error(ERROR_PATH_NOT_FOUND);
        if (chdir(native.c_str()) != 0)
            return EnvResult::Error(errno == ENOENT ? ERROR_PATH_NOT_FOUND : SalWin32ErrorFromErrno(errno));
        return EnvResult::Ok();
    }

    EnvResult ExpandEnvironmentStrings(const wchar_t* source, std::wstring& expanded) override
    {
        if (source == nullptr)
            return EnvResult::Error(ERROR_INVALID_PARAMETER);
        std::wstring out;
        const std::wstring text(source);
        size_t pos = 0;
        while (pos < text.size())
        {
            const size_t open = text.find(L'%', pos);
            if (open == std::wstring::npos)
                break;
            const size_t close = text.find(L'%', open + 1);
            if (close == std::wstring::npos)
                break;
            out.append(text, pos, open - pos);
            std::wstring value;
            const std::wstring name = text.substr(open + 1, close - open - 1);
            if (!name.empty() && GetVariable(name.c_str(), value).success)
            {
                out += value;
                pos = close + 1;
            }
            else
            {
                out.append(text, open, close - open);
                pos = close;
            }
        }
        out.append(text, pos, std::wstring::npos);
        expanded.swap(out);
        return EnvResult::Ok();
    }

    EnvResult GetComputerName(std::wstring& name) override
    {
        char host[HOST_NAME_MAX + 1] = {};
        if (gethostname(host, sizeof(host) - 1) != 0)
            return EnvResult::Error(SalWin32ErrorFromErrno(errno));
        name = SalWideFromUtf8(host);
        return EnvResult::Ok();
    }

    EnvResult GetUserName(std::wstring& name) override
    {
        std::vector<char> buffer(16384);
        passwd entry;
        passwd* result = nullptr;
        if (getpwuid_r(geteuid(), &entry, buffer.data(), buffer.size(), &result) == 0 && result != nullptr)
        {
            name = SalWideFromUtf8(result->pw_name);
            return EnvResult::Ok();
        }
        std::wstring user;
        if (GetVariable(L"USER", user).success && !user.empty())
        {
            name = user;
            return EnvResult::Ok();
        }
        return EnvResult::Error(ERROR_NOT_FOUND);
    }

    EnvResult GetEnvironmentBlock(std::vector<std::wstring>& entries) override
    {
        entries.clear();
        std::lock_guard<std::mutex> guard(g_environmentLock);
        for (char** e = environ; e != nullptr && *e != nullptr; e++)
            entries.push_back(SalWideFromUtf8(*e));
        return EnvResult::Ok();
    }
};

PosixEnvironment g_posixEnvironment;
}

IEnvironment* GetPosixEnvironment() { return &g_posixEnvironment; }
