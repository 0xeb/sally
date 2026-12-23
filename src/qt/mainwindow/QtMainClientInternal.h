// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtMainClient.h"
#include "../dialogs/QtProgressDialog.h"
#include "../platform/QtPlatformServices.h"
#include "common/ChangeDirectoryPath.h"
#include "common/IEnvironment.h"
#include "common/OperationEngine.h"
#include "common/PathModel.h"
#include "common/SpeedLimit.h"
#include "common/SpeedMeter.h"

#include <QPointer>
#include <map>
#include <QUrl>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

class QMimeData;

namespace sally::qt
{

std::vector<std::wstring> ClipboardFiles(const QMimeData* data, bool* cut);

inline DWORD OperationClock()
{
    static const auto start = std::chrono::steady_clock::now();
    return static_cast<DWORD>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count());
}

inline ChangeDirTextServices PathTextServices()
{
    ChangeDirTextServices services;
    services.pathFromFileUrl = [](const std::wstring& url, std::wstring& local) {
        local = QUrl(QString::fromStdWString(url)).toLocalFile().toStdWString();
        return !local.empty();
    };
    services.expandVariables = [](const std::wstring& text, std::wstring& expanded) {
        return gEnvironment != nullptr && gEnvironment->ExpandEnvironmentStrings(text.c_str(), expanded).success;
    };
#if !defined(_WIN32)
    services.posixVariable = [](const std::wstring& name, std::wstring& value) {
        return gEnvironment != nullptr && gEnvironment->GetVariable(name.c_str(), value).success;
    };
#endif
    return services;
}

inline std::wstring ArchiveTypedPath(const std::wstring& typed, const std::wstring& base)
{
    constexpr PathFlavor flavor = NativePathFlavor();
    std::wstring path = typed;
    if (flavor == PathFlavor::Windows)
        for (wchar_t& c : path)
            if (c == L'/')
                c = L'\\';
    if (!path.empty() && PathRootLength(flavor, path) == 0)
        path = PathJoin(flavor, base, path);
    return path;
}

struct CopyStatus
{
    std::mutex lock;
    SalSpeedMeter<SalTransferSpeedTraits> transfer;
    SalSpeedMeter<SalProgressSpeedTraits> progress;
    std::uint64_t transferred = 0;
    std::uint64_t fileDone = 0;
    BOOL useSpeedLimit = FALSE;
    DWORD speedLimit = 1;
    SalSpeedLimitBrake brake;

    int LimitBufferSize(int bufferSize) const { return SalLimitBufferSize(useSpeedLimit, speedLimit, FALSE, 0, bufferSize); }
    void InitSpeedMeters(DWORD now)
    {
        transfer.JustConnected(now);
        progress.JustConnected(now);
        if (useSpeedLimit)
            brake.Restart(now);
    }

    void Add(std::uint64_t bytes, bool data, DWORD maxPacket)
    {
        const DWORD now = OperationClock();
        while (bytes > 0)
        {
            const DWORD part = static_cast<DWORD>(bytes > 0x40000000u ? 0x40000000u : bytes);
            if (data)
            {
                transfer.BytesReceived(part, now, maxPacket);
                transferred += part;
            }
            progress.BytesReceived(part, now, maxPacket);
            bytes -= part;
        }
    }
};

struct FileCopyJob final : IFileCopyProgress
{
    std::shared_ptr<CopyStatus> status;
    std::atomic<bool> paused{false}, cancel{false}, done{false};
    std::mutex threadLock;
    std::uint64_t threadId = 0;
    bool background = false;
    bool handled = false;

    void Started()
    {
        std::lock_guard<std::mutex> hold(threadLock);
        threadId = QtPlatformCurrentThreadId();
        if (background)
            QtPlatformSetThreadBackground(threadId, true);
    }
    void SetBackground(bool on)
    {
        std::lock_guard<std::mutex> hold(threadLock);
        background = on;
        QtPlatformSetThreadBackground(threadId, on);
    }
    PaneFileCopy::State state = PaneFileCopy::State::Running;
    std::uint64_t transferredAtStart = 0;
    std::thread thread;

    bool IsCancellationRequested() const override { return cancel.load(); }
    std::atomic<int> limitBufferSize{static_cast<int>(PaneFileCopyBuffer)};

    void OnProgress(std::uint64_t bytes, std::uint64_t) override
    {
        while (paused.load() && !cancel.load())
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        std::unique_lock<std::mutex> hold(status->lock);
        if (bytes < status->fileDone)
        {
            status->transferred = transferredAtStart + bytes;
            status->fileDone = bytes;
        }
        if (bytes > status->fileDone)
        {
            const DWORD block = static_cast<DWORD>(bytes - status->fileDone);
            status->fileDone = bytes;
            const int bufferSize = static_cast<int>(PaneFileCopyBuffer);
            const DWORD maxPacket = static_cast<DWORD>(status->LimitBufferSize(bufferSize));
            DWORD now = OperationClock();
            DWORD forMeters = block;
            int limit = bufferSize;
            if (status->useSpeedLimit)
            {
                const DWORD sleep = status->brake.Block(status->speedLimit, FALSE, 0, block, bufferSize, &limit, now, forMeters);
                if (sleep > 0)
                {
                    hold.unlock();
                    for (DWORD slept = 0; slept < sleep && !cancel.load(); slept += 20)
                        std::this_thread::sleep_for(std::chrono::milliseconds(std::min<DWORD>(20, sleep - slept)));
                    hold.lock();
                    now = OperationClock();
                }
            }
            else
                limit = status->LimitBufferSize(bufferSize);
            limitBufferSize = limit;
            status->transfer.BytesReceived(forMeters, now, maxPacket);
            status->transferred += block;
            status->progress.BytesReceived(forMeters, now, maxPacket);
        }
    }
    ~FileCopyJob()
    {
        if (thread.joinable())
        {
            cancel = true;
            thread.join();
        }
    }
};

struct QtMainClient::CopyRun
{
    int panel = 0;
    bool treeSource = false;
    tabs::PanelTabSet::DestinationIdentity destinationOwner;
    bool incomplete = false;
    PaneLeftBehind left;
    std::map<std::wstring, bool> volumeStreams;
    bool streamsLostAll = false, skipAllStreamsLost = false, ignoreAllStreamLists = false, skipAllStreamLists = false,
         skipAllStreamRead = false, skipAllStreamWrite = false;
    void LeaveBehind(const std::wstring& source)
    {
        incomplete = true;
        left.Add(NativePathFlavor(), source);
    }
    bool move = false;
    bool remove = false;
    std::shared_ptr<const MaskGroup> recycleMasks;
    std::vector<PaneCopyItem> plan;
    size_t next = 0;
    bool overwriteAll = false;
    bool dirOverwriteAll = false, skipAllDirOver = false;
    bool skipAll = false;
    bool skipAllOpenIn = false, skipAllOpenOut = false, skipAllDirExists = false, skipAllDirCreate = false, skipAllDelete = false,
         skipAllMove = false, deleteHiddenAll = false, skipAllHidden = false;
    bool skipAllRead = false, skipAllWrite = false, overwriteHiddenAll = false, skipAllGetTime = false, ignoreAllGetTime = false,
         skipAllSetTime = false, ignoreAllSetTime = false;
    PaneFileCopyDisk disk;
    DWORD clearReadonlyMask = 0xFFFFFFFF;
    std::wstring targetFolder;
    std::wstring sourceFolder;
    std::wstring nextFocus;
    std::wstring queueSubject;
    QPointer<QtProgressDialog> progress;
    std::shared_ptr<CopyStatus> status = std::make_shared<CopyStatus>();
    std::uint64_t totalSize = 0, totalFileSize = 0, totalDone = 0;
    bool paused = false, cancelled = false;
    bool background = false;
    bool noBeep = false;
    std::shared_ptr<FileCopyJob> job;
    std::shared_ptr<std::function<void()>> pollHold;
    std::shared_ptr<std::function<void()>> copyHold;
    QWidget* owner = nullptr;
    PaneCopyOptions options;
    PaneCopyFilter filter;
    std::set<std::wstring> createdFolders;
    PaneCopyTargetVolume volume;
    bool skipAllTooBig = false;
    bool ignoreAllDirTime = false;
    std::wstring typedTarget;
    std::function<void(bool)> ended;
    std::wstring shown, shownAs;
    std::wstring Shown(std::wstring name) const
    {
        const size_t at = shown.empty() ? std::wstring::npos : name.find(shown);
        return at == std::wstring::npos ? name : name.replace(at, shown.size(), shownAs);
    }
    bool changeCase = false;
    bool convert = false;
    PaneConvertTable convertTable = PaneConvertIdentity();
    PaneConvertEol convertEol = PaneConvertEol::None;
    std::shared_ptr<PaneConvertReplacement> convertPending;
    bool skipAllOverwrite = false;
};

}
