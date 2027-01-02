// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Synchronizer.h"
#include "Transfers.h"
#include <algorithm>

namespace winscp {
namespace {
TreeEntry Entry(const std::string& path, const RemoteAttributes& attributes)
{ return {path, attributes.type, attributes.size.value_or(0), attributes.modified}; }
bool Equal(const std::optional<TreeEntry>& a, const std::optional<TreeEntry>& b)
{
    return a.has_value() == b.has_value() && (!a || (a->type == b->type && a->size == b->size &&
        a->modified.has_value() == b->modified.has_value() && (!a->modified ||
        (a->modified->seconds == b->modified->seconds && a->modified->nanoseconds == b->modified->nanoseconds))));
}

}
Synchronizer::Synchronizer(LocalFiles& local, SftpFileSystem& fs, std::string remoteRoot, const OperationContext& context)
    : local_(local), fs_(fs), remoteRoot_(fs.RealPath(remoteRoot, context)) {}
std::string Synchronizer::RemotePath(const std::string& path) const
{
    if (path.empty() || path.front() == '/' || path.find('\0') != std::string::npos)
        throw std::invalid_argument("Synchronization remote name is not relative");
    std::size_t start = 0;
    for (;;) {
        const auto end = path.find('/', start); const auto part = path.substr(start, end - start);
        if (part.empty() || part == "." || part == "..") throw std::invalid_argument("Synchronization remote name has invalid components");
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return remoteRoot_ + (remoteRoot_.back() == '/' ? "" : "/") + path;
}
std::optional<TreeEntry> Synchronizer::RemoteInfo(const std::string& path, const OperationContext& context)
{
    try { return Entry(path, fs_.ReadFile(RemotePath(path), false, context)); }
    catch (const SftpStatusError& error) { if (error.Code() == 2 || error.Code() == 10) return std::nullopt; throw; }
}
struct SynchronizeScanTask::State {
    LocalFiles& local;
    SftpFileSystem& fs;
    std::string root, directory;
    SynchronizeOptions options;
    std::vector<TreeEntry> entries[2];
    std::vector<std::string> pending[2]{{std::string()}, {std::string()}};
    std::unique_ptr<LocalFiles::DirectoryReader> localCursor;
    std::unique_ptr<SftpFileSystem::DirectoryReader> remoteCursor;
    std::vector<RemoteFile> batch;
    std::size_t batchIndex = 0;
    unsigned side = 0;
    std::uint64_t generation;
    std::unique_ptr<SynchronizeCollectTask> comparison;
    State(LocalFiles& files, SftpFileSystem& remote, std::string path, SynchronizeOptions settings, const OperationContext& context)
        : local(files), fs(remote), root(fs.RealPath(path, context)), options(std::move(settings)), generation(fs.Generation()) {}
    void Add(TreeEntry entry) {
        if (entries[side].size() >= 1000000 || std::count(entry.path.begin(), entry.path.end(), '/') > 256)
            throw std::runtime_error("Synchronization scan exceeded its bound");
        if (TemporaryTransferFile(entry.path.substr(entry.path.rfind('/') == std::string::npos ? 0 : entry.path.rfind('/') + 1))) return;
        if (entry.type == RemoteFileType::Directory && options.recurse) pending[side].push_back(entry.path);
        entries[side].push_back(std::move(entry));
    }
    bool Step(const OperationContext& context) {
        if (context.cancelled && context.cancelled()) throw OperationCancelled();
        if (generation != fs.Generation()) throw ConnectionError("Synchronization scan belongs to a previous SFTP connection");
        if (side == 2) {
            if (!comparison) comparison = std::make_unique<SynchronizeCollectTask>(std::move(entries[0]), std::move(entries[1]), options);
            return comparison->Step(context);
        }
        if (side == 0 && localCursor) {
            if (localCursor->Done()) localCursor.reset();
            else if (auto entry = localCursor->Next(context)) Add(std::move(*entry));
            return false;
        }
        if (side == 1 && remoteCursor) {
            if (batchIndex < batch.size()) {
                auto& file = batch[batchIndex++];
                auto entry = Entry(directory.empty() ? file.name : directory + '/' + file.name, file.attributes);
                entry.precisionNanoseconds = fs.Version() >= 4 ? 1 : 1000000000;
                Add(std::move(entry));
            } else if (remoteCursor->Done()) { remoteCursor.reset(); batch.clear(); }
            else { batch = remoteCursor->Next(context); batchIndex = 0; }
            return false;
        }
        if (pending[side].empty()) { ++side; return false; }
        directory = std::move(pending[side].back()); pending[side].pop_back();
        if (side == 0) localCursor = local.OpenDirectory(directory, context);
        else {
            auto path = root + (root.back() == '/' ? "" : "/") + directory;
            if (!directory.empty() && fs.ReadFile(path, false, context).type != RemoteFileType::Directory)
                throw std::runtime_error("Remote directory changed during scan");
            remoteCursor = fs.OpenDirectory(path, context);
        }
        return false;
    }
};
SynchronizeScanTask::SynchronizeScanTask(LocalFiles& local, SftpFileSystem& remote, std::string root,
    SynchronizeOptions options, const OperationContext& context)
    : state_(std::make_unique<State>(local, remote, std::move(root), std::move(options), context)) {}
SynchronizeScanTask::~SynchronizeScanTask() = default;
bool SynchronizeScanTask::Step(const OperationContext& context) { return state_->Step(context); }
const std::vector<SynchronizeItem>& SynchronizeScanTask::Items() const noexcept {
    static const std::vector<SynchronizeItem> empty;
    return state_->comparison ? state_->comparison->Items() : empty;
}
std::vector<SynchronizeItem> Synchronizer::Collect(const SynchronizeOptions& options, const OperationContext& context)
{
    SynchronizeScanTask task(local_, fs_, remoteRoot_, options, context);
    while (!task.Step(context)) {} return task.Items();
}
std::unique_ptr<SynchronizeApplyTask> Synchronizer::BeginApply(std::vector<SynchronizeItem> checklist)
{
    const auto generation = fs_.Generation();
    SynchronizeOperations operations;
    operations.readLocal = [this](const std::string& path) { return local_.ReadFile(path); };
    operations.readRemoteWithContext = [this, generation](const std::string& path, const OperationContext& context) {
        if (generation != fs_.Generation()) throw ConnectionError("Synchronization apply belongs to a previous SFTP connection");
        return RemoteInfo(path, context);
    };
    operations.beginExecute = [this](const SynchronizeItem& item, const OperationContext& context) -> SynchronizeOperations::Step {
        const bool upload = item.action == SynchronizeAction::UploadNew || item.action == SynchronizeAction::UploadUpdate;
        const bool download = item.action == SynchronizeAction::DownloadNew || item.action == SynchronizeAction::DownloadUpdate;
        if ((upload || download) && (upload ? item.local->type : item.remote->type) == RemoteFileType::Regular) {
            TransferOptions options; options.existing = (item.local && item.remote) ? TransferDecision::Overwrite : TransferDecision::Ask;
            options.validate = [item, upload](const TreeEntry& source, const std::optional<TreeEntry>& destination) {
                if (!Equal(upload ? item.local : item.remote, source) || !Equal(upload ? item.remote : item.local, destination))
                    throw std::runtime_error("Synchronization input changed since preview: " + item.path);
            };
            const auto from = upload ? item.local->path : item.remote->path;
            const auto to = upload ? (item.remote ? item.remote->path : item.path) : (item.local ? item.local->path : item.path);
            auto task = std::make_shared<TransferTask>(local_, fs_, remoteRoot_, std::vector<std::string>{from}, upload,
                std::move(options), context, std::vector<std::string>{to});
            return [task](const OperationContext& operation) { return task->Step(operation); };
        }
        return [this, item](const OperationContext& operation) { Execute(item, operation); return true; };
    };
    return std::make_unique<SynchronizeApplyTask>(std::move(checklist), std::move(operations));
}
SynchronizeReport Synchronizer::Apply(const std::vector<SynchronizeItem>& checklist, const OperationContext& context)
{
    auto task = BeginApply(checklist); while (!task->Step(context)) {} return task->Report();
}
void Synchronizer::Execute(const SynchronizeItem& item, const OperationContext& context)
{
    const auto localPath = item.local ? item.local->path : item.path;
    const auto remotePath = item.remote ? item.remote->path : item.path;
    const auto remote = RemotePath(remotePath);
    switch (item.action) {
    case SynchronizeAction::UploadNew:
    case SynchronizeAction::UploadUpdate: {
        if (item.local->type == RemoteFileType::Directory) { fs_.CreateDirectory(remote, context); return; }
        throw std::logic_error("File uploads must use stepped synchronization execution");
    }
    case SynchronizeAction::DownloadNew:
    case SynchronizeAction::DownloadUpdate: {
        if (item.remote->type == RemoteFileType::Directory) { local_.CreateDirectory(localPath); return; }
        throw std::logic_error("File downloads must use stepped synchronization execution");
    }
    case SynchronizeAction::DeleteLocal: local_.Remove(localPath); return;
    case SynchronizeAction::DeleteRemote:
        if (item.remote->type == RemoteFileType::Directory) fs_.RemoveDirectory(remote, context);
        else fs_.DeleteFile(remote, context);
        return;
    case SynchronizeAction::UploadTimestamp: {
        RemoteAttributes attributes; attributes.modified = item.local->modified;
        if (fs_.Version() < 4) {
            attributes.modified->nanoseconds = 0;
            const auto current = fs_.ReadFile(remote, false, context);
            attributes.accessed = current.accessed.value_or(*attributes.modified);
        }
        fs_.SetAttributes(remote, attributes, context); return;
    }
    case SynchronizeAction::DownloadTimestamp: local_.SetModified(localPath, item.remote->modified.value()); return;
    case SynchronizeAction::Conflict: throw std::runtime_error("Unresolved synchronization conflict");
    }
}
}
