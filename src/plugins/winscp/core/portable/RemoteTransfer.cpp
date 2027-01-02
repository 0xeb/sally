// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "FileOperations.h"
#include "FileMasks.h"
#include <algorithm>
#include <random>
#include <set>
#include <sstream>
#include <thread>

namespace winscp {
namespace {
void Name(const std::string& value) {
    if (value.empty() || value == "." || value == ".." || value.find('/') != value.npos || value.find('\0') != value.npos)
        throw std::invalid_argument("Remote transfer requires single-component names");
}
bool Same(const std::optional<RemoteAttributes>& a, const std::optional<RemoteAttributes>& b) {
    return a.has_value() == b.has_value() && (!a || (a->type == b->type && a->size == b->size &&
        a->modified.has_value() == b->modified.has_value() && (!a->modified ||
        (a->modified->seconds == b->modified->seconds && a->modified->nanoseconds == b->modified->nanoseconds))));
}
std::string Temporary(const std::string& path) {
    std::random_device random; std::ostringstream value;
    value << path.substr(0, path.rfind('/') + 1) << ".winscp-" << std::hex << random() << random() << ".filepart"; return value.str();
}
std::string Child(const std::string& root, const std::string& name) { return root + (root.back() == '/' ? "" : "/") + name; }
}
struct RemoteTransferTask::State {
    struct Walk {
        std::unique_ptr<SftpFileSystem::DirectoryReader> reader;
        std::vector<RemoteFile> packet; std::size_t position = 0;
        std::set<std::string> targets;
    };
    struct Work {
        std::string from, to; unsigned depth = 0; std::size_t selected = 0; bool root = false;
        std::optional<RemoteAttributes> finish{}; std::shared_ptr<Walk> walk{}, parent{};
    };
    SftpFileSystem& fs; TransferOptions options; TransferStats stats; std::vector<Work> pending;
    std::vector<Work> scan; bool measured = false; std::uint64_t sourceSize = 0, scanned = 0;
    const std::uint64_t generation;
    std::size_t selected = 0; bool fileRoot = false, owned = false, direct = false;
    std::string from, to, temporary, input, output;
    std::optional<RemoteAttributes> source, destination;
    std::uint64_t offset = 0;
    std::chrono::steady_clock::time_point tick = std::chrono::steady_clock::now(); double tokens = 32768;
    State(SftpFileSystem& remote, std::string root, const std::vector<std::string>& names, std::string target,
        TransferOptions parameters, const OperationContext& context)
        : fs(remote), options(std::move(parameters)), generation(remote.Generation()) {
        options.names.windowsLocal = false;
        if (options.copy.clearArchive) throw std::invalid_argument("Archive-bit clearing applies to local uploads only");
        if (options.copy.remotePermissions > 07777) throw std::invalid_argument("Upload permissions must fit four octal digits");
        if (options.copy.textMode || options.copy.resumeOffset || options.textMode ||
            options.existing == TransferDecision::Resume || options.existing == TransferDecision::Append)
            throw std::invalid_argument("Same-server operations require binary copy/move settings without resume or append");
        root = fs.RealPath(root, context); target = fs.RealPath(target, context);
        if (root.empty() || target.empty() || root.front() != '/' || target.front() != '/' || fs.ReadFile(target, true, context).type != RemoteFileType::Directory)
            throw std::invalid_argument("Choose an existing remote destination directory");
        std::set<std::string> targets; std::vector<Work> plan;
        for (const auto& name : names) {
            Name(name); const auto mapped = MapCopyName(MaskFileName(name, options.nameMask), true, options.names); Name(mapped);
            const auto sourceName = Child(root, name), destinationName = Child(target, mapped);
            if (!targets.insert(destinationName).second || sourceName == destinationName ||
                (destinationName.size() > sourceName.size() && destinationName.compare(0, sourceName.size() + 1, sourceName + '/') == 0))
                throw std::invalid_argument("Remote transfer destinations collide or contain their source");
            plan.push_back({sourceName, destinationName, 0, stats.items.size(), true}); stats.items.push_back({name, TransferItemState::Pending, {}});
        }
        for (const auto& entry : plan) for (const auto& other : plan)
            if (entry.to == other.from) throw std::invalid_argument("A remote destination is another selected source");
        pending.assign(plan.rbegin(), plan.rend());
        if (options.copy.calculateSize) scan = pending; else measured = true;
    }
    ~State() { Cleanup(); }
    std::optional<RemoteAttributes> Info(const std::string& name, const OperationContext& context) {
        try { return fs.ReadFile(name, false, context); }
        catch (const SftpStatusError& failure) { if (failure.Code() == 2 || failure.Code() == 10) return {}; throw; }
    }
    void Cleanup() noexcept {
        const bool current = fs.Connected() && fs.Generation() == generation;
        for (auto* handle : {&input, &output}) { try { if (current && !handle->empty()) fs.CloseHandle(*handle); } catch (...) {} handle->clear(); }
        if (owned) { try { if (current) fs.DeleteFile(temporary); } catch (...) {} }
        owned = false; temporary.clear(); source.reset(); destination.reset(); pending.clear(); scan.clear();
    }
    void Result(TransferItemState state, const std::string& error = {}) {
        if (stats.items.empty()) return;
        auto& item = stats.items.at(selected);
        if (state == TransferItemState::Completed && item.state != TransferItemState::Pending) state = item.state;
        item.state = state; item.error = error; if (options.itemResult) options.itemResult(item);
    }
    void Skip() { ++stats.skipped; Result(TransferItemState::Skipped); }
    void Finish(const Work& work) { if (work.root) Result(TransferItemState::Completed); }
    void Times(const std::string& path, const RemoteAttributes& original, bool permissions, const OperationContext& context) {
        RemoteAttributes value; if (permissions) value.permissions = original.permissions;
        if (options.copy.preserveRights) {
            value.permissions = options.copy.remotePermissions;
            if (original.type == RemoteFileType::Directory && options.copy.addExecuteDirectories) *value.permissions |= (*value.permissions & 0444) >> 2;
        }
        if (options.preserveTime && original.modified) { value.modified = original.modified; value.accessed = original.accessed.value_or(*original.modified); }
        if (value.permissions || value.modified) {
            try { fs.SetAttributes(path, value, context); }
            catch (const SftpStatusError& error) { if (!options.copy.ignorePermissionErrors || error.Code() != 3) throw; }
        }
    }
    bool ScanStep(const OperationContext& context) {
        if (scan.empty()) { measured = true; return false; }
        auto work = std::move(scan.back()); scan.pop_back();
        if (work.depth > 256 || scanned >= 1000000) throw ConnectionError("Remote size scan exceeds its traversal bound");
        if (context.transferProgress) context.transferProgress({work.from, 0, 0, 0, {}, true});
        if (work.walk) {
            auto& walk = *work.walk;
            if (walk.position == walk.packet.size()) {
                if (walk.reader->Done()) return false;
                walk.packet = walk.reader->Next(context); walk.position = 0;
            }
            scan.push_back(work);
            if (walk.position < walk.packet.size()) {
                const auto child = walk.packet[walk.position++].name; Name(child); scan.push_back({Child(work.from, child), {}, work.depth + 1});
            }
            return false;
        }
        ++scanned; const auto entry = fs.ReadFile(work.from, false, context);
        if (options.include && !options.include({work.from, entry.type, entry.size.value_or(0), entry.modified})) return false;
        if (entry.type == RemoteFileType::Directory) {
            work.walk = std::make_shared<Walk>(); work.walk->reader = fs.OpenDirectory(work.from, context); scan.push_back(std::move(work));
        } else if (entry.type == RemoteFileType::Regular) {
            if (!entry.size || *entry.size > UINT64_MAX - sourceSize) throw ConnectionError("Remote source size is unknown or exceeds its bound");
            sourceSize += *entry.size;
        }
        return false;
    }
    bool CopyBlock(const OperationContext& context) {
        if (options.bytesPerSecond) {
            const auto now = std::chrono::steady_clock::now();
            tokens = (std::min)(32768.0, tokens + std::chrono::duration<double>(now - tick).count() * static_cast<double>(options.bytesPerSecond)); tick = now;
            if (tokens < 32768) { std::this_thread::sleep_for(std::chrono::milliseconds(1)); return false; }
        }
        const auto bytes = fs.Read(input, offset, 32768, context);
        if (bytes) {
            if (!source->size || offset > *source->size || bytes->size() > *source->size - offset) throw ConnectionError("Remote copy source grew");
            fs.Write(output, offset, *bytes, context); offset += bytes->size();
            if (offset > UINT64_MAX - stats.bytes) throw ConnectionError("Remote transfer progress exceeds its bound");
            if (context.progress) context.progress(stats.bytes + offset);
            if (context.transferProgress) context.transferProgress({from, offset, source->size.value_or(0), stats.bytes + offset,
                options.copy.calculateSize ? std::optional<std::uint64_t>(sourceSize) : std::nullopt, false});
            if (options.bytesPerSecond) tokens -= static_cast<double>(bytes->size());
            return false;
        }
        fs.CloseHandle(input, context); input.clear(); fs.CloseHandle(output, context); output.clear();
        if (!source->size || offset != *source->size || !Same(source, Info(from, context))) throw ConnectionError("Remote copy source changed");
        Times(temporary, *source, true, context);
        if (!Same(source, Info(from, context)) || !Same(destination, Info(to, context))) throw ConnectionError("Remote copy source or destination changed");
        if (!direct) fs.Rename(temporary, to, destination.has_value(), context);
        owned = false; temporary.clear(); ++stats.files; stats.bytes += offset;
        if (options.move) { if (!Same(source, Info(from, context))) throw ConnectionError("Move source changed after publication; it was retained"); fs.DeleteFile(from, context); }
        if (fileRoot) Result(TransferItemState::Completed);
        source.reset(); destination.reset(); return pending.empty();
    }
    bool Advance(const OperationContext& context) {
        if (context.cancelled && context.cancelled()) throw OperationCancelled();
        if (fs.Generation() != generation) throw ConnectionError("Remote transfer belongs to a previous SFTP connection");
        if (!measured) return ScanStep(context);
        if (source) return CopyBlock(context);
        if (pending.empty()) return true;
        auto work = std::move(pending.back()); pending.pop_back(); selected = work.selected;
        if (work.depth > 256 || stats.files + stats.directories + stats.skipped >= 1000000) throw ConnectionError("Remote transfer exceeds its traversal bound");
        if (work.finish) {
            if (options.move) {
                if (!work.walk) { work.walk = std::make_shared<Walk>(); work.walk->reader = fs.OpenDirectory(work.from, context); pending.push_back(std::move(work)); return false; }
                const auto remaining = work.walk->reader->Next(context);
                if (remaining.empty() && !work.walk->reader->Done()) { pending.push_back(std::move(work)); return false; }
                const bool empty = remaining.empty(); work.walk.reset();
                if (empty) fs.RemoveDirectory(work.from, context); else if (stats.items[selected].state == TransferItemState::Pending) Skip();
            } else if (!Same(work.finish, Info(work.from, context))) throw ConnectionError("Remote directory changed during duplication");
            Times(work.to, *work.finish, false, context); Finish(work); return pending.empty();
        }
        if (work.walk) {
            auto& walk = *work.walk;
            if (walk.position == walk.packet.size()) {
                if (walk.reader->Done()) return pending.empty();
                walk.packet = walk.reader->Next(context); walk.position = 0;
            }
            pending.push_back(work);
            if (walk.position < walk.packet.size()) {
                const auto child = walk.packet[walk.position++].name; Name(child);
                auto next = Work{Child(work.from, child), Child(work.to, MapCopyName(child, true, options.names)), work.depth + 1, selected, false};
                next.parent = work.walk; pending.push_back(std::move(next));
            }
            return false;
        }
        const auto original = fs.ReadFile(work.from, false, context);
        const TreeEntry entry{work.from, original.type, original.size.value_or(0), original.modified};
        if (options.include && !options.include(entry)) { Skip(); return pending.empty(); }
        if (work.parent && !work.parent->targets.insert(work.to.substr(work.to.rfind('/') + 1)).second)
            throw std::invalid_argument("Copy name conversion maps sibling entries to the same remote destination");
        if (original.type != RemoteFileType::Regular && original.type != RemoteFileType::Directory && original.type != RemoteFileType::Symlink)
            throw ConnectionError("This remote file type cannot be duplicated");
        auto existing = Info(work.to, context);
        if (existing && existing->type != original.type) throw ConnectionError("Remote source and destination types differ");
        if (existing && original.type != RemoteFileType::Directory) {
            auto decision = options.copy.overwrite ? TransferDecision::Overwrite : options.existing;
            if (decision == TransferDecision::Ask) {
                if (!options.conflict) throw ConnectionError("A remote overwrite decision is required");
                decision = options.conflict({work.to, true, entry, {work.to, existing->type, existing->size.value_or(0), existing->modified}}, context);
            }
            if (decision == TransferDecision::Cancel) throw OperationCancelled();
            if (decision == TransferDecision::NewerOnly) {
                if (!original.modified || !existing->modified) throw ConnectionError("Remote timestamps are required for newer-only copying");
                decision = original.modified->seconds > existing->modified->seconds || (original.modified->seconds == existing->modified->seconds && original.modified->nanoseconds > existing->modified->nanoseconds) ? TransferDecision::Overwrite : TransferDecision::Skip;
            }
            if (decision == TransferDecision::DifferentSize) decision = original.size && existing->size && original.size != existing->size ? TransferDecision::Overwrite : TransferDecision::Skip;
            if (decision == TransferDecision::Skip) { Skip(); return pending.empty(); }
            if (decision != TransferDecision::Overwrite) throw ConnectionError("This overwrite decision is unavailable for same-server operations");
        }
        if (!Same(existing, Info(work.to, context))) throw ConnectionError("Remote destination changed before copying");
        if (existing && original.type != RemoteFileType::Directory && !fs.Capabilities().atomicReplace) throw ConnectionError("This server cannot atomically replace the existing remote destination");
        if (options.move && !options.copy.preserveRights && fs.Capabilities().rename && (original.type != RemoteFileType::Directory || (!existing && !options.include))) {
            if (!Same(original, Info(work.from, context))) throw ConnectionError("Remote source changed before moving");
            fs.Rename(work.from, work.to, existing.has_value(), context);
            if (original.type == RemoteFileType::Directory) ++stats.directories; else ++stats.files;
            Finish(work); return pending.empty();
        }
        if (original.type == RemoteFileType::Directory) {
            if (!existing) fs.CreateDirectory(work.to, context);
            ++stats.directories; auto finish = work; finish.finish = original; pending.push_back(std::move(finish));
            work.root = false; work.walk = std::make_shared<Walk>(); work.walk->reader = fs.OpenDirectory(work.from, context); pending.push_back(std::move(work)); return false;
        }
        from = work.from; to = work.to; fileRoot = work.root; direct = !fs.Capabilities().rename; temporary = direct ? to : Temporary(to);
        if (original.type == RemoteFileType::Symlink) {
            const auto target = fs.ReadLink(from, context); fs.CreateSymlink(target, temporary, context); owned = true;
            if (!Same(original, Info(from, context)) || fs.ReadLink(from, context) != target || !Same(existing, Info(to, context))) throw ConnectionError("Remote symbolic link changed during copying");
            if (!direct) fs.Rename(temporary, to, existing.has_value(), context);
            owned = false; temporary.clear(); ++stats.files; Finish(work); return pending.empty();
        }
        source = original; destination = existing; offset = 0;
        input = fs.OpenFile(from, 1u, context); output = fs.OpenFile(temporary, 2u | 8u | 32u, context); owned = true;
        return false;
    }
};
RemoteTransferTask::RemoteTransferTask(SftpFileSystem& fs, std::string source, std::vector<std::string> names,
    std::string destination, TransferOptions options, const OperationContext& context)
    : state_(std::make_unique<State>(fs, std::move(source), names, std::move(destination), std::move(options), context)) {}
RemoteTransferTask::~RemoteTransferTask() = default;
bool RemoteTransferTask::Step(const OperationContext& context) {
    try { return state_->Advance(context); }
    catch (const OperationCancelled& error) { state_->Result(TransferItemState::Cancelled, error.what()); state_->Cleanup(); throw; }
    catch (const std::exception& error) { state_->Result(TransferItemState::Failed, error.what()); state_->Cleanup(); throw; }
    catch (...) { state_->Cleanup(); throw; }
}
const TransferStats& RemoteTransferTask::Stats() const noexcept { return state_->stats; }
}
