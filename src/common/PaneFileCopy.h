// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// One file copied as native's DoCopyFile copies it on a local disk (its synchronous loop,
// DoCopyFileLoopOrig, and CheckTailOfOutFile), over IFileSystem's handles, toolkit-neutral and
// resumable: Run copies until the file is done or a question is due; the caller asks it (or
// answers it from its "All" and "Skip All" choices: CWorkerState's), calls Answer, then Run again.
// Run may go on another thread than the questions, one call at a time.
//
// The order is native's: the source opened (an error: "Error Opening File" with its name), the
// target created new; one that exists asks to be overwritten (COverwriteDlg), a hidden or system
// one asks again (CHiddenOrSystemDlg), then it is truncated in place, or deleted and created again
// where truncating does not work (mustDeleteFileBeforeOverwrite); any other failure "Error Opening
// File" with the target's name. The whole size allocated first when it is larger than a buffer
// (allocWholeFileOnStart); the bytes read and written a buffer at a time: a read that fails asks
// "Error Reading File" (the source), a write "Error Writing File" (the target, a short write the
// disk full); Retry opens the failed side again and goes on where it stopped once the target's tail
// still matches the source, else copies the file again; Skip and Cancel remove the partial target.
// Then the source's last write time and attributes (the archive bit set, read-only kept unless
// masked out) on the target.
//
// The Copy dialog's options: "Overwrite Older" first looks for the target and leaves the file out,
// unasked, when the source is not newer (whole seconds); at the overwrite question it answers
// itself - Yes when the source is newer, Skip otherwise (OverwriteOlderAnswer); "Copy Attributes"
// keeps the source's attributes as they are (the archive bit not set).
//
// Alternate data streams (DoCopyADS; SetStreams says which volumes have them): copied after the file's own bytes and
// before its time is set, which writing a stream would change. To a volume without them the loss is asked about
// first, before anything is written, unless every stream is one the system makes again (Zone.Identifier ...).

#include "FileStreamNames.h"
#include "IFileSystem.h"
#include "PaneCopyOptions.h"

#include <chrono>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

enum class PaneFileCopyAsk
{
    None,
    OpenSource,              // IDS_ERROROPENINGFILE, the source (Retry, Skip, Skip All, Cancel; SkipAllFileOpenIn)
    Overwrite,               // the target exists: COverwriteDlg (Yes, All, Skip, Skip All, Cancel; SkipAllOverwrite)
    OverwriteHiddenOrSystem, // IDS_CONFIRMFILEOVERWRITING, IDS_WANTOVERWRITESHFILE (Yes, All, Skip, Skip All, Cancel)
    OpenTarget,              // IDS_ERROROPENINGFILE, the target (SkipAllFileOpenOut)
    DeleteTarget,            // IDS_ERRORDELETINGFILE, the target that had to go first (SkipAllFileOpenOut)
    Read,                    // IDS_ERRORREADINGFILE, the source (SkipAllFileRead)
    Write,                   // IDS_ERRORWRITINGFILE, the target (SkipAllFileWrite)
    GetFileTime,             // IDS_ERRORGETTINGFILETIME, the source (Retry, Ignore, Ignore All, Skip, Skip All, Cancel)
    SetFileTime,             // IDS_ERRORSETTINGFILETIME, the target (the same)
    ListStreams,             // IDS_ERRORREADINGADS, the source (Retry, Ignore, Ignore All, Skip, Skip All, Cancel)
    StreamsLost,             // CConfirmADSLossDlg, the source and lostStreams() (Yes, All, Skip, Skip All, Cancel)
    ReadStream,              // IDS_ERRORREADINGADS, the source's stream (Retry, Skip, Skip All, Cancel)
    WriteStream,             // IDS_ERRORWRITINGADS, the target's stream (the same)
};

enum class PaneFileCopyAnswer
{
    Retry,  // also Yes to the overwrite questions
    Ignore, // the file times' questions
    Skip,
    Cancel,
};

// what native learns about a target disk on its first files and keeps for the rest of the operation
struct PaneFileCopyDisk
{
    int mustDeleteFileBeforeOverwrite = 0; // 0 to check, 1 yes, 2 no
    int allocWholeFileOnStart = 0;         // 0 to check, 1 yes, 2 no
};

const std::uint32_t PaneFileCopyBuffer = 10 * 32768;   // OPERATION_BUFFER
const std::uint32_t PaneFileCopyTailMin = 32 * 1024;   // RETRYCOPY_TAIL_MINSIZE
const std::uint32_t PaneFileCopyTailMax = 1024 * 1024; // ASYNC_COPY_BUF_SIZE
const std::uint32_t PaneFileCopyTailTime = 3000;       // RETRYCOPY_TESTINGTIME, ms

// CheckTailOfOutFile, synchronous: the target's last bytes before 'offset' read back against the
// source's (two blocks at least, growing while reading is fast, for up to three seconds), then the
// source at 'inOffset' and the target at 'offset'; a target that cannot be read passes when
// 'ignoreOutReadError' (the source failed, the target stayed open)
inline bool PaneFileCopyTailMatches(IFileSystem& fs, HANDLE in, HANDLE out, std::uint64_t offset, std::uint64_t inOffset,
                                    bool ignoreOutReadError)
{
    using Clock = std::chrono::steady_clock;
    auto ms = [](Clock::time_point a, Clock::time_point b) {
        return static_cast<std::int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(b - a).count());
    };
    std::vector<char> bufIn(PaneFileCopyTailMax), bufOut(PaneFileCopyTailMax);
    Clock::time_point startTime = Clock::now(), lastRoundStartTime{};
    std::uint64_t lastOffset = offset;
    int roundNum = 1;
    std::uint32_t curBufSize = PaneFileCopyTailMin, lastRoundBufSize = 0;
    bool searchLongLastingBlock = true;
    bool ok = false;
    for (;;)
    {
        const Clock::time_point roundStartTime = Clock::now();
        ok = false;
        const std::uint64_t start = lastOffset > curBufSize ? lastOffset - curBufSize : 0;
        const DWORD size = static_cast<DWORD>(lastOffset - start);
        if (size == 0)
        {
            ok = true; // nothing (more) to check
            break;
        }
        DWORD read = 0;
        if (fs.SeekHandle(in, static_cast<std::int64_t>(start), FILE_BEGIN, nullptr).success &&
            fs.SeekHandle(out, static_cast<std::int64_t>(start), FILE_BEGIN, nullptr).success)
        {
            const FileResult outRead = fs.ReadFromHandle(out, bufOut.data(), size, &read);
            if (outRead.success && read == size)
            {
                const FileResult inRead = fs.ReadFromHandle(in, bufIn.data(), size, &read);
                if (inRead.success && read == size && std::memcmp(bufIn.data(), bufOut.data(), size) == 0)
                    ok = true;
            }
            else if (ignoreOutReadError)
            {
                ok = true;
                break;
            }
        }
        if (!ok)
            break;
        lastOffset = start;
        const std::uint32_t curBufSizeBackup = curBufSize;
        if (roundNum > 1)
        {
            const Clock::time_point ti = Clock::now();
            if (searchLongLastingBlock)
            {
                const std::int64_t t1 = ms(lastRoundStartTime, roundStartTime);
                const std::int64_t t2 = ms(roundStartTime, ti);
                if (roundNum == 2 && t1 > 300 && 10 * t2 < t1)
                    startTime = roundStartTime; // the first block waited for the disk: the time counted from here
                else if (t2 > 1000 && ((std::int64_t(curBufSize) * 10) / lastRoundBufSize) * t1 < t2)
                {
                    // one unexpectedly long block (the disk busy): not counted, once
                    searchLongLastingBlock = false;
                    startTime += std::chrono::milliseconds(t2 - (std::int64_t(curBufSize) * t1) / lastRoundBufSize);
                }
            }
            if (ms(startTime, ti) > PaneFileCopyTailTime)
                break; // read long enough, after the two rounds
            if (ms(roundStartTime, ti) < 300 && curBufSize < PaneFileCopyTailMax)
            {
                curBufSize *= 2; // reading fast: larger blocks, fewer seeks back
                if (curBufSize > PaneFileCopyTailMax)
                    curBufSize = PaneFileCopyTailMax;
            }
        }
        roundNum++;
        lastRoundStartTime = roundStartTime;
        lastRoundBufSize = curBufSizeBackup;
    }
    if (ok)
        ok = fs.SeekHandle(in, static_cast<std::int64_t>(inOffset), FILE_BEGIN, nullptr).success &&
             fs.SeekHandle(out, static_cast<std::int64_t>(offset), FILE_BEGIN, nullptr).success;
    return ok;
}

class PaneFileCopy
{
public:
    enum class State
    {
        Running,
        Ask,       // asked(), error(), askedPath(): the question; then Answer and Run
        Done,
        Skipped,   // the file left out (Move keeps its source)
        Cancelled, // the operation stops
    };

    // 'fileSize' the plan's (op->FileSize), 'attributes' the source's (op->Attr), the target's
    // attributes then (attributes & clearReadonlyMask) | FILE_ATTRIBUTE_ARCHIVE
    PaneFileCopy(IFileSystem& fs, PaneFileCopyDisk& disk, std::wstring source, std::wstring target, std::uint64_t fileSize,
                 DWORD attributes, DWORD clearReadonlyMask = 0xFFFFFFFF, std::uint32_t bufferSize = PaneFileCopyBuffer)
        : fs_(fs), disk_(disk), source_(std::move(source)), target_(std::move(target)), fileSize_(fileSize),
          attributes_(attributes), clearReadonlyMask_(clearReadonlyMask), bufferSize_(bufferSize), buffer_(bufferSize)
    {
    }
    ~PaneFileCopy() { Close(); }
    PaneFileCopy(const PaneFileCopy&) = delete;
    PaneFileCopy& operator=(const PaneFileCopy&) = delete;

    State state() const { return state_; }
    PaneFileCopyAsk asked() const { return asked_; }
    DWORD error() const { return error_; }
    const std::wstring& askedPath() const
    {
        if (asked_ == PaneFileCopyAsk::ReadStream || asked_ == PaneFileCopyAsk::WriteStream)
            return streamPath_;
        if (asked_ == PaneFileCopyAsk::ListStreams || asked_ == PaneFileCopyAsk::StreamsLost)
            return source_;
        return asked_ == PaneFileCopyAsk::OpenSource || asked_ == PaneFileCopyAsk::Read || asked_ == PaneFileCopyAsk::GetFileTime
                   ? source_
                   : target_;
    }
    std::uint64_t done() const { return done_; } // the bytes copied of this file (operationDone)
    // the next block's size (limitBufferSize: the speed limit's, at most the buffer), asked before
    // each read; none: the buffer
    void SetBlockLimit(std::function<std::uint32_t()> limit) { blockLimit_ = std::move(limit); }

    // the Copy dialog's options (script->OverwriteOlder, script->CopyAttrs)
    void SetOptions(bool overwriteOlder, bool copyAttrs)
    {
        overwriteOlder_ = overwriteOlder;
        copyAttrs_ = copyAttrs;
    }
    // whether the source's and the target's volume have alternate data streams (neither: they are not looked for, also
    // with the dialog's "Ignore alternate data streams"); 'sourceIsNetwork' for AdsPolicy.h's known false errors
    void SetStreams(bool source, bool target, bool sourceIsNetwork = false)
    {
        sourceStreams_ = source;
        targetStreams_ = target;
        sourceIsNetwork_ = sourceIsNetwork;
    }
    const std::wstring& lostStreams() const { return lostStreams_; } // StreamsLost: their names, ", " between them
    // The copy of a folder's streams alone (DoCopyADS for a folder): 'target' was just created, and is removed on Skip and
    // Cancel. Its time, attributes and contents are the caller's
    void SetFolder()
    {
        folder_ = true;
        created_ = true;
    }
    // whether there is anything for it: named streams, or a list that fails with an error to be told
    static bool FolderHasStreams(IFileSystem& fs, const std::wstring& folder, bool isNetwork)
    {
        const HANDLE in = OpenFolder(fs, folder);
        if (in == INVALID_HANDLE_VALUE)
            return sally::streams::ListErrorMatters(folder, SalGetLastError(), isNetwork);
        std::vector<FileStreamEntry> entries;
        const FileResult listed = fs.GetHandleStreams(in, entries);
        fs.CloseFileHandle(in);
        if (!listed.success)
            return listed.errorCode != ERROR_CALL_NOT_IMPLEMENTED && sally::streams::ListErrorMatters(folder, listed.errorCode, isNetwork);
        for (const FileStreamEntry& entry : entries)
            if (!sally::streams::IsFileContents(entry.name))
                return true;
        return false;
    }
    // the file left out by "Overwrite Older" before anything was opened (its size counted as done)
    bool skippedOlder() const { return skippedOlder_; }

    enum class OlderAnswer
    {
        Overwrite, // IDYES: the source is newer
        Skip,      // IDB_SKIP: the target is as new or newer
        Ask,       // a time could not be read: the question is put
    };
    // At the overwrite question with "Overwrite Older" (GetFileOverwriteInfo's times, the source's
    // from its open handle, the target's opened for it): the answer DoCopyFile gives itself
    OlderAnswer OverwriteOlderAnswer()
    {
        FILETIME sourceTime{}, targetTime{};
        bool failed = in_ == INVALID_HANDLE_VALUE || !fs_.GetHandleFileTime(in_, nullptr, nullptr, &sourceTime).success;
        const HANDLE target = fs_.CreateFile(target_.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (target == INVALID_HANDLE_VALUE)
            failed = true;
        else
        {
            if (!fs_.GetHandleFileTime(target, nullptr, nullptr, &targetTime).success)
                failed = true;
            fs_.CloseFileHandle(target);
        }
        if (failed)
            return OlderAnswer::Ask;
        return PaneSourceIsNewer(sourceTime, targetTime) ? OlderAnswer::Overwrite : OlderAnswer::Skip;
    }

    // the progress reported a buffer at a time (the caller's speed meters and bars; a pause waits in
    // it); its cancellation asked for between the buffers
    State Run(IFileCopyProgress* progress)
    {
        progress_ = progress;
        state_ = State::Running;
        while (state_ == State::Running)
            Step();
        return state_;
    }

    // 'shown': the question was put to the user (native closes the source while it asks and opens it
    // again after); answered from an earlier "All" the source stays open
    void Answer(PaneFileCopyAnswer answer, bool shown = true)
    {
        if (state_ != State::Ask)
            return;
        const PaneFileCopyAsk asked = asked_;
        asked_ = PaneFileCopyAsk::None;
        state_ = State::Running;
        if (answer == PaneFileCopyAnswer::Cancel)
        {
            Finish(State::Cancelled);
            return;
        }
        if (answer == PaneFileCopyAnswer::Skip)
        {
            Finish(State::Skipped);
            return;
        }
        switch (asked)
        {
        case PaneFileCopyAsk::OpenSource: phase_ = Phase::OpenSource; break;
        case PaneFileCopyAsk::Overwrite:
        case PaneFileCopyAsk::OverwriteHiddenOrSystem:
            if (shown)
                CloseIn();
            phase_ = asked == PaneFileCopyAsk::Overwrite ? Phase::OverwriteReopen : Phase::HiddenReopen;
            break;
        case PaneFileCopyAsk::OpenTarget:
        case PaneFileCopyAsk::DeleteTarget: phase_ = Phase::CreateTarget; break; // the target created anew (asks again if it exists)
        case PaneFileCopyAsk::Read: phase_ = Phase::RetryRead; break;
        case PaneFileCopyAsk::Write:
            if (closeFailed_) // written at its close: removed and copied again
            {
                closeFailed_ = false;
                CopyAgain();
            }
            else
                phase_ = Phase::RetryWrite;
            break;
        case PaneFileCopyAsk::GetFileTime:
            if (answer == PaneFileCopyAnswer::Ignore)
                ignoreFileTime_ = true;
            phase_ = Phase::FileTime;
            break;
        case PaneFileCopyAsk::SetFileTime: phase_ = answer == PaneFileCopyAnswer::Ignore ? Phase::CloseTarget : Phase::FileTime; break;
        case PaneFileCopyAsk::ListStreams:
            if (answer == PaneFileCopyAnswer::Ignore)
                sourceStreams_ = false;
            phase_ = folder_ && in_ == INVALID_HANDLE_VALUE ? Phase::OpenSource : Phase::ListStreams;
            break;
        case PaneFileCopyAsk::StreamsLost:
            sourceStreams_ = false; // Yes: copied without them
            phase_ = Phase::CreateTarget;
            break;
        case PaneFileCopyAsk::ReadStream:
        case PaneFileCopyAsk::WriteStream: phase_ = Phase::Streams; break; // the same stream from its start
        case PaneFileCopyAsk::None: break;
        }
    }

private:
    enum class Phase
    {
        OpenSource,
        ListStreams,
        CreateTarget,
        OverwriteReopen,
        HiddenReopen,
        OverwriteInPlace,
        Allocate,
        Copy,
        WriteBlock,
        RetryRead,
        RetryWrite,
        AfterLoop,
        Streams,
        FileTime,
        CloseTarget,
    };

    void Ask(PaneFileCopyAsk asked, DWORD error)
    {
        asked_ = asked;
        error_ = error;
        state_ = State::Ask;
    }

    bool CancelRequested()
    {
        if (progress_ == nullptr)
            return false;
        progress_->OnProgress(done_, fileSize_); // WaitIfSuspended
        return progress_->IsCancellationRequested();
    }

    void CloseIn()
    {
        if (in_ != INVALID_HANDLE_VALUE)
            fs_.CloseFileHandle(in_);
        in_ = INVALID_HANDLE_VALUE;
    }
    void CloseOut()
    {
        if (out_ != INVALID_HANDLE_VALUE)
        {
            if (wholeFileAllocated_)
                fs_.SetHandleEnd(out_); // the allocated rest not written
            fs_.CloseFileHandle(out_);
        }
        out_ = INVALID_HANDLE_VALUE;
    }
    void Close()
    {
        CloseIn();
        CloseOut();
    }

    // SKIP_COPY, COPY_ERROR: the partial target removed; before it was created nothing is
    void Finish(State state)
    {
        Close();
        if (created_ && folder_)
            fs_.RemoveDirectory(target_.c_str());
        else if (created_)
            fs_.DeleteFile(target_.c_str());
        created_ = false;
        state_ = state;
    }

    // COPY_AGAIN: from the start, the target removed (unless it is gone already)
    void CopyAgain(bool removeTarget = true)
    {
        Close();
        if (removeTarget)
            fs_.DeleteFile(target_.c_str());
        created_ = false;
        done_ = 0;
        pending_ = 0;
        skipAllocWholeFileOnStart_ = false;
        targetCannotOpenForWrite_ = false;
        phase_ = Phase::OpenSource;
    }

    // DoCopyFile's "Overwrite Older" check before the source is opened: the target found under its
    // own name (not a short-name match) and not a folder, the source still a file and not newer
    bool SourceNotNewer()
    {
        WIN32_FIND_DATAW target{}, source{};
        HANDLE find = fs_.FindFirstFile(target_.c_str(), &target);
        if (find == INVALID_HANDLE_VALUE)
            return false;
        fs_.CloseFind(find);
        // the name found ends the target's path (whatever its separators): its own letters kept
        // (CorrectCaseOfTgtName)
        const std::wstring found = target.cFileName;
        const size_t at = target_.size() >= found.size() ? target_.size() - found.size() : std::wstring::npos;
        if (at == std::wstring::npos || (at > 0 && target_[at - 1] != L'\\' && target_[at - 1] != L'/') ||
            !SameNameNoCase(target_.substr(at), found.c_str()) || (target.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
            return false;
        target_.replace(at, found.size(), found);
        find = fs_.FindFirstFile(source_.c_str(), &source);
        if (find == INVALID_HANDLE_VALUE)
            return false;
        fs_.CloseFind(find);
        return (source.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0 && !PaneSourceIsNewer(source.ftLastWriteTime, target.ftLastWriteTime);
    }
    static bool SameNameNoCase(const std::wstring& a, const wchar_t* b)
    {
        // _wcsicmp: ASCII letters folded
        auto fold = [](wchar_t c) { return c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c + (L'a' - L'A')) : c; };
        size_t i = 0;
        for (; i < a.size() && b[i] != 0; i++)
            if (fold(a[i]) != fold(b[i]))
                return false;
        return i == a.size() && b[i] == 0;
    }

    bool ClearTargetReadOnly(DWORD attr)
    {
        if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_READONLY) != 0)
            return fs_.SetFileAttributes(target_.c_str(), attr & ~FILE_ATTRIBUTE_READONLY).success;
        return false;
    }

    static HANDLE OpenFolder(IFileSystem& fs, const std::wstring& folder)
    {
        return fs.CreateFile(folder.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS,
                             nullptr);
    }
    HANDLE OpenSourceHandle()
    {
        return fs_.CreateFile(source_.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                              FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    }
    HANDLE OpenTargetHandle(DWORD access, DWORD disposition)
    {
        return fs_.CreateFile(target_.c_str(), access, 0, nullptr, disposition, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    }

    void Step()
    {
        switch (phase_)
        {
        case Phase::OpenSource:
        {
            if (folder_)
            {
                in_ = sourceStreams_ ? OpenFolder(fs_, source_) : INVALID_HANDLE_VALUE;
                if (sourceStreams_ && in_ == INVALID_HANDLE_VALUE)
                    Ask(PaneFileCopyAsk::ListStreams, SalGetLastError());
                else
                    phase_ = Phase::ListStreams;
                return;
            }
            if (overwriteOlder_ && !olderChecked_)
            {
                olderChecked_ = true; // native's Overwrite Older 'already checked' operation flag
                if (SourceNotNewer())
                {
                    skippedOlder_ = true;
                    Finish(State::Skipped);
                    return;
                }
            }
            in_ = OpenSourceHandle();
            if (in_ == INVALID_HANDLE_VALUE)
            {
                Ask(PaneFileCopyAsk::OpenSource, SalGetLastError()); // OPEN_IN_ERROR
                return;
            }
            phase_ = sourceStreams_ ? Phase::ListStreams : Phase::CreateTarget;
            return;
        }
        case Phase::ListStreams:
            ListStreams();
            return;
        case Phase::CreateTarget: // OPEN_TGT_FILE
        {
            if (folder_) // there already
            {
                phase_ = Phase::Streams;
                return;
            }
            out_ = OpenTargetHandle(GENERIC_WRITE, CREATE_NEW);
            if (out_ != INVALID_HANDLE_VALUE)
            {
                created_ = true;
                phase_ = Phase::Allocate;
                return;
            }
            CreateError(SalGetLastError(), false);
            return;
        }
        case Phase::OverwriteReopen:
        case Phase::HiddenReopen:
        {
            if (in_ == INVALID_HANDLE_VALUE)
                in_ = OpenSourceHandle();
            if (in_ == INVALID_HANDLE_VALUE)
            {
                Ask(PaneFileCopyAsk::OpenSource, SalGetLastError()); // OPEN_IN_ERROR
                return;
            }
            const DWORD attr = fs_.GetFileAttributes(target_.c_str());
            if (phase_ == Phase::OverwriteReopen && attr != INVALID_FILE_ATTRIBUTES &&
                (attr & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) != 0)
            {
                Ask(PaneFileCopyAsk::OverwriteHiddenOrSystem, 0);
                return;
            }
            targetAttr_ = attr; // refreshed: the question may have taken a while
            phase_ = Phase::OverwriteInPlace;
            return;
        }
        case Phase::OverwriteInPlace:
            OverwriteInPlace();
            return;
        case Phase::Allocate:
            Allocate();
            return;
        case Phase::Copy:
        {
            DWORD read = 0;
            std::uint32_t want = bufferSize_;
            if (blockLimit_)
            {
                const std::uint32_t limit = blockLimit_();
                if (limit > 0 && limit < want)
                    want = limit;
            }
            const FileResult r = fs_.ReadFromHandle(in_, buffer_.data(), want, &read);
            if (!r.success)
            {
                Ask(PaneFileCopyAsk::Read, r.errorCode); // READ_ERROR
                return;
            }
            if (read == 0)
            {
                phase_ = Phase::AfterLoop; // the end of the source
                return;
            }
            if (CancelRequested())
            {
                Finish(State::Cancelled);
                return;
            }
            pending_ = read;
            phase_ = Phase::WriteBlock;
            return;
        }
        case Phase::WriteBlock:
        {
            DWORD written = 0;
            const FileResult w = pending_ == 0 ? FileResult::Ok() : fs_.WriteToHandle(out_, buffer_.data(), pending_, &written);
            if (!w.success || written != pending_)
            {
                Ask(PaneFileCopyAsk::Write, w.success || w.errorCode == NO_ERROR ? ERROR_DISK_FULL : w.errorCode);
                return;
            }
            if (CancelRequested())
            {
                Finish(State::Cancelled);
                return;
            }
            done_ += pending_;
            pending_ = 0;
            if (progress_ != nullptr)
                progress_->OnProgress(done_, fileSize_);
            phase_ = Phase::Copy;
            return;
        }
        case Phase::RetryRead: // RETRY_COPY: the source opened again, on where the target ends
        {
            CloseIn();
            in_ = OpenSourceHandle();
            if (in_ == INVALID_HANDLE_VALUE)
            {
                Ask(PaneFileCopyAsk::Read, SalGetLastError()); // the problem again
                return;
            }
            std::uint64_t size = 0;
            if (!fs_.GetHandleFileSize(in_, &size).success || size < done_ ||
                !PaneFileCopyTailMatches(fs_, in_, out_, done_, done_, true))
            {
                CopyAgain();
                return;
            }
            phase_ = Phase::Copy;
            return;
        }
        case Phase::RetryWrite: // the target opened again, its tail checked, the block written again
        {
            CloseOut();
            out_ = OpenTargetHandle(GENERIC_WRITE | GENERIC_READ, OPEN_ALWAYS);
            if (out_ == INVALID_HANDLE_VALUE)
            {
                Ask(PaneFileCopyAsk::Write, SalGetLastError()); // the problem again
                return;
            }
            std::uint64_t size = 0;
            if (!fs_.GetHandleFileSize(out_, &size).success || size < done_ ||
                (wholeFileAllocated_ && size > fileSize_ && size > done_ + pending_) ||
                !PaneFileCopyTailMatches(fs_, in_, out_, done_, done_ + pending_, false))
            {
                CopyAgain();
                return;
            }
            phase_ = Phase::WriteBlock; // the block again (none after the loop: then the end of the source)
            return;
        }
        case Phase::AfterLoop:
            AfterLoop();
            return;
        case Phase::Streams:
            CopyStream();
            return;
        case Phase::FileTime:
            if (folder_)
            {
                Close();
                created_ = false;
                state_ = State::Done;
                return;
            }
            FileTime();
            return;
        case Phase::CloseTarget:
            CloseTarget();
            return;
        }
    }

    // CREATE_ERROR: an existing target asks to be overwritten; any other failure is the target's error
    void CreateError(DWORD error, bool deleting)
    {
        if (!deleting && (error == ERROR_FILE_EXISTS || error == ERROR_ALREADY_EXISTS))
        {
            Ask(PaneFileCopyAsk::Overwrite, 0);
            return;
        }
        Ask(deleting ? PaneFileCopyAsk::DeleteTarget : PaneFileCopyAsk::OpenTarget, error); // NORMAL_ERROR
    }

    void OverwriteInPlace()
    {
        const DWORD attr = targetAttr_;
        if (targetCannotOpenForWrite_ || disk_.mustDeleteFileBeforeOverwrite == 1)
        {
            // deleted first, then created anew
            const bool chAttr = ClearTargetReadOnly(attr);
            const FileResult removed = fs_.DeleteFile(target_.c_str());
            if (removed.success)
            {
                targetCannotOpenForWrite_ = false;
                phase_ = Phase::CreateTarget;
                return;
            }
            if (chAttr)
                fs_.SetFileAttributes(target_.c_str(), attr);
            CreateError(removed.errorCode, true);
            return;
        }
        // truncated in place; whether truncating works is checked on the first non-empty target
        std::uint64_t origFileSize = 0;
        if (disk_.mustDeleteFileBeforeOverwrite == 0)
        {
            const HANDLE probe = fs_.CreateFile(target_.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
            if (probe != INVALID_HANDLE_VALUE)
            {
                if (!fs_.GetHandleFileSize(probe, &origFileSize).success)
                    origFileSize = 0;
                fs_.CloseFileHandle(probe);
            }
        }
        bool chAttr = false;
        if (attr != INVALID_FILE_ATTRIBUTES && (attr & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) != 0)
        {
            chAttr = true; // CREATE_ALWAYS refuses them
            fs_.SetFileAttributes(target_.c_str(), 0);
        }
        out_ = OpenTargetHandle(GENERIC_WRITE, CREATE_ALWAYS);
        if (out_ == INVALID_HANDLE_VALUE)
        {
            if (chAttr)
                fs_.SetFileAttributes(target_.c_str(), attr);
            targetCannotOpenForWrite_ = true; // deleted and created again
            return;
        }
        created_ = true;
        if (disk_.mustDeleteFileBeforeOverwrite == 0)
        {
            fs_.CloseFileHandle(out_);
            out_ = OpenTargetHandle(GENERIC_WRITE, OPEN_ALWAYS);
            if (out_ == INVALID_HANDLE_VALUE)
            {
                targetCannotOpenForWrite_ = true;
                return;
            }
            std::uint64_t newFileSize = 0;
            if (fs_.GetHandleFileSize(out_, &newFileSize).success && newFileSize == 0)
            {
                if (origFileSize != 0)
                    disk_.mustDeleteFileBeforeOverwrite = 2; // truncating works here
            }
            else
            {
                fs_.CloseFileHandle(out_);
                out_ = INVALID_HANDLE_VALUE;
                disk_.mustDeleteFileBeforeOverwrite = 1;
                return;
            }
        }
        phase_ = Phase::Allocate;
    }

    // the whole size taken before the bytes (one piece on the disk); refused once, not tried again
    // for this file; refused for another reason than a full disk, not for this disk
    void Allocate()
    {
        wholeFileAllocated_ = false;
        if (!skipAllocWholeFileOnStart_ && disk_.allocWholeFileOnStart != 2 && fileSize_ > bufferSize_ &&
            fileSize_ < 0x8000000000000000ull)
        {
            bool fatal = true, ignoreErr = false;
            if (fs_.SeekHandle(out_, static_cast<std::int64_t>(fileSize_), FILE_BEGIN, nullptr).success)
            {
                const FileResult end = fs_.SetHandleEnd(out_);
                if (end.success)
                {
                    std::uint64_t position = 1;
                    if (fs_.SeekHandle(out_, 0, FILE_BEGIN, &position).success && position == 0)
                    {
                        fatal = false;
                        wholeFileAllocated_ = true;
                    }
                }
                else if (end.errorCode == ERROR_DISK_FULL)
                    ignoreErr = true;
            }
            if (fatal)
            {
                if (!ignoreErr)
                    disk_.allocWholeFileOnStart = 2;
                fs_.SeekHandle(out_, 0, FILE_BEGIN, nullptr);
                fs_.SetHandleEnd(out_);
                fs_.CloseFileHandle(out_);
                out_ = INVALID_HANDLE_VALUE;
                ClearTargetReadOnly(fs_.GetFileAttributes(target_.c_str()));
                const FileResult removed = fs_.DeleteFile(target_.c_str());
                if (removed.success)
                {
                    created_ = false;
                    skipAllocWholeFileOnStart_ = true;
                    phase_ = Phase::CreateTarget;
                    return;
                }
                CreateError(removed.errorCode, false);
                return;
            }
        }
        phase_ = Phase::Copy;
    }

    void AfterLoop()
    {
        if (wholeFileAllocated_)
        {
            if (done_ < fileSize_) // the source shrank: the rest cut off
            {
                const FileResult end = fs_.SetHandleEnd(out_);
                if (!end.success)
                {
                    pending_ = 0;
                    Ask(PaneFileCopyAsk::Write, end.errorCode);
                    return;
                }
            }
            if (disk_.allocWholeFileOnStart == 0)
            {
                std::uint64_t size = 0;
                if (fs_.GetHandleFileSize(out_, &size).success && size == done_)
                    disk_.allocWholeFileOnStart = 1; // allocating and cutting work here
                else
                {
                    disk_.allocWholeFileOnStart = 2;
                    fs_.CloseFileHandle(out_);
                    out_ = INVALID_HANDLE_VALUE;
                    ClearTargetReadOnly(fs_.GetFileAttributes(target_.c_str()));
                    const FileResult removed = fs_.DeleteFile(target_.c_str());
                    if (removed.success)
                    {
                        CopyAgain(false);
                        return;
                    }
                    pending_ = 0;
                    Ask(PaneFileCopyAsk::Write, removed.errorCode);
                    return;
                }
            }
        }
        phase_ = Phase::Streams;
    }

    // the source's streams looked up while nothing is written yet
    void ListStreams()
    {
        streams_.clear();
        streamAt_ = 0;
        if (!sourceStreams_)
        {
            phase_ = Phase::CreateTarget;
            return;
        }
        std::vector<FileStreamEntry> entries;
        const FileResult listed = fs_.GetHandleStreams(in_, entries);
        if (!listed.success)
        {
            if (listed.errorCode != ERROR_CALL_NOT_IMPLEMENTED &&
                sally::streams::ListErrorMatters(source_, listed.errorCode, sourceIsNetwork_))
            {
                Ask(PaneFileCopyAsk::ListStreams, listed.errorCode);
                return;
            }
            entries.clear();
        }
        for (const FileStreamEntry& entry : entries)
            if (!sally::streams::IsFileContents(entry.name))
                streams_.push_back(entry.name);
        if (!targetStreams_)
        {
            lostStreams_ = sally::streams::WorthKeeping(streams_);
            streams_.clear();
            if (!lostStreams_.empty())
            {
                Ask(PaneFileCopyAsk::StreamsLost, 0);
                return;
            }
        }
        phase_ = Phase::CreateTarget;
    }

    // one stream copied whole; a question's Retry starts it again
    void CopyStream()
    {
        if (streamAt_ >= streams_.size())
        {
            phase_ = Phase::FileTime;
            return;
        }
        const std::wstring from = source_ + streams_[streamAt_], to = target_ + streams_[streamAt_];
        const HANDLE in = fs_.CreateFile(from.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                         FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        if (in == INVALID_HANDLE_VALUE)
        {
            AskStream(PaneFileCopyAsk::ReadStream, from, SalGetLastError());
            return;
        }
        HANDLE out = fs_.CreateFile(to.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        if (out == INVALID_HANDLE_VALUE)
        {
            const DWORD error = SalGetLastError();
            fs_.CloseFileHandle(in);
            AskStream(PaneFileCopyAsk::WriteStream, to, error);
            return;
        }
        PaneFileCopyAsk failed = PaneFileCopyAsk::None;
        DWORD error = 0;
        bool cancelled = false;
        for (;;)
        {
            DWORD read = 0, written = 0;
            const FileResult got = fs_.ReadFromHandle(in, buffer_.data(), bufferSize_, &read);
            if (!got.success)
            {
                failed = PaneFileCopyAsk::ReadStream;
                error = got.errorCode;
                break;
            }
            if (read == 0)
                break;
            const FileResult put = fs_.WriteToHandle(out, buffer_.data(), read, &written);
            if (!put.success || written != read)
            {
                failed = PaneFileCopyAsk::WriteStream;
                error = put.success || put.errorCode == NO_ERROR ? ERROR_DISK_FULL : put.errorCode;
                break;
            }
            if (CancelRequested())
            {
                cancelled = true;
                break;
            }
        }
        fs_.CloseFileHandle(in);
        const FileResult closed = fs_.CloseFileHandle(out);
        if (cancelled)
        {
            Finish(State::Cancelled);
            return;
        }
        if (failed == PaneFileCopyAsk::None && !closed.success)
        {
            failed = PaneFileCopyAsk::WriteStream;
            error = closed.errorCode;
        }
        if (failed != PaneFileCopyAsk::None)
        {
            fs_.DeleteFile(to.c_str());
            AskStream(failed, failed == PaneFileCopyAsk::ReadStream ? from : to, error);
            return;
        }
        streamAt_++;
    }
    void AskStream(PaneFileCopyAsk asked, const std::wstring& path, DWORD error)
    {
        streamPath_ = sally::streams::WithoutType(path); // CutADSNameSuffixW
        Ask(asked, error);
    }

    void FileTime()
    {
        if (!ignoreFileTime_ && !haveLastWrite_)
        {
            const FileResult got = fs_.GetHandleFileTime(in_, nullptr, nullptr, &lastWrite_);
            if (!got.success)
            {
                Ask(PaneFileCopyAsk::GetFileTime, got.errorCode);
                return;
            }
            haveLastWrite_ = true;
        }
        if (in_ != INVALID_HANDLE_VALUE)
        {
            fs_.CopyHandlePermissions(in_, out_); // POSIX: the source's mode bits
            CloseIn();
        }
        if (haveLastWrite_)
        {
            const FileResult set = fs_.SetHandleFileTime(out_, nullptr, nullptr, &lastWrite_);
            if (!set.success)
            {
                Ask(PaneFileCopyAsk::SetFileTime, set.errorCode);
                return;
            }
        }
        phase_ = Phase::CloseTarget;
    }

    void CloseTarget()
    {
        const HANDLE out = out_;
        out_ = INVALID_HANDLE_VALUE;
        const FileResult closed = fs_.CloseFileHandle(out);
        if (!closed.success)
        {
            // the target written at its close: copied again on Retry
            Ask(PaneFileCopyAsk::Write, closed.errorCode);
            closeFailed_ = true;
            return;
        }
        fs_.SetFileAttributes(target_.c_str(), copyAttrs_ ? (attributes_ & clearReadonlyMask_)
                                                          : ((attributes_ & clearReadonlyMask_) | FILE_ATTRIBUTE_ARCHIVE));
        created_ = false;
        state_ = State::Done;
    }

    IFileSystem& fs_;
    PaneFileCopyDisk& disk_;
    std::wstring source_, target_;
    std::uint64_t fileSize_;
    DWORD attributes_, clearReadonlyMask_;
    std::uint32_t bufferSize_;
    std::vector<char> buffer_;
    IFileCopyProgress* progress_ = nullptr;
    std::function<std::uint32_t()> blockLimit_;
    State state_ = State::Running;
    Phase phase_ = Phase::OpenSource;
    PaneFileCopyAsk asked_ = PaneFileCopyAsk::None;
    DWORD error_ = 0;
    HANDLE in_ = INVALID_HANDLE_VALUE, out_ = INVALID_HANDLE_VALUE;
    bool created_ = false;            // the target is this copy's (removed on Skip and Cancel)
    bool wholeFileAllocated_ = false;
    bool skipAllocWholeFileOnStart_ = false;
    bool targetCannotOpenForWrite_ = false;
    bool closeFailed_ = false;
    bool ignoreFileTime_ = false, haveLastWrite_ = false;
    bool overwriteOlder_ = false, copyAttrs_ = false;
    bool olderChecked_ = false, skippedOlder_ = false;
    bool sourceStreams_ = false, targetStreams_ = false, sourceIsNetwork_ = false;
    bool folder_ = false; // a folder's streams only
    std::vector<std::wstring> streams_; // as the system names them: ":name:$DATA"
    size_t streamAt_ = 0;
    std::wstring streamPath_, lostStreams_;
    DWORD targetAttr_ = INVALID_FILE_ATTRIBUTES;
    std::uint64_t done_ = 0;
    DWORD pending_ = 0;               // the block read and not yet written
    FILETIME lastWrite_{};
};
