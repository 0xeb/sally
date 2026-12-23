// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#ifdef SALLY_PLUGCORE_STANDALONE_PRECOMP
#include SALLY_PLUGCORE_STANDALONE_PRECOMP
#else
#include "precomp.h"
#endif

#include "messages.h"
#include "message_socket_posix.h"

#include <cerrno>
#include <chrono>
#include <map>
#include <mutex>
#include <poll.h>
#include <string>
#include <vector>

const char* CMessageCenter::Version = "2";

struct CMessageCenter::CPending
{
    std::vector<std::vector<char>> messages;
    std::vector<int> connections;
    std::vector<std::string> names;
};

namespace
{
std::mutex& WaitersLock()
{
    static std::mutex lock;
    return lock;
}
std::map<std::string, int>& Waiters()
{
    static std::map<std::string, int> waiters;
    return waiters;
}

bool ReadMessage(int fd, std::vector<char>& message, std::string& name)
{
    uint32_t size = 0;
    if (!sally::plugcore::MessageSocketReadAll(fd, &size, sizeof(size)) || size < sizeof(CMessage) ||
        size > static_cast<uint32_t>(CMessageCenter::MaxMessage) * 4)
        return false;
    message.resize(size);
    if (!sally::plugcore::MessageSocketReadAll(fd, message.data(), size))
        return false;
    name.clear();
    for (char c = 0;;)
    {
        if (!sally::plugcore::MessageSocketReadAll(fd, &c, 1))
            return false;
        if (c == 0)
            break;
        if (name.size() < 63)
            name += c;
    }
    return true;
}
}

CMessageCenter::CMessageCenter(const char* name, BOOL sender)
{
    Name = new char[std::strlen(name) + 1];
    std::strcpy(Name, name);
    ObjectName = nullptr;
    Sender = sender;
    StartupMutex = DataMutex = BufferFree = HaveMessage = FileMapping = Reciever = nullptr;
    Buffer = nullptr;
    RecieverPid = 0;
    SenderID = 0;
    Good = FALSE;
    Init();
}

CMessageCenter::~CMessageCenter()
{
    Release();
    delete[] Name;
}

BOOL CMessageCenter::Init()
{
    sockaddr_un address{};
    const socklen_t length = sally::plugcore::MessageSocketAddress(Name, address);
    Socket = sally::plugcore::MessageSocketCreate();
    if (Socket < 0)
        return Good = FALSE;
    if (Sender)
    {
        if (::connect(Socket, reinterpret_cast<sockaddr*>(&address), length) != 0)
        {
            ::close(Socket);
            Socket = -1;
            return Good = FALSE;
        }
        uid_t uid = 0;
        pid_t pid = 0;
        if (sally::plugcore::MessageSocketPeerCred(Socket, uid, pid) && pid > 0)
            RecieverPid = static_cast<DWORD>(pid);
        return Good = TRUE;
    }
#ifndef __linux__
    if (::connect(Socket, reinterpret_cast<sockaddr*>(&address), length) == 0)
    {
        ::close(Socket);
        Socket = -1;
        return Good = FALSE;
    }
    ::unlink(address.sun_path);
#endif
    if (::bind(Socket, reinterpret_cast<sockaddr*>(&address), length) != 0 || ::listen(Socket, 8) != 0)
    {
        ::close(Socket);
        Socket = -1;
        return Good = FALSE;
    }
    Pending = new CPending;
    return Good = TRUE;
}

void CMessageCenter::Release()
{
    if (Pending != nullptr)
    {
        for (int fd : Pending->connections)
            if (fd >= 0)
                ::close(fd);
        delete Pending;
        Pending = nullptr;
    }
    if (Socket >= 0)
    {
        ::close(Socket);
#ifndef __linux__
        if (!Sender && Name != nullptr)
        {
            sockaddr_un address{};
            sally::plugcore::MessageSocketAddress(Name, address);
            ::unlink(address.sun_path);
        }
#endif
    }
    Socket = -1;
    Good = FALSE;
}

void CMessageCenter::SetWaitName(const char* name)
{
    std::strncpy(WaitName, name != nullptr ? name : "", sizeof(WaitName) - 1);
    WaitName[sizeof(WaitName) - 1] = 0;
}

BOOL CMessageCenter::SendMessage(CMessage* message, BOOL)
{
    if (!Good || !Sender || message == nullptr || message->Size < static_cast<int>(sizeof(CMessage)))
        return FALSE;
    message->SenderID = static_cast<int>(::getpid());
    const uint32_t size = static_cast<uint32_t>(message->Size);
    return sally::plugcore::MessageSocketWriteAll(Socket, &size, sizeof(size)) &&
                   sally::plugcore::MessageSocketWriteAll(Socket, message, size) &&
                   sally::plugcore::MessageSocketWriteAll(Socket, WaitName, std::strlen(WaitName) + 1)
               ? TRUE
               : FALSE;
}

BOOL CMessageCenter::WaitReleased()
{
    char released = 0;
    return Good && Sender && ::recv(Socket, &released, 1, 0) >= 0 ? TRUE : FALSE;
}

BOOL CMessageCenter::WaitForMessage(BOOL& success, DWORD timeout, HANDLE cancel, BOOL& canceled)
{
    success = FALSE;
    canceled = FALSE;
    if (!Good || Sender)
        return FALSE;
    const auto start = std::chrono::steady_clock::now();
    for (;;)
    {
        if (cancel != nullptr && SalWaitForSingleObject(cancel, 0) == WAIT_OBJECT_0)
        {
            canceled = TRUE;
            return TRUE;
        }
        pollfd p{Socket, POLLIN, 0};
        const int ready = ::poll(&p, 1, 100);
        if (ready < 0 && errno != EINTR)
            return FALSE;
        if (ready > 0)
        {
            const int fd = sally::plugcore::MessageSocketAccept(Socket);
            if (fd < 0)
                continue;
            uid_t peerUid = 0;
            pid_t peerPid = 0;
            std::vector<char> message;
            std::string name;
            if (!sally::plugcore::MessageSocketPeerCred(fd, peerUid, peerPid) || peerUid != ::getuid() ||
                !ReadMessage(fd, message, name))
            {
                ::close(fd);
                continue;
            }
            Pending->messages.push_back(std::move(message));
            Pending->connections.push_back(name.empty() ? -1 : fd);
            Pending->names.push_back(name);
            if (name.empty())
                ::close(fd);
            success = TRUE;
            return TRUE;
        }
        if (timeout != INFINITE &&
            std::chrono::steady_clock::now() - start >= std::chrono::milliseconds(timeout))
            return TRUE;
    }
}

BOOL CMessageCenter::WaitForMessage(BOOL& success, DWORD timeout)
{
    BOOL canceled = FALSE;
    return WaitForMessage(success, timeout, nullptr, canceled);
}

BOOL CMessageCenter::WaitForMessage(BOOL& windowMessage)
{
    BOOL success = FALSE;
    windowMessage = FALSE;
    return WaitForMessage(success, INFINITE);
}

BOOL CMessageCenter::RecieveMessages(CMessageListener* listener)
{
    if (!Good || Sender || Pending == nullptr)
        return FALSE;
    CPending taken;
    std::swap(taken, *Pending);
    for (size_t i = 0; i < taken.messages.size(); ++i)
    {
        if (taken.connections[i] >= 0)
        {
            std::lock_guard<std::mutex> guard(WaitersLock());
            Waiters()[taken.names[i]] = taken.connections[i];
        }
        if (listener != nullptr)
            listener->RecieveMessage(reinterpret_cast<const CMessage*>(taken.messages[i].data()));
    }
    return TRUE;
}

void CMessageCenter::ReleaseWaiting(const char* name)
{
    if (name == nullptr || *name == 0)
        return;
    int fd = -1;
    {
        std::lock_guard<std::mutex> guard(WaitersLock());
        const auto found = Waiters().find(name);
        if (found == Waiters().end())
            return;
        fd = found->second;
        Waiters().erase(found);
    }
    const char released = 1;
    sally::plugcore::MessageSocketWriteAll(fd, &released, 1);
    ::close(fd);
}
