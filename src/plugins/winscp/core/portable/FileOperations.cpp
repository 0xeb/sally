// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "FileOperations.h"
#include <algorithm>

namespace winscp {
FileOperations::FileOperations(SftpFileSystem& fs, std::string directory)
    : fs_(fs), directory_(std::move(directory))
{
    if (directory_.empty() || directory_.front() != '/' || directory_.find('\0') != std::string::npos)
        throw std::invalid_argument("Remote operation requires an absolute directory");
    while (directory_.size() > 1 && directory_.back() == '/') directory_.pop_back();
}
void FileOperations::Name(const std::string& name)
{
    if (name.empty() || name == "." || name == ".." || name.find('/') != std::string::npos || name.find('\0') != std::string::npos)
        throw std::invalid_argument("Enter a single remote file or directory name");
}
std::string FileOperations::Path(const std::string& name) const
{ return directory_ + (directory_ == "/" ? "" : "/") + name; }
void FileOperations::CreateDirectory(const std::string& name, const OperationContext& context)
{ Name(name); fs_.CreateDirectory(Path(name), context); }
void FileOperations::Rename(const std::string& from, const std::string& to, const OperationContext& context)
{ Name(from); Name(to); if (from != to) fs_.Rename(Path(from), Path(to), false, context); }
void FileOperations::Delete(const std::vector<std::string>& names, const OperationContext& context)
{
    RemoteMutationTask task(fs_, directory_, names, context); while (!task.Step(context)) {}
}
TransferStats FileOperations::TransferWithin(const std::vector<std::string>& names, const std::string& targetDirectory,
    const TransferOptions& options, const OperationContext& context)
{
    RemoteTransferTask task(fs_, directory_, names, targetDirectory, options, context);
    while (!task.Step(context)) {}
    return task.Stats();
}
MetadataStats FileOperations::ChangeAttributes(const std::vector<std::string>& names, const RemoteAttributes& changes,
    bool recursive, bool directoryExecute, const OperationContext& context)
{
    RemoteMutationTask task(fs_, directory_, names, changes, recursive, directoryExecute, context);
    while (!task.Step(context)) {}
    return task.Stats();
}
}
