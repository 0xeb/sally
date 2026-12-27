// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#if defined(__APPLE__)

#include "../QtNetworkServices.h"

#include "common/SalWinTypes.h"
#include "linux/PosixPath.h"
#include "linux/PosixVolumes.h"

#include <CoreFoundation/CoreFoundation.h>
#include <NetFS/NetFS.h>
#include <QCoreApplication>
#include <QMetaObject>
#include <dispatch/dispatch.h>

#include <atomic>
#include <cerrno>
#include <mutex>

namespace sally::qt
{
namespace
{
template <class T>
class CfOwner
{
public:
    explicit CfOwner(T value = nullptr) : value_(value) {}
    ~CfOwner()
    {
        if (value_ != nullptr)
            CFRelease(value_);
    }
    CfOwner(const CfOwner&) = delete;
    CfOwner& operator=(const CfOwner&) = delete;
    T Get() const { return value_; }

private:
    T value_;
};

CFStringRef CfText(const std::wstring& text)
{
    const std::string bytes = SalUtf8FromWide(text);
    return CFStringCreateWithBytes(nullptr, reinterpret_cast<const UInt8*>(bytes.data()), static_cast<CFIndex>(bytes.size()),
                                   kCFStringEncodingUTF8, false);
}

std::wstring PathOf(CFStringRef text)
{
    std::string bytes(static_cast<size_t>(CFStringGetMaximumSizeOfFileSystemRepresentation(text)), '\0');
    if (!CFStringGetFileSystemRepresentation(text, bytes.data(), static_cast<CFIndex>(bytes.size())))
        return std::wstring();
    return SalWidePathFromPosix(bytes.c_str());
}

std::uint32_t ErrorOf(int status)
{
    switch (status)
    {
    case EAUTH:
    case ENEEDAUTH: return ERROR_LOGON_FAILURE;
    case ENOENT:
    case ENODEV:
    case ENETFSNOSHARESAVAIL:
    case -6003: return ERROR_BAD_NET_NAME;
    case ENETFSPWDNEEDSCHANGE:
    case ENETFSPWDPOLICY:
    case ENETFSACCOUNTRESTRICTED:
    case ENETFSNOAUTHMECHSUPP:
    case -6004: return ERROR_ACCESS_DENIED;
    case EACCES:
    case EPERM:
    case EINVAL:
    case ENOMEM:
    case EBUSY: return SalWin32ErrorFromErrno(status);
    default: return ERROR_BAD_NETPATH;
    }
}

class MacShareConnection final : public QtShareConnection, public std::enable_shared_from_this<MacShareConnection>
{
public:
    explicit MacShareConnection(QtShareRequest request) : request_(std::move(request)) {}

    void Finish(QtShareResult result)
    {
        if (ended_)
            return;
        ended_ = true;
        const auto done = std::move(request_.done);
        request_ = QtShareRequest();
        if (done)
            done(result);
    }

    void Cancel() override
    {
        if (ended_)
            return;
        ended_ = true;
        request_ = QtShareRequest();
        {
            const std::lock_guard<std::mutex> held(lock_);
            cancelled_ = true;
        }
        if (id_ != nullptr && !answered_)
            NetFSMountURLCancel(id_);
    }

    void Start()
    {
        const SmbLocation& location = request_.location;
        const CfOwner<CFStringRef> text(CfText(SmbShareUrl(location, true)));
        const CfOwner<CFURLRef> url(text.Get() != nullptr ? CFURLCreateWithString(nullptr, text.Get(), nullptr) : nullptr);
        const CfOwner<CFStringRef> password(location.hasPassword ? CfText(location.password) : nullptr);
        const CfOwner<CFMutableDictionaryRef> open(
            CFDictionaryCreateMutable(nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks));
        const CfOwner<CFMutableDictionaryRef> mount(
            CFDictionaryCreateMutable(nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks));
        if (url.Get() == nullptr || open.Get() == nullptr || mount.Get() == nullptr)
        {
            Later(EINVAL);
            return;
        }
        CFDictionarySetValue(open.Get(), kNAUIOptionKey, kNAUIOptionAllowUI);
        const std::vector<std::wstring> folders = location.share.empty() ? std::vector<std::wstring>() : location.folders;
        const std::shared_ptr<MacShareConnection> self = shared_from_this();
        const int status = NetFSMountURLAsync(
            url.Get(), nullptr, nullptr, password.Get(), open.Get(), mount.Get(), &id_,
            dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^(int result, AsyncRequestID, CFArrayRef points) {
              self->answered_ = true;
              std::wstring path;
              if ((result == 0 || result == EEXIST) && points != nullptr && CFArrayGetCount(points) > 0)
                  path = PathOf(static_cast<CFStringRef>(CFArrayGetValueAtIndex(points, 0)));
              if (!path.empty())
                  for (const std::wstring& folder : folders)
                      path += L"/" + folder;
              self->Post(result, path);
            });
        if (status != 0)
            Later(status);
    }

private:
    void Later(int status) { Post(status, std::wstring()); }

    void Post(int status, const std::wstring& path)
    {
        const std::lock_guard<std::mutex> held(lock_);
        if (cancelled_ || QCoreApplication::instance() == nullptr)
            return;
        const std::shared_ptr<MacShareConnection> self = shared_from_this();
        QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [self, status, path] {
                QtShareResult result;
                result.path = path;
                result.cancelled = path.empty() && (status == userCancelled || status == ECANCELED);
                if (path.empty() && !result.cancelled)
                    result.error = ErrorOf(status);
                self->Finish(result);
            },
            Qt::QueuedConnection);
    }

    static constexpr int userCancelled = -128;
    QtShareRequest request_;
    AsyncRequestID id_ = nullptr;
    std::atomic<bool> answered_{false};
    std::mutex lock_;
    bool cancelled_ = false;
    bool ended_ = false;
};
}

std::wstring QtPlatformMountedShare(const SmbLocation& location)
{
    return SmbMountedPath(SalSmbMounts(), location);
}

std::shared_ptr<QtShareConnection> QtPlatformConnectShare(QtShareRequest request)
{
    const auto connection = std::make_shared<MacShareConnection>(std::move(request));
    connection->Start();
    return connection;
}
}

#endif
