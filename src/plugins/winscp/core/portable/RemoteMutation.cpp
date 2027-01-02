// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "FileOperations.h"
#include <set>
namespace winscp {
namespace {
void Name(const std::string& name) {
    StrictUtf8Path(name);
    if (name.empty() || name == "." || name == ".." || name.find('/') != name.npos) throw std::invalid_argument("Remote mutation requires single-component names");
}
std::string Child(const std::string& root, const std::string& name) { return root + (root.back() == '/' ? "" : "/") + name; }
bool Specified(const RemoteToken& token) { return token.id.has_value() || !token.name.empty(); }
}
struct RemoteMutationTask::State {
    struct Walk { std::unique_ptr<SftpFileSystem::DirectoryReader> reader; std::vector<RemoteFile> packet; std::size_t at = 0; };
    struct Work {
        std::string path, parent; unsigned depth = 0; std::size_t selected = 0; bool top = false, finish = false;
        std::shared_ptr<Walk> walk{};
    };
    SftpFileSystem& fs; const std::uint64_t generation;
    std::optional<RemoteAttributes> changes; bool recursive, directoryExecute;
    MetadataStats stats; std::vector<TransferItemResult> items; std::vector<Work> pending;
    std::uint64_t visited = 0; std::size_t selected = 0; std::string path;
    State(SftpFileSystem& remote, std::string root, const std::vector<std::string>& names, std::optional<RemoteAttributes> attributes,
        bool recurse, bool execute, const OperationContext& context)
        : fs(remote), generation(remote.Generation()), changes(std::move(attributes)), recursive(recurse), directoryExecute(execute) {
        if (root.empty() || root.front() != '/' || root.find('\0') != root.npos) throw std::invalid_argument("Remote mutation requires an absolute root");
        if (changes && (changes->size || changes->acl || changes->bits || changes->created || !changes->extensions.empty()))
            throw std::invalid_argument("These remote metadata fields cannot be changed by this operation");
        std::set<std::string> selectedNames;
        for (const auto& name : names) { Name(name); if (!selectedNames.insert(name).second) throw std::invalid_argument("Remote mutation selection contains duplicate names"); }
        if (names.empty()) return;
        root = fs.RealPath(root, context); CheckDirectory(root, context);
        for (const auto& name : names) items.push_back({name, TransferItemState::Pending, {}});
        for (auto at = names.size(); at > 0; --at) pending.push_back({Child(root, names[at-1]), root, 0, at-1, true});
    }
    void CheckDirectory(const std::string& directory, const OperationContext& context) {
        if (fs.RealPath(directory, context) != directory || fs.ReadFile(directory, false, context).type != RemoteFileType::Directory)
            throw ConnectionError("Remote mutation parent changed or became a symbolic link: " + directory);
    }
    void Result(TransferItemState result, const std::string& error = {}) {
        if (items.empty()) return;
        auto& item = items.at(selected); item.state = result; item.error = error;
    }
    void Progress(const OperationContext& context) {
        if (context.progress) context.progress(stats.updated);
        if (context.transferProgress) context.transferProgress({path, 0, 0, stats.updated, {}, false, OperationContext::ProgressUnit::Items});
    }
    void Apply(const Work& work, const RemoteAttributes& current, const OperationContext& context) {
        if (!changes) {
            if (current.type == RemoteFileType::Directory) fs.RemoveDirectory(path, context); else fs.DeleteFile(path, context);
            ++stats.updated;
        } else if (current.type == RemoteFileType::Symlink) {
            ++stats.skippedLinks; if (work.top) Result(TransferItemState::Skipped); return;
        } else {
            auto attributes = *changes;
            if (Specified(attributes.owner) && !Specified(attributes.group)) attributes.group = current.group;
            if (Specified(attributes.group) && !Specified(attributes.owner)) attributes.owner = current.owner;
            if (Specified(attributes.owner) != Specified(attributes.group)) throw std::runtime_error("The server omitted the ownership field needed to preserve its unchanged value");
            if (fs.Version() < 4) {
                if (attributes.modified && !attributes.accessed) attributes.accessed = current.accessed.value_or(*attributes.modified);
                if (attributes.accessed && !attributes.modified) attributes.modified = current.modified.value_or(*attributes.accessed);
            }
            if (attributes.permissions && directoryExecute && current.type == RemoteFileType::Directory) *attributes.permissions |= (*attributes.permissions & 0444) >> 2;
            if (attributes.permissions || Specified(attributes.owner) || Specified(attributes.group) || attributes.modified || attributes.accessed) {
                fs.SetAttributes(path, attributes, context); ++stats.updated;
            }
        }
        if (work.top) Result(TransferItemState::Completed);
        Progress(context);
    }
    bool Advance(const OperationContext& context) {
        if (context.cancelled && context.cancelled()) throw OperationCancelled();
        if (generation != fs.Generation()) throw ConnectionError("Remote mutation belongs to a previous SFTP connection");
        if (pending.empty()) return true;
        auto work = std::move(pending.back()); pending.pop_back(); path = work.path; selected = work.selected;
        if (work.depth > 256) throw ConnectionError("Remote mutation exceeds its traversal bound");
        if (work.walk) {
            CheckDirectory(path, context); auto& walk = *work.walk;
            if (walk.at == walk.packet.size()) {
                if (walk.reader->Done()) return pending.empty();
                walk.packet = walk.reader->Next(context); walk.at = 0;
            }
            pending.push_back(work);
            if (walk.at < walk.packet.size()) {
                const auto name = walk.packet[walk.at++].name; Name(name);
                pending.push_back({Child(path, name), path, work.depth+1, selected});
            }
            return false;
        }
        CheckDirectory(work.parent, context);
        const auto current = fs.ReadFile(path, false, context);
        if (work.finish) {
            if (current.type != RemoteFileType::Directory) throw ConnectionError("Remote directory changed before its final mutation: " + path);
            Apply(work, current, context); return pending.empty();
        }
        ++visited;
        if (visited > 1000000) throw ConnectionError("Remote mutation exceeds its traversal bound");
        if (current.type == RemoteFileType::Directory && (!changes || recursive)) {
            CheckDirectory(path, context);
            auto finish = work; finish.finish = true; pending.push_back(std::move(finish));
            work.top = false; work.walk = std::make_shared<Walk>(); work.walk->reader = fs.OpenDirectory(path, context);
            pending.push_back(std::move(work)); return false;
        }
        Apply(work, current, context); return pending.empty();
    }
};
RemoteMutationTask::RemoteMutationTask(SftpFileSystem& fs, std::string root, std::vector<std::string> names, const OperationContext& context)
    : state_(std::make_unique<State>(fs, std::move(root), names, std::nullopt, true, true, context)) {}
RemoteMutationTask::RemoteMutationTask(SftpFileSystem& fs, std::string root, std::vector<std::string> names, const RemoteAttributes& changes,
    bool recursive, bool directoryExecute, const OperationContext& context)
    : state_(std::make_unique<State>(fs, std::move(root), names, changes, recursive, directoryExecute, context)) {}
RemoteMutationTask::~RemoteMutationTask() = default;
bool RemoteMutationTask::Step(const OperationContext& context) {
    try { return state_->Advance(context); }
    catch (const OperationCancelled& error) { state_->Result(TransferItemState::Cancelled, error.what()); state_->pending.clear(); throw; }
    catch (const SftpStatusError& error) { state_->Result(TransferItemState::Failed, error.what()); state_->pending.clear(); throw SftpStatusError(error.Code(), state_->path + ": " + error.what()); }
    catch (const std::exception& error) { state_->Result(TransferItemState::Failed, error.what()); state_->pending.clear(); throw; }
}
const MetadataStats& RemoteMutationTask::Stats() const noexcept { return state_->stats; }
const std::vector<TransferItemResult>& RemoteMutationTask::Items() const noexcept { return state_->items; }
}
