// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SalWin32Posix.h"
#include "messages.h"
#include "remotmsg.h"
#include "plugcore/posix/message_socket_posix.h"

#include <chrono>
#include <climits>
#include <clocale>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <spawn.h>
#include <string>
#include <thread>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

extern char** environ;

namespace
{
const char* InvalidArguments =
    "Invalid arguments. Usage:\n\tfcremote [options] first second\nOptions are:\n\t-w\tWait until File Comparator "
    "closes.\n\t--wait\tWait until File Comparator closes.\n";
const char* CannotLaunch = "Unable to launch Sally.\n";
const char* CannotSend = "Cannot send message to File Comparator plugin. Ensure 'Launch on Sally start' option is set "
                         "in File Comparator configuration.\n";

void Copy(const char* utf8, wchar_t* out, size_t capacity)
{
    const size_t n = std::mbstowcs(out, utf8, capacity - 1);
    out[n == static_cast<size_t>(-1) ? 0 : n] = 0;
}

int Connect()
{
    sockaddr_un address{};
    const socklen_t length = sally::plugcore::MessageSocketAddress(MessageCenterName, address);
    const int fd = sally::plugcore::MessageSocketCreate();
    if (fd < 0)
        return -1;
    if (::connect(fd, reinterpret_cast<sockaddr*>(&address), length) != 0)
    {
        ::close(fd);
        return -1;
    }
    return fd;
}

bool LaunchSally()
{
    std::string path;
#ifdef __APPLE__
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    if (size == 0)
        return false;
    std::string raw(size, '\0');
    if (_NSGetExecutablePath(raw.data(), &size) != 0)
        return false;
    if (char* real = ::realpath(raw.c_str(), nullptr); real != nullptr)
    {
        path = real;
        std::free(real);
    }
    else
        path = raw.c_str();
#else
    char self[PATH_MAX] = {};
    const ssize_t n = ::readlink("/proc/self/exe", self, sizeof(self) - 1);
    if (n <= 0)
        return false;
    path.assign(self, static_cast<size_t>(n));
#endif
    for (int i = 0; i < 3; ++i)
    {
        const size_t slash = path.rfind('/');
        if (slash == std::string::npos)
            return false;
        path.resize(slash);
    }
#ifdef __APPLE__
    if (path.size() >= 10 && path.compare(path.size() - 10, 10, "/Resources") == 0)
        path.replace(path.size() - 10, 10, "/MacOS");
#endif
    path += "/sally-qt";
    pid_t pid = 0;
    char* argv[] = {path.data(), nullptr};
    return ::posix_spawn(&pid, path.c_str(), nullptr, nullptr, argv, environ) == 0;
}
}

int main(int argc, char** argv)
{
    std::setlocale(LC_ALL, "");
    bool wait = false;
    int first = 1, second = 2;
    bool ok = argc == 3 || argc == 4;
    if (ok && argc == 4)
    {
        if (std::strcmp(argv[1], "-w") == 0 || std::strcmp(argv[1], "--wait") == 0)
            wait = true, first = 2, second = 3;
        else
            ok = false;
    }
    if (!ok)
    {
        std::fputs(InvalidArguments, stderr);
        return -1;
    }

    int fd = Connect();
    if (fd < 0)
    {
        if (!LaunchSally())
        {
            std::fputs(CannotLaunch, stderr);
            return -1;
        }
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (fd < 0 && std::chrono::steady_clock::now() < end)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            fd = Connect();
        }
        if (fd < 0)
        {
            std::fputs(CannotSend, stderr);
            return -1;
        }
    }

    auto message = std::make_unique<CRCMessage>();
    std::memset(message.get(), 0, sizeof(CRCMessage));
    message->Size = static_cast<int>(sizeof(CRCMessage));
    message->SenderID = static_cast<int>(::getpid());
    Copy(argv[first], message->Path1, REMOTE_PATH_CAPACITY);
    Copy(argv[second], message->Path2, REMOTE_PATH_CAPACITY);
    char folder[PATH_MAX] = {};
    if (::getcwd(folder, sizeof(folder)) != nullptr)
        Copy(folder, message->CurrentDirectory, REMOTE_PATH_CAPACITY);
    char name[sizeof(message->ReleaseEvent)] = {};
    if (wait)
    {
        std::snprintf(name, sizeof(name), "fcremote-%d", static_cast<int>(::getpid()));
        std::strcpy(message->ReleaseEvent, name);
    }
    const uint32_t size = static_cast<uint32_t>(sizeof(CRCMessage));
    if (!sally::plugcore::MessageSocketWriteAll(fd, &size, sizeof(size)) ||
        !sally::plugcore::MessageSocketWriteAll(fd, message.get(), sizeof(CRCMessage)) ||
        !sally::plugcore::MessageSocketWriteAll(fd, name, std::strlen(name) + 1))
    {
        ::close(fd);
        std::fputs(CannotSend, stderr);
        return -1;
    }
    if (wait)
    {
        char released = 0;
        (void)::recv(fd, &released, 1, 0);
    }
    ::close(fd);
    return 0;
}
