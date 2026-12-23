// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PosixPath.h"
#include "PosixSettingsServices.h"

#include <cerrno>
#include <climits>
#include <cstdlib>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace
{
bool IsExecutableFile(const std::string& path)
{
    struct stat info;
    return stat(path.c_str(), &info) == 0 && S_ISREG(info.st_mode) && access(path.c_str(), X_OK) == 0;
}

class PosixExecutableLocator : public IExecutableLocator
{
public:
    ExecutableLocationResult FindOnPath(const wchar_t* executable, ExecutableLocation& location) override
    {
        location = ExecutableLocation{};
        if (executable == nullptr || executable[0] == L'\0')
            return ExecutableLocationResult::Error(ERROR_INVALID_PARAMETER);
        std::string name;
        if (!SalPosixPathFromWide(executable, name))
            return ExecutableLocationResult::Error(ERROR_PATH_NOT_FOUND);

        std::string found;
        if (name.find('/') != std::string::npos)
        {
            if (IsExecutableFile(name))
                found = name;
        }
        else
        {
            const char* path = std::getenv("PATH");
            const std::string dirs = path != nullptr ? path : "/usr/local/bin:/usr/bin:/bin";
            size_t start = 0;
            while (found.empty() && start <= dirs.size())
            {
                size_t end = dirs.find(':', start);
                if (end == std::string::npos)
                    end = dirs.size();
                std::string dir = dirs.substr(start, end - start);
                start = end + 1;
                if (dir.empty())
                    dir = ".";
                const std::string candidate = dir + "/" + name;
                if (IsExecutableFile(candidate))
                    found = candidate;
            }
        }
        if (found.empty())
            return ExecutableLocationResult::Error(ERROR_FILE_NOT_FOUND);

        char resolved[PATH_MAX];
        if (found[0] != '/' && realpath(found.c_str(), resolved) != nullptr)
            found = resolved;
        location.executablePath = SalWidePathFromPosix(found);
        if (realpath(found.c_str(), resolved) != nullptr)
            location.targetPath = SalWidePathFromPosix(resolved);
        else
        {
            location.kind = ExecutableLocationKind::Unresolved;
            location.targetPath.clear();
        }
        return ExecutableLocationResult::Ok();
    }
};

PosixExecutableLocator g_posixExecutableLocator;
}

IExecutableLocator* GetPosixExecutableLocator() { return &g_posixExecutableLocator; }
