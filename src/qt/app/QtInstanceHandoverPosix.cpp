// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtInstanceHandover.h"

#include "common/ActivationIpcProtocol.h"
#include "common/InstanceNamespace.h"

#include <QSocketNotifier>
#include <QCryptographicHash>
#include <QFileInfo>
#include <QLockFile>

#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace sally::qt
{
namespace
{
constexpr std::size_t kHeaderBytes = 4 * sizeof(std::uint32_t);
constexpr std::uint32_t kMaxPayload = 1u << 20;

std::string SocketPath(const std::string& scope)
{
    const char* runtime = std::getenv("XDG_RUNTIME_DIR");
    const std::string folder = runtime != nullptr && *runtime != 0 ? std::string(runtime) + "/sally"
                                                                   : "/tmp/sally-" + std::to_string(getuid());
    mkdir(folder.c_str(), 0700);
    struct stat st;
    if (lstat(folder.c_str(), &st) != 0 || !S_ISDIR(st.st_mode) || st.st_uid != getuid())
        return std::string();
    if ((st.st_mode & 07777) != 0700 &&
        (chmod(folder.c_str(), 0700) != 0 || lstat(folder.c_str(), &st) != 0 || !S_ISDIR(st.st_mode) ||
         st.st_uid != getuid() || (st.st_mode & 07777) != 0700))
        return std::string();
    const auto name = sally::instance::BuildSharedObjectNameForCurrentInstance("SallyQtActivation");
    if (scope.empty()) return folder + "/" + name + ".sock";
    const auto id = QCryptographicHash::hash(QByteArray::fromStdString(name + ":" + scope), QCryptographicHash::Sha256);
    return folder + "/p-" + id.toHex().left(32).toStdString() + ".sock";
}

bool Address(const std::string& path, sockaddr_un& address)
{
    std::memset(&address, 0, sizeof address);
    address.sun_family = AF_UNIX;
    if (path.empty() || path.size() >= sizeof address.sun_path)
        return false;
    std::memcpy(address.sun_path, path.c_str(), path.size() + 1);
    return true;
}

void PutWord(std::vector<char>& out, std::uint32_t value)
{
    const char* bytes = reinterpret_cast<const char*>(&value);
    out.insert(out.end(), bytes, bytes + sizeof value);
}

std::uint32_t Word(const std::vector<char>& in, std::size_t index)
{
    std::uint32_t value = 0;
    std::memcpy(&value, in.data() + index * sizeof value, sizeof value);
    return value;
}

bool Ready(int fd, short events, int ms)
{
    pollfd p{fd, events, 0};
    return poll(&p, 1, ms) == 1 && (p.revents & events) != 0;
}

int CreateSocket(bool nonBlock)
{
#if defined(SOCK_CLOEXEC) && defined(SOCK_NONBLOCK) && !defined(__APPLE__)
    return socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | (nonBlock ? SOCK_NONBLOCK : 0), 0);
#else
    const int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd >= 0)
    {
        fcntl(fd, F_SETFD, FD_CLOEXEC);
        if (nonBlock)
            fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
    }
    return fd;
#endif
}

int AcceptSocket(int listener)
{
#if defined(SOCK_CLOEXEC) && defined(SOCK_NONBLOCK) && !defined(__APPLE__)
    return accept4(listener, nullptr, nullptr, SOCK_CLOEXEC | SOCK_NONBLOCK);
#else
    const int fd = accept(listener, nullptr, nullptr);
    if (fd >= 0)
    {
        fcntl(fd, F_SETFD, FD_CLOEXEC);
        fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
    }
    return fd;
#endif
}

class PosixInstanceHandover final : public QtInstanceHandover
{
public:
    explicit PosixInstanceHandover(std::string scope) : scope_(std::move(scope)) {}
    RegistryResult BeginStartup() override
    {
        const auto path = SocketPath(scope_);
        if (path.empty()) return RegistryResult::Error(ERROR_ACCESS_DENIED);
        gate_ = std::make_unique<QLockFile>(QString::fromStdString(path + ".startup"));
        gate_->setStaleLockTime(0);
        if (gate_->tryLock(30000)) return RegistryResult::Ok();
        return RegistryResult::Error(gate_->error() == QLockFile::LockFailedError ? ERROR_BUSY : ERROR_ACCESS_DENIED);
    }
    void EndStartup() override { gate_.reset(); }
    ~PosixInstanceHandover() override
    {
        for (auto& [fd, state] : pending_)
            close(fd);
        if (listening_ >= 0)
        {
            close(listening_);
            unlink(path_.c_str());
        }
    }

    bool HandOver(const sally::cmdline::CommandLineRequest& request, int waitMs) override
    {
        static std::uint32_t nextRequest = 0;
        const std::uint32_t requestUid = ++nextRequest;
        const std::uint32_t generation = 1;
        const std::uint32_t sender = static_cast<std::uint32_t>(getpid());
        std::vector<BYTE> payload;
        if (!BuildActivationPayload(request, requestUid, generation, sender, payload))
            return false;
        std::vector<char> message;
        PutWord(message, requestUid);
        PutWord(message, generation);
        PutWord(message, sender);
        PutWord(message, static_cast<std::uint32_t>(payload.size()));
        message.insert(message.end(), payload.begin(), payload.end());

        sockaddr_un address;
        if (!Address(SocketPath(scope_), address))
            return false;
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(waitMs);
        while (std::chrono::steady_clock::now() < until)
        {
            const int fd = CreateSocket(false);
            if (fd < 0)
                return false;
            if (connect(fd, reinterpret_cast<const sockaddr*>(&address), sizeof address) != 0)
            {
                const int error = errno;
                close(fd);
                if (error == ENOENT)
                    return false;
            }
            else
            {
                const bool sent = send(fd, message.data(), message.size(), MSG_NOSIGNAL) ==
                                  static_cast<ssize_t>(message.size());
                char answer = 0;
                const bool answered = sent && Ready(fd, POLLIN, 1000) && recv(fd, &answer, 1, 0) == 1;
                close(fd);
                if (answered && answer == 1)
                    return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        return false;
    }

    bool Listen(Take take) override
    {
        take_ = std::move(take);
        path_ = SocketPath(scope_);
        sockaddr_un address;
        if (!Address(path_, address))
            return false;
        const int fd = CreateSocket(true);
        if (fd < 0)
            return false;
        if (bind(fd, reinterpret_cast<const sockaddr*>(&address), sizeof address) != 0)
        {
            const int probe = CreateSocket(false);
            const bool alive = probe >= 0 && connect(probe, reinterpret_cast<const sockaddr*>(&address), sizeof address) == 0;
            if (probe >= 0)
                close(probe);
            if (alive || unlink(path_.c_str()) != 0 ||
                bind(fd, reinterpret_cast<const sockaddr*>(&address), sizeof address) != 0)
            {
                close(fd);
                return false;
            }
        }
        chmod(path_.c_str(), 0600);
        if (listen(fd, 8) != 0)
        {
            close(fd);
            unlink(path_.c_str());
            return false;
        }
        listening_ = fd;
        accept_ = std::make_unique<QSocketNotifier>(fd, QSocketNotifier::Read);
        QObject::connect(accept_.get(), &QSocketNotifier::activated, accept_.get(), [this] { Accept(); });
        return true;
    }

private:
    struct Peer
    {
        std::vector<char> in;
        std::unique_ptr<QSocketNotifier> notifier;
    };

    void Accept()
    {
        for (;;)
        {
            const int fd = AcceptSocket(listening_);
            if (fd < 0)
                return;
            Peer& peer = pending_[fd];
            peer.notifier = std::make_unique<QSocketNotifier>(fd, QSocketNotifier::Read);
            QObject::connect(peer.notifier.get(), &QSocketNotifier::activated, peer.notifier.get(),
                             [this, fd] { Read(fd); });
        }
    }

    void Drop(int fd)
    {
        auto found = pending_.find(fd);
        if (found == pending_.end())
            return;
        found->second.notifier->setEnabled(false);
        found->second.notifier.release()->deleteLater();
        pending_.erase(found);
        close(fd);
    }

    void Reply(int fd, char answer)
    {
        send(fd, &answer, 1, MSG_NOSIGNAL);
        Drop(fd);
    }

    void Read(int fd)
    {
        auto found = pending_.find(fd);
        if (found == pending_.end())
            return;
        std::vector<char>& in = found->second.in;
        char buffer[4096];
        for (;;)
        {
            const ssize_t got = recv(fd, buffer, sizeof buffer, 0);
            if (got > 0)
            {
                in.insert(in.end(), buffer, buffer + got);
                if (in.size() >= kHeaderBytes && Word(in, 3) > kMaxPayload)
                {
                    Reply(fd, 0);
                    return;
                }
                continue;
            }
            if (got == 0 || (errno != EAGAIN && errno != EWOULDBLOCK))
            {
                Drop(fd);
                return;
            }
            break;
        }
        if (in.size() < kHeaderBytes || in.size() < kHeaderBytes + Word(in, 3))
            return;
        sally::cmdline::CommandLineRequest request;
        const bool parsed = ParseActivationPayload(in.data() + kHeaderBytes, Word(in, 3), Word(in, 0), Word(in, 1),
                                                   Word(in, 2), request);
        Reply(fd, parsed && take_ && take_(request) ? 1 : 0);
    }

    Take take_;
    std::unique_ptr<QLockFile> gate_;
    std::string scope_;
    std::string path_;
    int listening_ = -1;
    std::unique_ptr<QSocketNotifier> accept_;
    std::map<int, Peer> pending_;
};
}

std::unique_ptr<QtInstanceHandover> MakeInstanceHandover(const std::wstring& profile, const std::string& settings)
{
    std::string scope = QString::fromStdWString(profile).toUpper().toStdString();
    if (settings != "none")
        scope += ":" + settings;
    return std::make_unique<PosixInstanceHandover>(std::move(scope));
}
}
