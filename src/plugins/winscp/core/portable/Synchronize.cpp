// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Synchronize.h"
#include <algorithm>
#include <map>
#include <set>
#include <tuple>

namespace winscp {
namespace {
using Tree = std::map<std::string, TreeEntry>;
void ValidatePath(const std::string& path)
{
    if (path.empty() || path.front() == '/' || path.find('\0') != std::string::npos)
        throw std::invalid_argument("Synchronization path is not a relative name");
    std::size_t start = 0;
    for (;;) {
        const auto end = path.find('/', start);
        const auto part = path.substr(start, end - start);
        if (part.empty() || part == "." || part == "..") throw std::invalid_argument("Synchronization path has invalid components");
        if (end == std::string::npos) break;
        start = end + 1;
    }
}
std::int64_t FloorDivide(std::int64_t value, std::int64_t divisor)
{ return value / divisor - (value < 0 && value % divisor ? 1 : 0); }
int CompareTime(const TreeEntry& local, const TreeEntry& remote)
{
    const auto quantum = (std::max)(local.precisionNanoseconds, remote.precisionNanoseconds);
    auto l = local.modified.value(), r = remote.modified.value();
    if (quantum >= 1000000000) {
        const auto seconds = (std::max)(std::int64_t(1), quantum / 1000000000);
        l.seconds = FloorDivide(l.seconds, seconds); r.seconds = FloorDivide(r.seconds, seconds);
        l.nanoseconds = r.nanoseconds = 0;
    } else {
        l.nanoseconds = static_cast<std::uint32_t>(l.nanoseconds / quantum * quantum);
        r.nanoseconds = static_cast<std::uint32_t>(r.nanoseconds / quantum * quantum);
    }
    if (l.seconds != r.seconds) return l.seconds < r.seconds ? -1 : 1;
    return l.nanoseconds == r.nanoseconds ? 0 : (l.nanoseconds < r.nanoseconds ? -1 : 1);
}
bool Same(const std::optional<TreeEntry>& expected, const std::optional<TreeEntry>& actual)
{
    if (!expected || !actual) return expected.has_value() == actual.has_value();
    if (expected->type != actual->type) return false;
    if (expected->type == RemoteFileType::Directory) return true;
    if (expected->size != actual->size || expected->modified.has_value() != actual->modified.has_value()) return false;
    return !expected->modified || (expected->modified->seconds == actual->modified->seconds && expected->modified->nanoseconds == actual->modified->nanoseconds);
}
bool Deletion(SynchronizeAction action)
{ return action == SynchronizeAction::DeleteLocal || action == SynchronizeAction::DeleteRemote; }
unsigned Depth(const std::string& path) { return static_cast<unsigned>(std::count(path.begin(), path.end(), '/')); }
void ValidateItem(const SynchronizeItem& item)
{
    ValidatePath(item.path);
    for (const auto& entry : {item.local, item.remote}) if (entry) ValidatePath(entry->path);
    bool valid = false;
    switch (item.action) {
    case SynchronizeAction::UploadNew: valid = item.local && !item.remote; break;
    case SynchronizeAction::DownloadNew: valid = item.remote && !item.local; break;
    case SynchronizeAction::UploadUpdate:
    case SynchronizeAction::DownloadUpdate:
        valid = item.local && item.remote && item.local->type == RemoteFileType::Regular && item.remote->type == RemoteFileType::Regular; break;
    case SynchronizeAction::DeleteLocal: valid = item.local.has_value(); break;
    case SynchronizeAction::DeleteRemote: valid = item.remote.has_value(); break;
    case SynchronizeAction::UploadTimestamp:
    case SynchronizeAction::DownloadTimestamp:
        valid = item.local && item.remote && item.local->modified && item.remote->modified &&
            item.local->type == RemoteFileType::Regular && item.remote->type == RemoteFileType::Regular; break;
    case SynchronizeAction::Conflict: break;
    }
    if (!valid) throw std::invalid_argument("Synchronization item has an unresolved or invalid action");
    if (item.action == SynchronizeAction::UploadNew || item.action == SynchronizeAction::DownloadNew) {
        const auto type = item.local ? item.local->type : item.remote->type;
        if (type != RemoteFileType::Regular && type != RemoteFileType::Directory)
            throw std::invalid_argument("Synchronization item needs an explicit file-type decision");
    }
}
}
namespace {
std::optional<SynchronizeItem> ComparePair(const std::optional<TreeEntry>& left, const std::optional<TreeEntry>& right,
    const SynchronizeOptions& options)
{
        SynchronizeItem item;
        item.local = left; item.remote = right;
        item.path = item.local ? item.local->path : item.remote->path;
        const auto type = item.local ? item.local->type : item.remote->type;
        const bool directory = type == RemoteFileType::Directory;
        if ((item.local && item.remote && item.local->type != item.remote->type) ||
            (type != RemoteFileType::Regular && !directory)) {
            item.reason = "File type requires an explicit decision";
            return item;
        }
        if (!item.local || !item.remote) {
            if (options.timestampsOnly) return {};
            const bool upload = item.local && options.direction != SynchronizeDirection::Local;
            const bool download = item.remote && options.direction != SynchronizeDirection::Remote;
            item.action = upload ? SynchronizeAction::UploadNew : download ? SynchronizeAction::DownloadNew :
                item.local ? SynchronizeAction::DeleteLocal : SynchronizeAction::DeleteRemote;
            item.checked = (Deletion(item.action) ? options.deleteExtraneous : !options.existingOnly) &&
                (!directory || options.recurse || options.includeDirectoriesWhenNonRecursive);
            return item;
        }
        if (directory) return {};
        if (options.compareTime && (!item.local->modified || !item.remote->modified)) {
            item.reason = "Modification time is unavailable"; return item;
        }
        const int time = options.compareTime ? CompareTime(*item.local, *item.remote) : 0;
        const bool sizesDiffer = item.local->size != item.remote->size;
        if (options.timestampsOnly && options.compareSize && sizesDiffer) return {};
        if (time == 0 && !(options.compareSize && sizesDiffer && !options.timestampsOnly)) return {};
        bool upload = false;
        if (options.direction == SynchronizeDirection::Both) {
            if (time == 0) { item.reason = "Both files differ without a newer side"; return item; }
            upload = time > 0;
        } else {
            upload = options.direction == SynchronizeDirection::Remote;
            if (!options.mirror && !options.timestampsOnly && ((upload && time < 0) || (!upload && time > 0))) return {};
        }
        item.action = options.timestampsOnly ? (upload ? SynchronizeAction::UploadTimestamp : SynchronizeAction::DownloadTimestamp) :
            (upload ? SynchronizeAction::UploadUpdate : SynchronizeAction::DownloadUpdate);
        item.checked = true; return item;
}
}
struct SynchronizeCollectTask::State {
    std::vector<TreeEntry> inputs[2];
    Tree trees[2];
    std::set<std::string> excluded[2];
    SynchronizeOptions options;
    unsigned phase = 0;
    std::size_t index = 0;
    Tree::iterator at;
    std::set<std::string>::iterator removal;
    Tree::iterator left, right;
    std::map<std::tuple<bool, int, std::string>, SynchronizeItem> ordered;
    std::vector<SynchronizeItem> result;
    State(std::vector<TreeEntry> local, std::vector<TreeEntry> remote, SynchronizeOptions settings)
        : inputs{std::move(local), std::move(remote)}, options(std::move(settings)) {
        if (options.timestampsOnly && (!options.compareTime || options.deleteExtraneous))
            throw std::invalid_argument("Timestamp synchronization requires time comparison and cannot delete");
        if (inputs[0].size() > 1000000 || inputs[1].size() > 1000000) throw std::invalid_argument("Synchronization snapshot exceeds its bound");
    }
    bool Step(const OperationContext& context) {
        if (context.cancelled && context.cancelled()) throw OperationCancelled();
        if (phase < 2) {
            if (index == inputs[phase].size()) { ++phase; index = 0; if (phase == 2) at = trees[0].begin(); return false; }
            auto& entry = inputs[phase][index++]; ValidatePath(entry.path);
            if (entry.precisionNanoseconds <= 0 || Depth(entry.path) > 256) throw std::invalid_argument("Invalid synchronization entry bounds");
            const auto key = options.comparisonKey ? options.comparisonKey(entry.path) : entry.path;
            if (!trees[phase].emplace(key, entry).second) throw std::invalid_argument("Synchronization names collide");
            if ((options.include && !options.include(entry)) || (!options.recurse && entry.path.find('/') != std::string::npos)) excluded[phase].insert(key);
            return false;
        }
        if (phase < 4) {
            const auto side = phase - 2;
            if (at == trees[side].end()) { ++phase; if (phase == 3) at = trees[1].begin(); else removal = excluded[0].begin(); return false; }
            const auto key = at->first; ++at; auto parent = key;
            for (auto slash = parent.rfind('/'); slash != std::string::npos; slash = parent.rfind('/')) {
                parent.resize(slash); const auto found = trees[side].find(parent);
                if (found == trees[side].end() || found->second.type != RemoteFileType::Directory)
                    throw std::invalid_argument("Synchronization snapshot has a non-directory parent");
                if (excluded[side].count(parent)) excluded[side].insert(key);
            }
            return false;
        }
        if (phase < 6) {
            const auto side = phase - 4;
            if (removal == excluded[side].end()) { ++phase; if (phase == 5) removal = excluded[1].begin(); else { left = trees[0].begin(); right = trees[1].begin(); } return false; }
            trees[side].erase(*removal++); return false;
        }
        if (phase == 6) {
            if (left == trees[0].end() && right == trees[1].end()) { ++phase; return false; }
            std::optional<TreeEntry> l, r;
            if (right == trees[1].end() || (left != trees[0].end() && left->first < right->first)) l = (left++)->second;
            else if (left == trees[0].end() || right->first < left->first) r = (right++)->second;
            else { l = (left++)->second; r = (right++)->second; }
            auto item = ComparePair(l, r, options);
            if (item) {
                const bool deletion = Deletion(item->action); const int depth = static_cast<int>(Depth(item->path));
                const auto key = std::make_tuple(deletion, deletion ? -depth : depth, item->path);
                ordered.emplace(key, std::move(*item));
            }
            return false;
        }
        if (ordered.empty()) return true;
        auto first = ordered.begin(); result.push_back(std::move(first->second)); ordered.erase(first); return false;
    }
};
SynchronizeCollectTask::SynchronizeCollectTask(std::vector<TreeEntry> local, std::vector<TreeEntry> remote, SynchronizeOptions options)
    : state_(std::make_unique<State>(std::move(local), std::move(remote), std::move(options))) {}
SynchronizeCollectTask::~SynchronizeCollectTask() = default;
bool SynchronizeCollectTask::Step(const OperationContext& context) { return state_->Step(context); }
const std::vector<SynchronizeItem>& SynchronizeCollectTask::Items() const noexcept { return state_->result; }
std::vector<SynchronizeItem> SynchronizeCollect(const std::vector<TreeEntry>& local,
    const std::vector<TreeEntry>& remote, const SynchronizeOptions& options)
{
    SynchronizeCollectTask task(local, remote, options); while (!task.Step()) {} return task.Items();
}
SynchronizeApplyTask::SynchronizeApplyTask(std::vector<SynchronizeItem> checklist, SynchronizeOperations operations)
    : checklist_(std::move(checklist)), operations_(std::move(operations))
{
    if (!operations_.readLocal || (!operations_.readRemote && !operations_.readRemoteWithContext) || (!operations_.execute && !operations_.beginExecute))
        throw std::invalid_argument("Synchronization operations are incomplete");
    report_.items.resize(checklist_.size());
}
void SynchronizeApplyTask::Check(const SynchronizeItem& item, const OperationContext& context)
{
    if (context.cancelled && context.cancelled()) throw OperationCancelled();
    ValidateItem(item);
    if (!Same(item.local, operations_.readLocal(item.local ? item.local->path : item.path)) ||
        !Same(item.remote, operations_.readRemoteWithContext ? operations_.readRemoteWithContext(item.remote ? item.remote->path : item.path, context) :
            operations_.readRemote(item.remote ? item.remote->path : item.path)))
        throw std::runtime_error("Synchronization input changed since preview: " + item.path);
}
bool SynchronizeApplyTask::Step(const OperationContext& context)
{
    if (done_) return true;
    try {
        if (context.cancelled && context.cancelled()) throw OperationCancelled();
        if (index_ == checklist_.size()) {
            if (applying_) { done_ = report_.complete = true; return true; }
            applying_ = true; index_ = 0; return false;
        }
        const auto& item = checklist_[index_];
        if (!item.checked) { report_.items[index_++].state = SynchronizeItemState::Skipped; return false; }
        if (!applying_) { Check(item, context); ++index_; return false; }
        if (!execute_) {
            Check(item, context);
            if (operations_.beginExecute) execute_ = operations_.beginExecute(item, context);
            else execute_ = [this, item](const OperationContext& operation) { operations_.execute(item, operation); return true; };
            if (!execute_) throw std::runtime_error("Synchronization execution did not create a step");
            return false;
        }
        if (execute_(context)) {
            execute_ = {}; report_.items[index_++].state = SynchronizeItemState::Completed;
        }
        return false;
    } catch (const OperationCancelled& failure) { report_.cancelled = true; report_.error = failure.what(); }
    catch (const std::exception& failure) { report_.error = failure.what(); }
    execute_ = {}; done_ = true;
    if (index_ < report_.items.size() && report_.items[index_].state != SynchronizeItemState::Completed) {
        report_.items[index_].state = SynchronizeItemState::Failed;
        report_.items[index_].error = report_.error;
    }
    return true;
}
SynchronizeReport SynchronizeApply(const std::vector<SynchronizeItem>& checklist,
    const SynchronizeOperations& operations, const OperationContext& context)
{
    SynchronizeApplyTask task(checklist, operations);
    while (!task.Step(context)) {}
    return task.Report();
}
KeepUpToDate::KeepUpToDate(std::chrono::milliseconds debounce, std::function<void()> reconcile)
    : debounce_(debounce), reconcile_(std::move(reconcile))
{
    if (debounce.count() < 0 || !reconcile_) throw std::invalid_argument("Invalid directory-monitor settings");
}
void KeepUpToDate::Start(Clock::time_point now, bool initialSynchronize)
{ if (running_) throw std::logic_error("Directory monitoring is already running"); running_ = true; pending_ = initialSynchronize; due_ = now; ++generation_; }
void KeepUpToDate::Stop() noexcept { running_ = false; pending_ = false; ++generation_; }
void KeepUpToDate::NotifyChange(Clock::time_point now)
{ if (running_) { pending_ = true; due_ = now + debounce_; ++generation_; } }
void KeepUpToDate::NotifyOverflow(Clock::time_point now)
{ if (running_) { pending_ = true; due_ = now; ++generation_; } }
bool KeepUpToDate::Tick(Clock::time_point now)
{
    if (!running_ || !pending_ || reconciling_ || now < due_) return false;
    const auto generation = generation_;
    reconciling_ = true;
    try { reconcile_(); } catch (...) { reconciling_ = false; throw; }
    reconciling_ = false;
    if (generation == generation_) pending_ = false;
    return true;
}
}
