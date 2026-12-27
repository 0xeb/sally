// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "SftpFileSystem.h"
#include <istream>
#include <ostream>

namespace winscp {
struct CopyParam
{
    std::uint64_t resumeOffset = 0;
    // Exclusive creation prevents overwriting a destination without a decision.
    bool overwrite = false;
    bool textMode = false;
    std::string localEol = "\r\n", remoteEol = "\n";
    bool removeBom = false, removeCtrlZ = false;
    bool preserveReadOnly = false, preserveRights = false, ignorePermissionErrors = false;
    bool addExecuteDirectories = true, clearArchive = false, calculateSize = true;
    std::uint32_t remotePermissions = 0644;
};
// TTerminal transfer orchestration: bounded binary blocks, resumable offsets,
// acknowledged writes, progress and explicit cancellation. Adapters own local
// publication and conflict dialogs; these stream methods never claim atomicity.
class Terminal
{
public:
    explicit Terminal(SftpFileSystem& fs) : fs_(fs) {}
    std::uint64_t Download(const std::string&, std::ostream&, const CopyParam& = {}, const OperationContext& = {});
    std::uint64_t Upload(std::istream&, const std::string&, const CopyParam& = {}, const OperationContext& = {});
    // Adopts and closes an already opened remote handle, including on failure.
    std::uint64_t UploadToHandle(std::istream&, std::string handle, const CopyParam& = {}, const OperationContext& = {});
private: SftpFileSystem& fs_;
};
}
