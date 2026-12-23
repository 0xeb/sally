// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "common/FolderTreeService.h"
#include "common/DiskListing.h"
#include "common/PathModel.h"
#include "PosixFileServices.h"
#include "PosixPath.h"
#include "PosixVolumes.h"

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace sally::tree
{
    namespace
    {
        class PosixTreeReader final : public DirectoryReader
        {
        public:
            Listing Read(const Request& request, const std::atomic<bool>& cancelled) override
            {
                Listing result;
                result.Identity = request;
                std::string path;
                if (!IsLocalSyntax(request.Path) || !SalPosixPathFromWide(request.Path.c_str(), path))
                {
                    result.Error = ERROR_INVALID_NAME;
                    return result;
                }
                if (cancelled.load())
                {
                    result.Cancelled = true;
                    return result;
                }
                if (!SalTreeMountIsLocal(path))
                {
                    result.Error = ERROR_NOT_SUPPORTED;
                    return result;
                }
                std::unique_ptr<char, decltype(&std::free)> resolved(realpath(path.c_str(), nullptr), &std::free);
                if (!resolved)
                {
                    result.Error = SalWin32ErrorFromErrno(errno);
                    return result;
                }
                if (path != resolved.get() && !SalTreeMountIsLocal(resolved.get()))
                {
                    result.Error = ERROR_NOT_SUPPORTED;
                    return result;
                }
                struct stat target{};
                if (stat(path.c_str(), &target) != 0)
                {
                    result.Error = SalWin32ErrorFromErrno(errno);
                    return result;
                }
                if (!S_ISDIR(target.st_mode))
                {
                    result.Error = ERROR_DIRECTORY;
                    return result;
                }
                for (auto parent = path; parent != "/";)
                {
                    parent.resize((std::max)(std::size_t{1}, parent.rfind('/')));
                    struct stat ancestor{};
                    if (stat(parent.c_str(), &ancestor) != 0)
                    {
                        result.Error = SalWin32ErrorFromErrno(errno);
                        return result;
                    }
                    if (ancestor.st_dev == target.st_dev && ancestor.st_ino == target.st_ino)
                    {
                        result.Error = SalWin32ErrorFromErrno(ELOOP);
                        return result;
                    }
                }
                result.ChildrenCasePolicy = ChildNameCasePolicy::Unknown;
                if (request.ValidateOnly)
                {
                    const int fd = open(path.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
                    if (fd < 0)
                        result.Error = SalWin32ErrorFromErrno(errno);
                    else
                        close(fd);
                    return result;
                }
                auto disk = ListDiskDirectory(PathJoin(PathFlavor::Posix, request.Path, L"*"), *GetPosixFileSystem(),
                                              request.Generation, [&]
                                              { return cancelled.load(); });
                result.Error = disk.osError;
                result.Cancelled = cancelled.load() || disk.status == DiskListingStatus::Cancelled;
                if (result.Cancelled || disk.status == DiskListingStatus::Failed)
                    return result;
                for (auto& item : disk.entries)
                {
                    FileEnumEntry entry{std::move(item.name), item.size, item.creationTime, item.lastAccessTime,
                                        item.lastWriteTime, item.attributes, item.reparseTag};
                    if (entry.name != L"." && entry.name != L".." &&
                        (request.Files ? request.IncludeDirectories || !entry.IsDirectory() : entry.IsDirectory()))
                        result.Entries.push_back(std::move(entry));
                }
                return result;
            }
        };
    }

    bool IsLocalTreeLocation(const std::wstring& path)
    {
        std::string native;
        return IsLocalSyntax(path) && SalPosixPathFromWide(path.c_str(), native) && SalTreeMountIsLocal(native);
    }

    std::shared_ptr<DirectoryReader> MakePosixTreeReader()
    {
        return std::make_shared<PosixTreeReader>();
    }
}
