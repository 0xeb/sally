// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#include "Transfers.h"
#include "TextConverter.h"
#include "FileMasks.h"
#include <array>
#include <limits>
#include <random>
#include <sstream>
#include <thread>
#include <set>

namespace winscp {
namespace {
bool Equal(const std::optional<TreeEntry>& a, const std::optional<TreeEntry>& b)
{
    return a.has_value() == b.has_value() && (!a || (a->type == b->type && a->size == b->size && a->permissions == b->permissions &&
        a->readOnly == b->readOnly && a->archive == b->archive &&
        a->modified.has_value() == b->modified.has_value() && (!a->modified ||
        (a->modified->seconds == b->modified->seconds && a->modified->nanoseconds == b->modified->nanoseconds))));
}
std::string Nonce()
{ std::random_device random; std::ostringstream value; value << std::hex << random() << random(); return value.str(); }
}
Transfers::Transfers(LocalFiles& local, SftpFileSystem& fs, std::string remoteDirectory, const OperationContext& context)
    : local_(local), fs_(fs), remoteDirectory_(fs.RealPath(remoteDirectory, context))
{
    if (remoteDirectory_.empty() || remoteDirectory_.front() != '/') throw PacketError("Remote transfer root is not an absolute path");
}
TransferStats Transfers::Upload(const std::vector<std::string>& names, const TransferOptions& options, const OperationContext& context)
{
    TransferTask task(local_, fs_, remoteDirectory_, names, true, options, context);
    while (!task.Step(context)) {}
    return task.Stats();
}
TransferStats Transfers::Download(const std::vector<std::string>& names, const TransferOptions& options, const OperationContext& context)
{
    TransferTask task(local_, fs_, remoteDirectory_, names, false, options, context);
    while (!task.Step(context)) {}
    return task.Stats();
}
struct TransferTask::State
{
    struct Walk {
        explicit Walk(const TransferOptions& options) : targets([compare = options.destinationCompare](const std::string& a, const std::string& b) { return compare ? compare(a,b) < 0 : a < b; }) {}
        std::unique_ptr<LocalFiles::DirectoryReader> local;
        std::unique_ptr<SftpFileSystem::DirectoryReader> remote;
        std::vector<RemoteFile> packet; std::size_t position = 0;
        std::set<std::string, std::function<bool(const std::string&, const std::string&)>> targets;
    };
    struct Work { std::string path, target; unsigned depth = 0; std::optional<TreeEntry> finishDirectory{}; std::size_t selected = 0; std::shared_ptr<Walk> walk{}, parent{}; };
    LocalFiles& local;
    SftpFileSystem& fs;
    std::string root;
    bool upload;
    TransferOptions options;
    TransferStats stats;
    std::vector<Work> pending;
    std::vector<Work> scan;
    std::uint64_t sourceSize = 0, scanned = 0;
    bool measured = false;
    std::string path, target, handle, temporary;
    std::optional<TreeEntry> source, destination;
    std::optional<TreeEntry> sourceLink;
    std::string sourceLinkTarget;
    std::unique_ptr<std::istream> input;
    std::unique_ptr<std::istream> prefixInput;
    std::string prefixHandle;
    std::uint64_t prefixLength = 0, prefixOffset = 0, expectedSize = 0;
    bool appending = false;
    std::unique_ptr<LocalOutput> output;
    std::optional<TextConverter> converter;
    std::uint64_t offset = 0;
    bool temporaryOwned = false;
    bool directUpload = false;
    std::size_t selected = 0;
    bool textMode = false;
    bool transformNames = true;
    bool durable = false, recovering = false;
    std::string journal, partial;
    std::uint64_t recoverySize = 0, verified = 0;
    std::optional<TreeEntry> recoverySnapshot;
    std::uint64_t generation;
    std::chrono::steady_clock::time_point rateTime = std::chrono::steady_clock::now();
    double tokens = 32768;
    State(LocalFiles& localFiles, SftpFileSystem& remote, std::string directory,
        const std::vector<std::string>& names, bool send, TransferOptions parameters, const OperationContext& context,
        const std::vector<std::string>& exactTargets)
        : local(localFiles), fs(remote), root(std::move(directory)), upload(send), options(std::move(parameters)), generation(remote.Generation())
    {
        if (options.copy.resumeOffset) throw std::invalid_argument("Atomic selection transfers require a fresh output stream");
        if (options.copy.remotePermissions > 07777) throw std::invalid_argument("Upload permissions must fit four octal digits");
#ifndef _WIN32
        if (options.copy.clearArchive) throw std::invalid_argument("Archive-bit clearing is available only on Windows");
#endif
        transformNames = exactTargets.empty();
        std::vector<std::string> targets;
        Walk mapped(options);
        if (!exactTargets.empty() && exactTargets.size() != names.size()) throw std::invalid_argument("Transfer path mapping has a different item count");
        for (const auto& name : names) {
            auto generated = exactTargets.empty() ? MaskFileName(name, options.nameMask) : exactTargets[targets.size()];
            if (transformNames) generated = MapCopyName(std::move(generated), upload, options.names);
            if (exactTargets.empty()) { Name(name); Name(generated); }
            else { Relative(name); Relative(generated); }
            if (!mapped.targets.insert(generated).second) throw std::invalid_argument("The operation maps multiple selected entries to the same destination");
            targets.push_back(std::move(generated));
        }
        root = fs.RealPath(root, context);
        if (root.empty() || root.front() != '/') throw PacketError("Remote transfer root is not an absolute path");
        for (const auto& name : names) stats.items.push_back({name, TransferItemState::Pending, {}});
        for (auto at = names.size(); at > 0; --at) pending.push_back({names[at - 1], targets[at - 1], 0, {}, at - 1});
        if (options.copy.calculateSize) scan = pending; else measured = true;
    }
    ~State() { Cleanup(true); }
    void Result(TransferItemState state, const std::string& error = {})
    {
        auto& item = stats.items.at(selected);
        if (item.state == TransferItemState::Completed) return;
        if (state == TransferItemState::Completed && item.state != TransferItemState::Pending) return;
        item.state = state; item.error = error;
        if (options.itemResult) options.itemResult(item);
    }
    void Skip() { ++stats.skipped; Result(TransferItemState::Skipped); }
    static void Name(const std::string& name)
    {
        if (name.empty() || name == "." || name == ".." || name.find('/') != std::string::npos || name.find('\0') != std::string::npos)
            throw std::invalid_argument("Transfer selection contains an invalid name");
    }
    static void Relative(const std::string& path) {
        std::size_t begin = 0;
        for (;;) {
            const auto end = path.find('/', begin); Name(path.substr(begin, end - begin));
            if (end == path.npos) break;
            begin = end + 1;
        }
    }
    std::string Remote(const std::string& name) const { return root + (root.back() == '/' ? "" : "/") + name; }
    std::optional<TreeEntry> Info(const std::string& name, const OperationContext& context, bool follow = false)
    {
        try {
            const auto attributes = fs.ReadFile(Remote(name), follow, context);
            TreeEntry entry{name, attributes.type, attributes.size.value_or(0), attributes.modified};
            entry.permissions = attributes.permissions; entry.readOnly = attributes.permissions && !(*attributes.permissions & 0200); return entry;
        } catch (const SftpStatusError& error) { if (error.Code() == 2) return {}; throw; }
    }
    std::optional<TreeEntry> SourceNow(const OperationContext& context)
    {
        if (sourceLink) {
            if (!Equal(sourceLink, upload ? local.ReadFile(path) : Info(path, context)) ||
                sourceLinkTarget != (upload ? local.FileLinkTarget(path) : fs.RealPath(Remote(path), context)))
                throw std::runtime_error("Transfer source link changed; the destination was retained");
        }
        return upload ? local.ReadFile(path, sourceLink.has_value()) : Info(path, context, sourceLink.has_value());
    }
    void Cleanup(bool abandon = false) noexcept
    {
        const bool sameConnection = fs.Connected() && generation == fs.Generation();
        if (!prefixHandle.empty()) { try { if (sameConnection) fs.CloseHandle(prefixHandle); } catch (...) {} prefixHandle.clear(); }
        if (!handle.empty()) { try { if (sameConnection) fs.CloseHandle(handle); } catch (...) {} handle.clear(); }
        if (temporaryOwned && !durable) { try { if (sameConnection) fs.DeleteFile(temporary); } catch (...) {} }
        if (durable && output) { try { output->KeepPartial(); } catch (...) {} }
        temporary.clear(); temporaryOwned = false; directUpload = false;
        input.reset(); prefixInput.reset(); output.reset(); converter.reset(); source.reset(); destination.reset();
        sourceLink.reset(); sourceLinkTarget.clear();
        prefixLength = prefixOffset = 0; appending = false;
        durable = recovering = false; recoverySize = verified = 0; journal.clear(); partial.clear(); recoverySnapshot.reset();
        if (abandon) { pending.clear(); scan.clear(); }
    }
    std::string RecoveryRecord() const
    {
        SftpPacket record; record.AddString("Sally WinSCP binary partial"); record.AddCardinal(1);
        record.AddByte(upload); record.AddString(fs.Identity()); record.AddString(local.Identity()); record.AddString(root);
        record.AddString(path); record.AddString(target);
        auto snapshot = [&](const std::optional<TreeEntry>& entry) {
            record.AddByte(entry.has_value()); if (!entry) return;
            record.AddByte(static_cast<unsigned char>(entry->type)); record.AddInt64(entry->size);
            record.AddByte(entry->modified.has_value()); if (entry->modified) { record.AddInt64(static_cast<std::uint64_t>(entry->modified->seconds)); record.AddCardinal(entry->modified->nanoseconds); }
        };
        snapshot(source); snapshot(destination);
        // Metadata decisions are part of recovery ownership, just like mapped paths.
        record.AddByte(options.copy.preserveRights); record.AddCardinal(options.copy.remotePermissions);
        record.AddByte(options.copy.addExecuteDirectories); record.AddByte(options.copy.preserveReadOnly);
        if (record.Bytes().size() > 65536) throw std::invalid_argument("Transfer recovery record exceeds its bound");
        const auto binding = fs.Digest({reinterpret_cast<const char*>(record.Bytes().data()), record.Bytes().size()});
        if (binding.size() != 64) throw ConnectionError("The transfer channel cannot bind a durable recovery record");
        SftpPacket bindingRecord; bindingRecord.AddString("Sally WinSCP recovery binding"); bindingRecord.AddCardinal(2); bindingRecord.AddString(binding);
        return {reinterpret_cast<const char*>(bindingRecord.Bytes().data()), bindingRecord.Bytes().size()};
    }
    std::string ReadJournal(const OperationContext& context)
    {
        const auto entry = upload ? Info(journal, context) : local.ReadFile(journal);
        if (!entry || entry->type != RemoteFileType::Regular || entry->size > 65536) throw std::runtime_error("Transfer recovery journal is missing or invalid; its artifacts were retained");
        std::string bytes;
        if (upload) {
            const auto reader = fs.OpenFile(Remote(journal), 1, context);
            try {
                while (bytes.size() < entry->size) {
                    const auto block = fs.Read(reader, bytes.size(), static_cast<unsigned>((std::min)(std::uint64_t(32768), entry->size - bytes.size())), context);
                    if (!block || block->empty()) throw std::runtime_error("Transfer recovery journal became shorter");
                    bytes += *block;
                }
                fs.CloseHandle(reader, context);
            } catch (...) { try { fs.CloseHandle(reader); } catch (...) {} throw; }
        } else {
            auto reader = local.OpenRead(journal); bytes.resize(static_cast<std::size_t>(entry->size));
            reader->read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
            if (reader->gcount() != static_cast<std::streamsize>(bytes.size())) throw std::runtime_error("Transfer recovery journal became shorter");
        }
        return bytes;
    }
    void WriteJournal(const std::string& bytes, const OperationContext& context)
    {
        if (upload) {
            const auto writer = fs.OpenFile(Remote(journal), 2u | 8u | 32u, context);
            try { fs.Write(writer, 0, bytes, context); fs.CloseHandle(writer, context); }
            catch (...) { try { fs.CloseHandle(writer); } catch (...) {} throw; }
        } else {
            auto writer = local.BeginWrite(journal); writer->Stream().write(bytes.data(), static_cast<std::streamsize>(bytes.size())); writer->Commit(false);
        }
    }
    bool StartRecovery(const OperationContext& context)
    {
        partial = target + ".filepart"; journal = partial + ".sally-resume";
        const auto record = RecoveryRecord();
        recoverySnapshot = upload ? Info(partial, context) : local.ReadFile(partial);
        const auto existingJournal = upload ? Info(journal, context) : local.ReadFile(journal);
        if (recoverySnapshot || existingJournal) {
            if (!recoverySnapshot || recoverySnapshot->type != RemoteFileType::Regular || recoverySnapshot->size > source->size || ReadJournal(context) != record)
                throw std::runtime_error("An interrupted transfer does not match this source, destination or server identity; its artifacts were retained");
            durable = recovering = true; recoverySize = recoverySnapshot->size; verified = 0;
            if (upload) { input = local.OpenRead(path); prefixHandle = fs.OpenFile(Remote(partial), 1, context); }
            else { prefixInput = local.OpenRead(partial); handle = fs.OpenFile(Remote(path), 1, context); }
            return false;
        }
        if (upload) {
            input = local.OpenRead(path); temporary = Remote(partial);
            handle = fs.OpenFile(temporary, 2u | 8u | 32u, context); temporaryOwned = true;
        } else {
            output = local.BeginDurableWrite(target, partial, false); handle = fs.OpenFile(Remote(path), 1, context);
        }
        WriteJournal(record, context); durable = true; return false;
    }
    bool VerifyRecovery(const OperationContext& context)
    {
        if (verified < recoverySize) {
            const auto count = static_cast<std::uint32_t>((std::min)(recoverySize - verified, std::uint64_t(32768)));
            const auto bytes = fs.Read(upload ? prefixHandle : handle, verified, count, context);
            if (!bytes || bytes->empty() || bytes->size() > count) throw std::runtime_error("Interrupted transfer prefix became shorter");
            std::array<char, 32768> localBytes;
            auto& stream = upload ? *input : *prefixInput; stream.read(localBytes.data(), static_cast<std::streamsize>(bytes->size()));
            if (stream.gcount() != static_cast<std::streamsize>(bytes->size()) || bytes->compare(0, bytes->size(), localBytes.data(), bytes->size()))
                throw std::runtime_error("Interrupted transfer prefix differs from its source; its artifacts were retained");
            verified += bytes->size(); return false;
        }
        if (!Equal(recoverySnapshot, upload ? Info(partial, context) : local.ReadFile(partial)) ||
            !Equal(source, upload ? local.ReadFile(path) : Info(path, context)) || !Equal(destination, upload ? Info(target, context) : local.ReadFile(target)))
            throw std::runtime_error("Interrupted transfer changed while its prefix was being checked");
        if (upload) { fs.CloseHandle(prefixHandle, context); prefixHandle.clear(); temporary = Remote(partial); handle = fs.OpenFile(temporary, 2u, context); temporaryOwned = true; }
        else { prefixInput.reset(); output = local.BeginDurableWrite(target, partial, true); }
        offset = recoverySize; stats.resumedBytes += recoverySize; recovering = false;
        return false;
    }
    void Progress(const OperationContext& context)
    {
        if (offset > (std::numeric_limits<std::uint64_t>::max)() - stats.bytes) throw std::overflow_error("Transfer progress exceeds its bound");
        if (context.progress) context.progress(stats.bytes + offset);
        if (context.transferProgress) context.transferProgress({path, offset, source ? source->size : 0, stats.bytes + offset,
            options.copy.calculateSize ? std::optional<std::uint64_t>(sourceSize) : std::nullopt, false});
    }
    bool ScanStep(const OperationContext& context)
    {
        if (scan.empty()) { measured = true; return false; }
        auto work = std::move(scan.back()); scan.pop_back();
        if (work.depth > 256 || scanned >= 1000000) throw std::runtime_error("Transfer size scan exceeds its traversal bound");
        if (context.transferProgress) context.transferProgress({work.path, 0, 0, 0, {}, true});
        if (work.walk) {
            auto& walk = *work.walk; std::optional<std::string> child;
            if (upload) {
                if (walk.local->Done()) return false;
                const auto entry = walk.local->Next(context); if (entry) child = entry->path.substr(work.path.size() + 1);
            } else {
                if (walk.position == walk.packet.size()) {
                    if (walk.remote->Done()) return false;
                    walk.packet = walk.remote->Next(context); walk.position = 0;
                }
                if (walk.position < walk.packet.size()) child = walk.packet[walk.position++].name;
            }
            scan.push_back(work);
            if (child) { Name(*child); scan.push_back({work.path + '/' + *child, {}, work.depth + 1}); }
            return false;
        }
        ++scanned;
        auto entry = upload ? local.ReadFile(work.path) : Info(work.path, context);
        if (!entry) throw std::runtime_error("Transfer source disappeared during size calculation");
        if (options.include && !options.include(*entry)) return false;
        if (entry->type == RemoteFileType::Symlink) {
            entry = upload ? local.ReadFile(work.path, true) : Info(work.path, context, true);
            if (!entry) throw std::runtime_error("Transfer source link has no target");
            if (entry->type != RemoteFileType::Regular) return false; // Never traverse directory links.
        }
        if (entry->type == RemoteFileType::Directory) {
            work.walk = std::make_shared<Walk>(options);
            if (upload) work.walk->local = local.OpenDirectory(work.path, context); else work.walk->remote = fs.OpenDirectory(Remote(work.path), context);
            scan.push_back(std::move(work));
        } else if (entry->type == RemoteFileType::Regular) {
            if (entry->size > UINT64_MAX - sourceSize) throw std::overflow_error("Transfer total size exceeds its bound");
            sourceSize += entry->size;
        }
        return false;
    }
    void WriteRemote(std::string_view bytes, const OperationContext& context)
    {
        while (!bytes.empty()) {
            const auto count = (std::min)(bytes.size(), std::size_t(32768));
            if (offset > (std::numeric_limits<std::uint64_t>::max)() - count) throw std::overflow_error("Transfer offset exceeds its bound");
            fs.Write(handle, offset, bytes.substr(0, count), context); offset += count; bytes.remove_prefix(count);
        }
    }
    template<class Function> void Metadata(Function function)
    {
        try { function(); }
        catch (const SftpStatusError& error) { if (!options.copy.ignorePermissionErrors || error.Code() != 3) throw; }
        catch (const std::system_error& error) {
            if (!options.copy.ignorePermissionErrors || (error.code() != std::errc::permission_denied && error.code() != std::errc::operation_not_permitted)) throw;
        }
    }
    void RemoteMetadata(const std::string& destinationPath, const TreeEntry& entry, const std::optional<TreeEntry>& previous, const OperationContext& context)
    {
        if (options.preserveTime && entry.modified) {
            RemoteAttributes attributes; attributes.modified = entry.modified;
            if (fs.Version() < 4) { attributes.modified->nanoseconds = 0; attributes.accessed = attributes.modified; }
            Metadata([&] { fs.SetAttributes(destinationPath, attributes, context); });
        }
        std::optional<std::uint32_t> permissions;
        if (options.copy.preserveRights) {
            permissions = options.copy.remotePermissions;
            if (entry.type == RemoteFileType::Directory && options.copy.addExecuteDirectories) *permissions |= (*permissions & 0444) >> 2;
        } else if (entry.type == RemoteFileType::Regular && previous) permissions = previous->permissions;
        if (permissions) { RemoteAttributes attributes; attributes.permissions = permissions; Metadata([&] { fs.SetAttributes(destinationPath, attributes, context); }); }
    }
    bool Advance(const OperationContext& context)
    {
        if (context.cancelled && context.cancelled()) throw OperationCancelled();
        if (generation != fs.Generation()) throw ConnectionError("Transfer belongs to a previous SFTP connection");
        if (!measured) return ScanStep(context);
        if (source) {
            if (recovering) return VerifyRecovery(context);
            if (options.bytesPerSecond) {
                const auto now = std::chrono::steady_clock::now();
                tokens = (std::min)(32768.0, tokens + std::chrono::duration<double>(now - rateTime).count() * static_cast<double>(options.bytesPerSecond));
                rateTime = now;
                if (tokens < 32768.0) { std::this_thread::sleep_for(std::chrono::milliseconds(1)); return false; }
            }
            const auto beforeOffset = offset;
            if (prefixOffset < prefixLength) {
                const auto count = static_cast<std::size_t>((std::min)(prefixLength - prefixOffset, std::uint64_t(32768)));
                if (upload) {
                    const auto bytes = fs.Read(prefixHandle, prefixOffset, static_cast<std::uint32_t>(count), context);
                    if (!bytes || bytes->empty()) throw std::runtime_error("The existing upload prefix became shorter");
                    WriteRemote(*bytes, context); prefixOffset += bytes->size();
                } else {
                    std::array<char, 32768> block; prefixInput->read(block.data(), static_cast<std::streamsize>(count));
                    if (prefixInput->gcount() != static_cast<std::streamsize>(count)) throw std::runtime_error("The existing download prefix became shorter");
                    output->Stream().write(block.data(), static_cast<std::streamsize>(count));
                    if (!output->Stream()) throw std::runtime_error("Writing the existing download prefix failed");
                    prefixOffset += count;
                }
                if (prefixOffset == prefixLength) {
                    if (!prefixHandle.empty()) { fs.CloseHandle(prefixHandle, context); prefixHandle.clear(); }
                    prefixInput.reset();
                }
                if (options.bytesPerSecond) tokens -= static_cast<double>(count);
                Progress(context); return false;
            }
            bool end = false;
            if (upload) {
                std::array<char, 32768> buffer;
                input->read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
                const auto count = input->gcount();
                if (input->bad() || (input->fail() && !input->eof())) throw std::runtime_error("Reading local transfer stream failed");
                if (count) {
                    const std::string_view bytes(buffer.data(), static_cast<std::size_t>(count));
                    if (converter) WriteRemote(converter->Feed(bytes), context); else WriteRemote(bytes, context);
                }
                end = input->eof();
                if (end && converter) WriteRemote(converter->Finish(), context);
            } else {
                const auto bytes = fs.Read(handle, offset, 32768, context);
                end = !bytes;
                if (bytes) {
                    const auto converted = converter ? converter->Feed(*bytes) : *bytes;
                    output->Stream().write(converted.data(), static_cast<std::streamsize>(converted.size()));
                    if (!output->Stream()) throw std::runtime_error("Writing local transfer stream failed");
                    if (offset > (std::numeric_limits<std::uint64_t>::max)() - bytes->size()) throw std::overflow_error("Transfer offset exceeds its bound");
                    offset += bytes->size();
                } else if (converter) {
                    const auto tail = converter->Finish(); output->Stream().write(tail.data(), static_cast<std::streamsize>(tail.size()));
                }
            }
            Progress(context);
            if (options.bytesPerSecond) tokens -= static_cast<double>(offset - beforeOffset);
            if (!end) return false;
            fs.CloseHandle(handle, context); handle.clear();
            if ((!upload || !textMode) && offset != expectedSize) throw std::runtime_error("Transfer source size changed");
            if (!Equal(source, SourceNow(context))) throw std::runtime_error("Transfer source changed during transfer");
            if (upload) {
                RemoteMetadata(temporary, *source, destination, context);
                if (!directUpload) {
                    if (!Equal(destination, Info(target, context))) throw std::runtime_error("Remote destination changed during upload");
                    fs.Rename(temporary, Remote(target), destination.has_value(), context);
                }
                temporary.clear(); temporaryOwned = false;
            } else {
                output->Stream().flush(); if (!output->Stream()) throw std::runtime_error("Flushing local transfer stream failed");
                if (options.preserveTime && source->modified) output->SetModified(*source->modified);
                if (options.copy.preserveReadOnly && source->readOnly) output->SetReadOnly(true);
                if (!Equal(destination, local.ReadFile(target))) throw std::runtime_error("Local destination changed during download");
                output->Commit(destination.has_value(), options.copy.ignorePermissionErrors);
                output.reset();
            }
            if (durable) { if (upload) fs.DeleteFile(Remote(journal), context); else local.Remove(journal); durable = false; }
            ++stats.files; stats.bytes += offset;
            input.reset(); // Windows input handles must close before a move unlinks the source.
            if (upload && options.copy.clearArchive && !options.move) {
                if (!Equal(source, SourceNow(context))) throw std::runtime_error("Upload source changed before archive-bit clearing");
                local.ClearArchive(path, sourceLink.has_value());
            }
            if (options.move) {
                if (context.cancelled && context.cancelled()) throw OperationCancelled();
                if (!Equal(source, SourceNow(context))) throw std::runtime_error("Move source changed after publication; the source was retained");
                if (upload) local.Remove(path); else fs.DeleteFile(Remote(path), context);
            }
            if (path == stats.items[selected].path) Result(TransferItemState::Completed);
            Cleanup(); return pending.empty();
        }
        if (pending.empty()) return true;
        auto work = std::move(pending.back()); pending.pop_back(); path = work.path; target = work.target; selected = work.selected;
        if (work.depth > 256 || stats.files + stats.directories + stats.skipped >= 1000000) throw std::runtime_error("Transfer selection exceeds its traversal bound");
        if (work.walk && !work.finishDirectory) {
            std::optional<std::string> child;
            auto& walk = *work.walk;
            if (upload) {
                const auto entry = walk.local->Next(context);
                if (entry) child = entry->path.substr(path.size() + 1);
                else return pending.empty();
            } else {
                if (walk.position == walk.packet.size()) {
                    if (walk.remote->Done()) return pending.empty();
                    walk.packet = walk.remote->Next(context); walk.position = 0;
                }
                if (walk.position < walk.packet.size()) child = walk.packet[walk.position++].name;
            }
            pending.push_back(work);
            if (child) {
                Name(*child); auto mapped = transformNames ? MapCopyName(*child, upload, options.names) : *child; Name(mapped);
                pending.push_back({path + '/' + *child, target + '/' + mapped, work.depth + 1, {}, selected, {}, work.walk});
            }
            return false;
        }
        if (work.finishDirectory) {
            if (!work.walk) {
                if (upload) RemoteMetadata(Remote(target), *work.finishDirectory, {}, context);
                else if (options.preserveTime && work.finishDirectory->modified) Metadata([&] { local.SetModified(target, *work.finishDirectory->modified); });
            }
            if (options.move) {
                if (!work.walk) {
                    work.walk = std::make_shared<Walk>(options);
                    if (upload) work.walk->local = local.OpenDirectory(path, context); else work.walk->remote = fs.OpenDirectory(Remote(path), context);
                    pending.push_back(std::move(work)); return false;
                }
                bool empty;
                if (upload) empty = !work.walk->local->Next(context);
                else {
                    empty = work.walk->remote->Next(context).empty();
                    if (empty && !work.walk->remote->Done()) { pending.push_back(std::move(work)); return false; }
                }
                work.walk.reset();
                if (empty) { if (upload) local.Remove(path); else fs.RemoveDirectory(Remote(path), context); }
                else if (stats.items[selected].state == TransferItemState::Pending) Skip();
            }
            if (path == stats.items[selected].path) Result(TransferItemState::Completed);
            return pending.empty();
        }
        auto entry = upload ? local.ReadFile(path) : Info(path, context);
        if (!entry) throw std::runtime_error("Transfer source no longer exists");
        if (options.include && !options.include(*entry)) { Skip(); return pending.empty(); }
        sourceLink.reset(); sourceLinkTarget.clear();
        if (entry->type == RemoteFileType::Symlink) {
            sourceLink = entry; sourceLinkTarget = upload ? local.FileLinkTarget(path) : fs.RealPath(Remote(path), context);
            entry = SourceNow(context);
            if (!entry) throw std::runtime_error("Transfer source link has no target");
            if (entry->type != RemoteFileType::Regular) { sourceLink.reset(); sourceLinkTarget.clear(); Skip(); return pending.empty(); }
        }
        if (work.parent && !work.parent->targets.insert(target.substr(target.rfind('/') + 1)).second)
            throw std::invalid_argument("Copy name conversion maps sibling entries to the same destination");
        destination = upload ? Info(target, context) : local.ReadFile(target);
        if (options.validate) options.validate(*entry, destination);
        if (entry->type == RemoteFileType::Directory) {
            if (destination && destination->type != RemoteFileType::Directory) throw std::runtime_error("Transfer directory destination has a different type");
            if (!destination) { if (upload) fs.CreateDirectory(Remote(target), context); else local.CreateDirectory(target); }
            pending.push_back({path, target, work.depth, entry, selected}); ++stats.directories;
            auto walk = std::make_shared<Walk>(options);
            if (upload) walk->local = local.OpenDirectory(path, context); else walk->remote = fs.OpenDirectory(Remote(path), context);
            pending.push_back({path, target, work.depth, {}, selected, std::move(walk)});
            return false;
        }
        if (entry->type != RemoteFileType::Regular) throw std::runtime_error("This transfer requires an ordinary file or directory");
        textMode = options.textMode ? options.textMode(*entry) : options.copy.textMode;
        auto decision = options.copy.overwrite ? TransferDecision::Overwrite : options.existing;
        if (destination) {
            if (destination->type != RemoteFileType::Regular) throw std::runtime_error("Transfer destination is not an ordinary file");
            if (decision == TransferDecision::Ask) {
                if (!options.conflict) throw std::runtime_error("An existing destination requires an overwrite decision");
                decision = options.conflict({target, upload, *entry, *destination}, context);
            }
            if (decision == TransferDecision::Cancel) throw OperationCancelled();
            if (decision == TransferDecision::NewerOnly) {
                if (!entry->modified || !destination->modified) throw std::runtime_error("Newer-only transfers require known source and destination modification times");
                const auto& from = *entry->modified; const auto& to = *destination->modified;
                decision = from.seconds > to.seconds || (from.seconds == to.seconds && from.nanoseconds > to.nanoseconds) ? TransferDecision::Overwrite : TransferDecision::Skip;
            }
            if (decision == TransferDecision::DifferentSize) decision = entry->size == destination->size ? TransferDecision::Skip : TransferDecision::Overwrite;
            if (decision == TransferDecision::Skip) { Skip(); return pending.empty(); }
            if (decision == TransferDecision::Ask) throw std::runtime_error("No overwrite decision was supplied");
            if (decision == TransferDecision::Resume) {
                if (textMode) throw std::invalid_argument("A converted text transfer cannot resume by byte offset");
                if (destination->size > entry->size) throw std::invalid_argument("The resume destination is longer than its source");
            }
            if (decision == TransferDecision::Resume || decision == TransferDecision::Append) prefixLength = destination->size;
        }
        source = entry; offset = 0;
        appending = destination && decision == TransferDecision::Append;
        if (appending && upload && source->size > (std::numeric_limits<std::uint64_t>::max)() - prefixLength)
            throw std::overflow_error("The appended transfer exceeds its size bound");
        expectedSize = source->size + (appending && upload ? prefixLength : 0);
        if (textMode) converter.emplace(upload ? options.copy.localEol : options.copy.remoteEol,
            upload ? options.copy.remoteEol : options.copy.localEol, options.copy.removeBom, options.copy.removeCtrlZ);
        const bool allowRecovery = !sourceLink && options.resumeSupport != ResumeSupport::Off &&
            (options.resumeSupport == ResumeSupport::On || source->size >= options.resumeThreshold) &&
            !textMode && !appending && !prefixLength && !fs.Identity().empty() &&
            (!upload || (fs.Capabilities().rename && (!destination || fs.Capabilities().atomicReplace)));
        if (allowRecovery) return StartRecovery(context);
        if (upload) {
            directUpload = !fs.Capabilities().rename;
            if (directUpload && destination) throw std::runtime_error("This SFTP server cannot safely replace an existing file because it does not support rename");
            if (!directUpload && destination && !fs.Capabilities().atomicReplace)
                throw std::runtime_error("This SFTP server does not support atomic replacement; the destination was retained");
            input = local.OpenRead(path, sourceLink.has_value());
            if (prefixLength && !appending) {
                if (prefixLength > std::uint64_t((std::numeric_limits<std::streamoff>::max)())) throw std::overflow_error("Resume offset exceeds the local stream bound");
                input->seekg(static_cast<std::streamoff>(prefixLength));
                if (!*input) throw std::runtime_error("Seeking the upload resume source failed");
            }
            const auto remote = Remote(target); temporary = directUpload ? remote : remote.substr(0, remote.rfind('/') + 1) + ".winscp-" + Nonce() + ".filepart";
            handle = fs.OpenFile(temporary, 2u | 8u | 32u, context);
            temporaryOwned = true;
            if (prefixLength) prefixHandle = fs.OpenFile(Remote(target), 1, context);
        } else {
            output = local.BeginWrite(target); handle = fs.OpenFile(sourceLink ? sourceLinkTarget : Remote(path), 1, context);
            if (prefixLength) { prefixInput = local.OpenRead(target); if (!appending) offset = prefixLength; }
        }
        return false;
    }
};
TransferTask::TransferTask(LocalFiles& local, SftpFileSystem& remote, std::string directory,
    std::vector<std::string> names, bool upload, TransferOptions options, const OperationContext& context,
    const std::vector<std::string>& exactTargets)
    : state_(std::make_unique<State>(local, remote, std::move(directory), names, upload, std::move(options), context, exactTargets)) {}
TransferTask::~TransferTask() = default;
bool TransferTask::Step(const OperationContext& context)
{
    try { return state_->Advance(context); }
    catch (const OperationCancelled& failure) { if (!state_->stats.items.empty()) state_->Result(TransferItemState::Cancelled, failure.what()); state_->Cleanup(true); throw; }
    catch (const std::exception& failure) { if (!state_->stats.items.empty()) state_->Result(TransferItemState::Failed, failure.what()); state_->Cleanup(true); throw; }
    catch (...) { state_->Cleanup(true); throw; }
}
const TransferStats& TransferTask::Stats() const noexcept { return state_->stats; }
}
