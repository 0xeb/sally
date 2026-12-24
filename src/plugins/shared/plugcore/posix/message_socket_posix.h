// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace sally::plugcore
{
inline std::string MessageSocketSession()
{
    std::string folder;
    if (const char* config = std::getenv("XDG_CONFIG_HOME"); config != nullptr && *config != 0)
        folder = config;
    else if (const char* home = std::getenv("HOME"); home != nullptr)
        folder = std::string(home) + "/.config";
    if (char* real = ::realpath(folder.c_str(), nullptr); real != nullptr)
    {
        folder = real;
        std::free(real);
    }
    std::uint64_t hash = 14695981039346656037ull;
    for (unsigned char c : folder)
        hash = (hash ^ c) * 1099511628211ull;
    char text[17];
    std::snprintf(text, sizeof(text), "%016llx", static_cast<unsigned long long>(hash));
    return text;
}

inline socklen_t MessageSocketAddress(const char* name, sockaddr_un& address)
{
    std::string id = "sally-" + std::to_string(static_cast<unsigned long>(getuid())) + "-" + MessageSocketSession() + "-";
    for (const char* c = name; *c != 0; ++c)
        id += std::isalnum(static_cast<unsigned char>(*c)) != 0 ? *c : '-';
    std::memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;
#ifdef __linux__
    const size_t n = std::min(id.size(), sizeof(address.sun_path) - 2);
    std::memcpy(address.sun_path + 1, id.data(), n);
    return static_cast<socklen_t>(offsetof(sockaddr_un, sun_path) + 1 + n);
#else
    const std::string path = "/tmp/" + id;
    const size_t n = std::min(path.size(), sizeof(address.sun_path) - 1);
    std::memcpy(address.sun_path, path.data(), n);
    address.sun_path[n] = '\0';
    return static_cast<socklen_t>(offsetof(sockaddr_un, sun_path) + n + 1);
#endif
}

inline int MessageSocketCreate()
{
#if defined(SOCK_CLOEXEC) && !defined(__APPLE__)
    return ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
#else
    const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd >= 0)
        ::fcntl(fd, F_SETFD, FD_CLOEXEC);
    return fd;
#endif
}

inline int MessageSocketAccept(int listener)
{
#if defined(SOCK_CLOEXEC) && !defined(__APPLE__)
    return ::accept4(listener, nullptr, nullptr, SOCK_CLOEXEC);
#else
    const int fd = ::accept(listener, nullptr, nullptr);
    if (fd >= 0)
        ::fcntl(fd, F_SETFD, FD_CLOEXEC);
    return fd;
#endif
}

inline bool MessageSocketPeerCred(int fd, uid_t& uid, pid_t& pid)
{
#if defined(SO_PEERCRED)
    ucred peer{};
    socklen_t size = sizeof(peer);
    if (::getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &peer, &size) != 0)
        return false;
    uid = peer.uid;
    pid = peer.pid;
    return true;
#elif defined(__APPLE__)
    uid_t euid = 0;
    gid_t egid = 0;
    if (::getpeereid(fd, &euid, &egid) != 0)
        return false;
    uid = euid;
    pid = 0;
    socklen_t size = sizeof(pid);
    (void)::getsockopt(fd, SOL_LOCAL, LOCAL_PEERPID, &pid, &size);
    return true;
#else
    (void)fd;
    uid = ::getuid();
    pid = 0;
    return true;
#endif
}

inline bool MessageSocketWriteAll(int fd, const void* data, size_t size)
{
    const char* p = static_cast<const char*>(data);
    while (size > 0)
    {
        const ssize_t n = ::send(fd, p, size, MSG_NOSIGNAL);
        if (n <= 0)
            return false;
        p += n;
        size -= static_cast<size_t>(n);
    }
    return true;
}
inline bool MessageSocketReadAll(int fd, void* data, size_t size)
{
    char* p = static_cast<char*>(data);
    while (size > 0)
    {
        const ssize_t n = ::recv(fd, p, size, 0);
        if (n <= 0)
            return false;
        p += n;
        size -= static_cast<size_t>(n);
    }
    return true;
}
}
