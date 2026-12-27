// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "DirectoryWatcher.h"
#include <array>
#include <climits>
#include <map>
#include <stdexcept>
#include <system_error>
#include <vector>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#elif defined(__linux__)
#include <poll.h>
#include <sys/inotify.h>
#include <unistd.h>
#include <cerrno>
#endif

namespace winscp {
namespace fs = std::filesystem;
struct DirectoryWatcher::State
{
    bool running = false, recursive = false;
    fs::path root;
#ifdef _WIN32
    HANDLE directory = INVALID_HANDLE_VALUE;
    OVERLAPPED pending{};
    alignas(FILE_NOTIFY_INFORMATION) std::array<unsigned char, 65536> buffer{};
    void Issue()
    {
        ResetEvent(pending.hEvent);
        if (!ReadDirectoryChangesW(directory, buffer.data(), static_cast<DWORD>(buffer.size()), recursive,
            FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_SIZE |
            FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_ATTRIBUTES, nullptr, &pending, nullptr))
            throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), "Starting directory watch failed");
    }
    void Open()
    {
        directory = CreateFileW(root.c_str(), FILE_LIST_DIRECTORY, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);
        if (directory == INVALID_HANDLE_VALUE) throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), "Opening directory watch failed");
        pending.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!pending.hEvent) throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), "Creating directory watch event failed");
        Issue(); running = true;
    }
    void Close() noexcept
    {
        if (directory != INVALID_HANDLE_VALUE) {
            CancelIoEx(directory, &pending);
            if (pending.hEvent) { DWORD transferred; GetOverlappedResult(directory, &pending, &transferred, TRUE); }
            CloseHandle(directory); directory = INVALID_HANDLE_VALUE;
        }
        if (pending.hEvent) CloseHandle(pending.hEvent);
        pending = {}; running = false;
    }
    DirectoryWatchEvent Poll(unsigned timeout)
    {
        const auto wait = WaitForSingleObject(pending.hEvent, timeout);
        if (wait == WAIT_TIMEOUT) return {};
        if (wait != WAIT_OBJECT_0) { Close(); return {false, false, true}; }
        DWORD bytes = 0;
        if (!GetOverlappedResult(directory, &pending, &bytes, FALSE)) { Close(); return {false, true, true}; }
        DirectoryWatchEvent result{bytes != 0, bytes == 0, false};
        std::size_t offset = 0;
        while (bytes && offset < bytes) {
            constexpr auto header = offsetof(FILE_NOTIFY_INFORMATION, FileName);
            if (bytes - offset < header) { result.overflow = true; break; }
            const auto* entry = reinterpret_cast<const FILE_NOTIFY_INFORMATION*>(buffer.data() + offset);
            if (entry->FileNameLength % sizeof(wchar_t) || entry->FileNameLength > bytes - offset - header) { result.overflow = true; break; }
            if (!entry->NextEntryOffset) break;
            if (entry->NextEntryOffset < header + entry->FileNameLength || entry->NextEntryOffset > bytes - offset || entry->NextEntryOffset % alignof(DWORD))
                { result.overflow = true; break; }
            offset += entry->NextEntryOffset;
        }
        try { Issue(); } catch (...) { Close(); result.lost = true; }
        return result;
    }
#elif defined(__linux__)
    int descriptor = -1, rootWatch = -1;
    std::map<int, fs::path> watches;
    void Add(const fs::path& path)
    {
        if (watches.size() >= 65536) throw std::runtime_error("Directory watch count exceeded its bound");
        const int watch = inotify_add_watch(descriptor, path.c_str(), IN_ONLYDIR | IN_DONT_FOLLOW |
            IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO | IN_CLOSE_WRITE | IN_ATTRIB |
            IN_DELETE_SELF | IN_MOVE_SELF | IN_UNMOUNT);
        if (watch < 0) throw std::system_error(errno, std::generic_category(), "Adding directory watch failed");
        watches.emplace(watch, path);
        if (path == root) rootWatch = watch;
    }
    void Open()
    {
        descriptor = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
        if (descriptor < 0) throw std::system_error(errno, std::generic_category(), "Opening directory watch failed");
        Add(root);
        if (recursive) {
            std::vector<fs::path> directories{root};
            while (!directories.empty()) {
                auto path = std::move(directories.back()); directories.pop_back();
                for (const auto& entry : fs::directory_iterator(path))
                    if (entry.symlink_status().type() == fs::file_type::directory) { Add(entry.path()); directories.push_back(entry.path()); }
            }
        }
        running = true;
    }
    void Close() noexcept
    { if (descriptor >= 0) close(descriptor); descriptor = rootWatch = -1; watches.clear(); running = false; }
    DirectoryWatchEvent Poll(unsigned timeout)
    {
        pollfd fd{descriptor, POLLIN, 0};
        const auto ready = poll(&fd, 1, static_cast<int>(timeout));
        if (!ready || (ready < 0 && errno == EINTR)) return {};
        if (ready < 0 || (fd.revents & (POLLERR | POLLHUP | POLLNVAL))) { Close(); return {false, true, true}; }
        alignas(inotify_event) std::array<char, 65536> buffer;
        DirectoryWatchEvent result;
        bool rebuild = false;
        for (unsigned block = 0; block < 64; ++block) {
            const auto count = read(descriptor, buffer.data(), buffer.size());
            if (count < 0 && errno == EINTR) continue;
            if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
            if (count <= 0) { Close(); return {result.changed, true, true}; }
            std::size_t offset = 0;
            while (offset < static_cast<std::size_t>(count)) {
                if (static_cast<std::size_t>(count) - offset < sizeof(inotify_event)) { result.overflow = true; break; }
                const auto* event = reinterpret_cast<const inotify_event*>(buffer.data() + offset);
                if (event->len > static_cast<std::size_t>(count) - offset - sizeof(inotify_event)) { result.overflow = true; break; }
                if (event->mask & IN_Q_OVERFLOW) { result.overflow = true; rebuild = true; }
                else if (watches.count(event->wd)) {
                    result.changed = true;
                    if (event->wd == rootWatch && (event->mask & (IN_IGNORED | IN_DELETE_SELF | IN_MOVE_SELF | IN_UNMOUNT)))
                        { Close(); return {true, true, true}; }
                    if ((event->mask & (IN_IGNORED | IN_DELETE_SELF | IN_MOVE_SELF | IN_UNMOUNT)) ||
                        (recursive && (event->mask & IN_ISDIR) && (event->mask & (IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO)))) rebuild = true;
                }
                offset += sizeof(inotify_event) + event->len;
            }
            if (block == 63) { result.overflow = true; rebuild = true; }
        }
        if (rebuild) {
            Close();
            try { Open(); result.overflow = true; }
            catch (...) { Close(); result.lost = true; }
        }
        return result;
    }
#else
    void Open() { throw std::runtime_error("Directory watcher is not implemented for this platform"); }
    void Close() noexcept { running = false; }
    DirectoryWatchEvent Poll(unsigned) { return {}; }
#endif
};
DirectoryWatcher::DirectoryWatcher() : state_(std::make_unique<State>()) {}
DirectoryWatcher::~DirectoryWatcher() { Stop(); }
void DirectoryWatcher::Start(const fs::path& root, bool recursive)
{
    Stop(); state_->root = fs::canonical(root); state_->recursive = recursive;
    try { state_->Open(); } catch (...) { state_->Close(); throw; }
}
DirectoryWatchEvent DirectoryWatcher::Poll(std::chrono::milliseconds timeout)
{
    if (timeout.count() < 0 || timeout.count() > INT_MAX) throw std::invalid_argument("Directory watch poll timeout is invalid");
    return state_->running ? state_->Poll(static_cast<unsigned>(timeout.count())) : DirectoryWatchEvent{};
}
void DirectoryWatcher::Stop() noexcept { state_->Close(); }
bool DirectoryWatcher::Running() const noexcept { return state_->running; }
}
