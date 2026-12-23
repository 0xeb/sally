// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>

#include "SalWinTypes.h"

inline int SalSocketStartup(WORD version, WSADATA* data) { return ::WSAStartup(version, data); }
inline int SalSocketCleanup() { return ::WSACleanup(); }
inline int SalSocketLastError() { return ::WSAGetLastError(); }
inline int SalCloseSocket(SOCKET s) { return ::closesocket(s); }
inline int SalIoctlSocket(SOCKET s, long command, u_long* argument) { return ::ioctlsocket(s, command, argument); }
inline const wchar_t* SalInetNtop(int family, const void* address, wchar_t* out, size_t capacity)
{
    return ::InetNtopW(family, address, out, capacity);
}
inline int SalInetPton(int family, const wchar_t* text, void* address) { return ::InetPtonW(family, text, address); }
inline int SalGetAddrInfo(const wchar_t* node, const wchar_t* service, const ADDRINFOW* hints, ADDRINFOW** result)
{
    return ::GetAddrInfoW(node, service, hints, result);
}
inline void SalFreeAddrInfo(ADDRINFOW* info) { ::FreeAddrInfoW(info); }
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <string>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

#include "SalWinTypes.h"

typedef int SOCKET;
typedef unsigned long u_long;
typedef struct sockaddr_in SOCKADDR_IN;
typedef struct sockaddr SOCKADDR;
typedef struct in_addr IN_ADDR;
typedef struct addrinfo ADDRINFOW;
struct WSADATA
{
    WORD wVersion;
    WORD wHighVersion;
};
#define INVALID_SOCKET (-1)
#define SOCKET_ERROR (-1)
#ifndef MAKEWORD
#define MAKEWORD(low, high) ((WORD)(((BYTE)(low)) | ((WORD)((BYTE)(high))) << 8))
#endif
#define SD_RECEIVE SHUT_RD
#define SD_SEND SHUT_WR
#define SD_BOTH SHUT_RDWR
#define WSAEINTR EINTR
#define WSAEWOULDBLOCK EWOULDBLOCK
#define WSAEINPROGRESS EINPROGRESS
#define WSAEALREADY EALREADY
#define WSAENOTSOCK ENOTSOCK
#define WSAEADDRINUSE EADDRINUSE
#define WSAEADDRNOTAVAIL EADDRNOTAVAIL
#define WSAENETDOWN ENETDOWN
#define WSAENETUNREACH ENETUNREACH
#define WSAECONNABORTED ECONNABORTED
#define WSAECONNRESET ECONNRESET
#define WSAENOBUFS ENOBUFS
#define WSAENOTCONN ENOTCONN
#define WSAETIMEDOUT ETIMEDOUT
#define WSAECONNREFUSED ECONNREFUSED
#define WSAEHOSTUNREACH EHOSTUNREACH

inline int SalSocketStartup(WORD version, WSADATA* data)
{
    if (data != nullptr)
        data->wVersion = data->wHighVersion = version;
    return 0;
}
inline int SalSocketCleanup() { return 0; }
inline int SalSocketLastError() { return errno; }
inline int SalCloseSocket(SOCKET s) { return ::close(s); }
inline int SalIoctlSocket(SOCKET s, long command, u_long* argument)
{
    if (command == long(FIONBIO))
    {
        const int flags = ::fcntl(s, F_GETFL, 0);
        if (flags < 0)
            return SOCKET_ERROR;
        return ::fcntl(s, F_SETFL, *argument ? (flags | O_NONBLOCK) : (flags & ~O_NONBLOCK)) < 0 ? SOCKET_ERROR : 0;
    }
    int value = int(*argument);
    const int r = ::ioctl(s, (unsigned long)command, &value);
    *argument = u_long(value);
    return r < 0 ? SOCKET_ERROR : 0;
}

namespace sal_socket_detail
{
inline std::string Narrow(const wchar_t* text)
{
    std::string out;
    for (; text != nullptr && *text != 0; text++)
    {
        const unsigned c = unsigned(*text);
        if (c < 0x80)
            out += char(c);
        else if (c < 0x800)
        {
            out += char(0xC0 | (c >> 6));
            out += char(0x80 | (c & 0x3F));
        }
        else if (c < 0x10000)
        {
            out += char(0xE0 | (c >> 12));
            out += char(0x80 | ((c >> 6) & 0x3F));
            out += char(0x80 | (c & 0x3F));
        }
        else
        {
            out += char(0xF0 | (c >> 18));
            out += char(0x80 | ((c >> 12) & 0x3F));
            out += char(0x80 | ((c >> 6) & 0x3F));
            out += char(0x80 | (c & 0x3F));
        }
    }
    return out;
}
}

inline const wchar_t* SalInetNtop(int family, const void* address, wchar_t* out, size_t capacity)
{
    char text[INET6_ADDRSTRLEN];
    if (::inet_ntop(family, address, text, sizeof(text)) == nullptr)
        return nullptr;
    const size_t length = std::char_traits<char>::length(text);
    if (out == nullptr || capacity <= length)
    {
        errno = ENOSPC;
        return nullptr;
    }
    for (size_t i = 0; i <= length; i++)
        out[i] = wchar_t(static_cast<unsigned char>(text[i]));
    return out;
}
inline int SalInetPton(int family, const wchar_t* text, void* address)
{
    return ::inet_pton(family, sal_socket_detail::Narrow(text).c_str(), address);
}
inline int SalGetAddrInfo(const wchar_t* node, const wchar_t* service, const ADDRINFOW* hints, ADDRINFOW** result)
{
    const std::string n = sal_socket_detail::Narrow(node);
    const std::string s = sal_socket_detail::Narrow(service);
    return ::getaddrinfo(node != nullptr ? n.c_str() : nullptr, service != nullptr ? s.c_str() : nullptr, hints, result);
}
inline void SalFreeAddrInfo(ADDRINFOW* info) { ::freeaddrinfo(info); }
#endif
