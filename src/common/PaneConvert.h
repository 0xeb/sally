// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Convert on a panel's items, toolkit-neutral: the plan native's CFilesWindow::Convert has BuildScriptMain
// make (atConvert, atRecursiveConvert: every selected file whose name the mask takes, with "Include
// subdirectories" the files at every depth of the selected folders, a folder without it left alone), the
// bytes DoConvert writes (each byte through the code table, the line ends rewritten, a CR LF split
// between two reads kept as one), and one file's conversion through a temporary "cnv*.tmp" in its folder
// that then replaces it, keeping its times, attributes, permissions and streams; the original is there until then. The questions (Retry, Skip, Skip All,
// Cancel) and the progress window are the caller's.

#include "ByteTextConversion.h"
#include "ConvertedFileReplacement.h"
#include "PaneCopy.h"

#include <array>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// CConvertFilesDlg's EOFType: 0 no change, 1 CR LF, 2 LF, 3 CR
enum class PaneConvertEol
{
    None = 0,
    CrLf = 1,
    Lf = 2,
    Cr = 3,
};

using PaneConvertTable = std::array<std::uint8_t, 256>;

inline PaneConvertTable PaneConvertIdentity()
{
    PaneConvertTable t{};
    for (int i = 0; i < 256; i++)
        t[static_cast<size_t>(i)] = static_cast<std::uint8_t>(i);
    return t;
}

// DoConvert's loop over one read: 'in' through 'table' appended to 'out' (the converter native's workers use).
// 'previousWasCr' carries a CR that ended the previous read: only the very next byte may complete its CR LF.
inline void PaneConvertBytes(const std::uint8_t* in, size_t count, const PaneConvertTable& table, PaneConvertEol eol,
                             bool& previousWasCr, std::string& out)
{
    const size_t before = out.size();
    out.resize(before + count * 2);
    const size_t written = sally::conversion::ConvertByteChunk(reinterpret_cast<const char*>(in), count,
                                                               reinterpret_cast<const char*>(table.data()), static_cast<int>(eol),
                                                               previousWasCr, out.data() + before);
    out.resize(before + written);
}

// One selected item of the panel: its name, a folder or not
struct PaneConvertItem
{
    std::wstring name;
    bool folder = false;
};

enum class PaneConvertBuild
{
    Done,    // the plan made (it may hold no file: "There is no file that matches...")
    Stopped, // the hooks stopped it (Esc in the wait window)
};

// The files to convert (PaneCopyStep::Convert, the file and its size and attributes) for 'items' of
// 'folder', in native's order: the selected items in turn, a folder's entries as listed, every name matched
// by 'masks' (the bare name); folders themselves are never converted, nor a link to a folder entered.
inline PaneConvertBuild PaneConvertPlan(PathFlavor flavor, IFileSystem& fs, const std::wstring& folder,
                                        const std::vector<PaneConvertItem>& items, bool subDirs,
                                        const std::function<bool(const std::wstring& name)>& masks,
                                        std::vector<PaneCopyItem>& plan, const PaneCopyPlanHooks& hooks = PaneCopyPlanHooks())
{
    auto addFile = [&](const std::wstring& parent, const std::wstring& name) {
        if (masks && !masks(name))
            return;
        const std::wstring path = PathJoin(flavor, parent, name);
        FileInfo info;
        std::uint64_t size = 0;
        if (fs.GetFileInfo(path.c_str(), info).success)
            size = info.size;
        PaneCopyItem op;
        op.step = PaneCopyStep::Convert;
        op.source = path;
        op.size = size;
        op.attributes = fs.GetFileAttributes(path.c_str());
        plan.push_back(op);
    };
    std::function<bool(const std::wstring&)> tree = [&](const std::wstring& path) {
        if (hooks.Stopped())
            return false;
        std::vector<std::wstring> children;
        if (!PaneListFolder(flavor, fs, path, hooks, children))
            return false;
        for (const std::wstring& child : children)
        {
            const DWORD a = fs.GetFileAttributes(PathJoin(flavor, path, child).c_str());
            if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) != 0)
            {
                if ((a & FILE_ATTRIBUTE_REPARSE_POINT) == 0 && !tree(PathJoin(flavor, path, child)))
                    return false;
            }
            else
                addFile(path, child);
        }
        return true;
    };
    for (const PaneConvertItem& item : items)
    {
        if (hooks.Stopped())
            return PaneConvertBuild::Stopped;
        if (!item.folder)
            addFile(folder, item.name);
        else if (subDirs) // without it a selected folder is left alone
        {
            const std::wstring path = PathJoin(flavor, folder, item.name);
            const DWORD a = fs.GetFileAttributes(path.c_str());
            if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_REPARSE_POINT) != 0)
                continue;
            if (!tree(path))
                return PaneConvertBuild::Stopped;
        }
    }
    return PaneConvertBuild::Done;
}

// Where one file's conversion stopped (DoConvert's questions): the caption's text id is the caller's
enum class PaneConvertStage
{
    Done,
    InvalidName,  // a name ending in a space or a dot: "Error Opening File", ERROR_INVALID_NAME
    Open,         // IDS_ERROROPENINGFILE (the file)
    CreateTemp,   // IDS_ERRORCREATINGTMPFILE (the temporary file, "cnv0000.tmp" when none was made)
    Read,         // IDS_ERRORREADINGFILE (the file)
    Write,        // IDS_ERRORWRITINGFILE (the temporary file)
    Move,         // the cannot-move question ('replacement': retried or stopped; the original is kept)
    Cancelled,
};

// The temporary file taking the original's place. On Windows the shared safe replacement (ConvertedFileReplacement.h:
// a backup until it is done, the times, attributes, permissions and streams kept); elsewhere a rename replaces the
// file in one step. Dropped unfinished, it removes the temporary file and leaves the original.
class PaneConvertReplacement
{
public:
    PaneConvertReplacement(PathFlavor flavor, IFileSystem& fs, const std::wstring& path, const std::wstring& temp,
                           const sally::conversion::FileMetadata& metadata)
        : fs_(fs), path_(path), temp_(temp)
    {
        if (flavor == PathFlavor::Windows)
            safe_ = std::make_unique<sally::conversion::ReplacementOperation>(fs, path, temp, metadata);
    }
    ~PaneConvertReplacement() { Stop(false); }
    PaneConvertReplacement(const PaneConvertReplacement&) = delete;
    PaneConvertReplacement& operator=(const PaneConvertReplacement&) = delete;

    // One attempt (also the question's Retry): true when the file is replaced
    bool Advance()
    {
        if (safe_)
            finished_ = safe_->Advance();
        else
        {
            const FileResult moved = fs_.MoveFileWithFlags(temp_.c_str(), path_.c_str(), MoveFlags::ReplaceExisting);
            finished_ = moved.success;
            error_ = moved.errorCode;
        }
        return finished_;
    }
    std::wstring From() const { return safe_ ? safe_->From() : temp_; }
    DWORD Error() const { return safe_ ? safe_->Error() : error_; }
    bool Recovery() const { return safe_ && safe_->Recovery(); } // asked also after Skip All

    // Skip or Cancel: the temporary file removed. False when the operation must not go on (the original could not be
    // put back). 'Retained': the files left behind, for the caller to name
    bool Stop(bool skip)
    {
        if (finished_)
            return skip;
        finished_ = true;
        if (safe_)
            return safe_
                ->Stop(skip ? sally::conversion::Decision::Skip : sally::conversion::Decision::Cancel,
                       [this](const std::wstring& path, DWORD error) { retained_.emplace_back(path, error); })
                .Continue;
        if (const FileResult removed = fs_.DeleteFile(temp_.c_str()); !removed.success)
            retained_.emplace_back(temp_, removed.errorCode);
        return skip;
    }
    const std::vector<std::pair<std::wstring, DWORD>>& Retained() const { return retained_; }

private:
    IFileSystem& fs_;
    std::wstring path_, temp_;
    std::unique_ptr<sally::conversion::ReplacementOperation> safe_;
    DWORD error_ = ERROR_SUCCESS;
    bool finished_ = false;
    std::vector<std::pair<std::wstring, DWORD>> retained_;
};

struct PaneConvertResult
{
    PaneConvertStage stage = PaneConvertStage::Done;
    DWORD error = 0;
    std::wstring path;                                   // the name the question shows
    std::shared_ptr<PaneConvertReplacement> replacement; // stage Move: to retry or stop
};

// The hooks a conversion calls: the bytes done (the progress), whether to stop, and the platform's own
// touches on the temporary file before it replaces the original (Linux: the source's permission bits)
struct PaneConvertHooks
{
    std::function<void(std::uint64_t done)> progress;
    std::function<bool()> cancelled;
    std::function<void(const std::wstring& source, const std::wstring& temp)> keepMode;
};

// FileNameIsInvalidW(name, TRUE): a name that ends in a space or a dot
inline bool PaneConvertNameInvalid(PathFlavor flavor, const std::wstring& path)
{
    if (flavor != PathFlavor::Windows || path.empty())
        return false;
    return path.back() == L' ' || path.back() == L'.';
}

// One attempt at the last step (a retry's too): Done, or Move with the question's name and error
inline PaneConvertResult PaneConvertReplace(const std::shared_ptr<PaneConvertReplacement>& replacement)
{
    PaneConvertResult r;
    if (replacement->Advance())
        return r;
    r.stage = PaneConvertStage::Move;
    r.error = replacement->Error();
    r.path = replacement->From();
    r.replacement = replacement;
    return r;
}

// DoConvert for one file: read in 320 KB pieces, converted into a new temporary file of its folder, which then
// replaces it. Every stage but Done leaves the original as it was; the temporary file is removed, except after Move,
// whose 'replacement' still holds it.
inline PaneConvertResult PaneConvertFile(PathFlavor flavor, IFileSystem& fs, const std::wstring& path, const PaneConvertTable& table,
                                         PaneConvertEol eol, const PaneConvertHooks& hooks = PaneConvertHooks())
{
    PaneConvertResult r;
    r.path = path;
    if (PaneConvertNameInvalid(flavor, path))
    {
        r.stage = PaneConvertStage::InvalidName;
        r.error = ERROR_INVALID_NAME;
        return r;
    }
    HANDLE source = fs.CreateFile(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                  FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (source == INVALID_HANDLE_VALUE)
    {
        r.stage = PaneConvertStage::Open;
        r.error = SalGetLastError();
        return r;
    }
    // what the converted file keeps, taken before reading (which may change the access time)
    sally::conversion::FileMetadata metadata;
    const FileResult captured = flavor == PathFlavor::Windows
                                    ? sally::conversion::CaptureMetadata(fs, source, path, metadata)
                                    : fs.GetHandleFileTime(source, &metadata.Creation, &metadata.Access, &metadata.Write);
    if (!captured.success)
    {
        fs.CloseFileHandle(source);
        r.stage = PaneConvertStage::Open;
        r.error = captured.errorCode;
        return r;
    }
    // SalGetTempFileNameW(folder, "cnv"): a new file "cnvXXXX.tmp" beside the source
    const wchar_t sep = PathSeparator(flavor);
    const size_t slash = path.rfind(sep);
    const std::wstring folder = slash == std::wstring::npos ? std::wstring() : path.substr(0, slash);
    std::wstring temp;
    HANDLE target = INVALID_HANDLE_VALUE;
    DWORD createError = ERROR_FILE_EXISTS;
    static unsigned counter = 0;
    for (int attempt = 0; attempt < 0x10000 && target == INVALID_HANDLE_VALUE; attempt++)
    {
        wchar_t name[16];
        std::swprintf(name, 16, L"cnv%04X.tmp", (++counter) & 0xFFFF);
        temp = PathJoin(flavor, folder, name);
        target = fs.CreateFileForWrite(temp.c_str(), true);
        if (target == INVALID_HANDLE_VALUE)
        {
            createError = SalGetLastError();
            if (createError != ERROR_FILE_EXISTS && createError != ERROR_ALREADY_EXISTS)
                break;
        }
    }
    if (target == INVALID_HANDLE_VALUE)
    {
        fs.CloseFileHandle(source);
        r.stage = PaneConvertStage::CreateTemp;
        r.error = createError;
        r.path = PathJoin(flavor, folder, L"cnv0000.tmp");
        return r;
    }
    auto abandon = [&](PaneConvertStage stage, DWORD error, const std::wstring& shown) {
        if (source != INVALID_HANDLE_VALUE)
            fs.CloseFileHandle(source);
        if (target != INVALID_HANDLE_VALUE)
            fs.CloseFileHandle(target);
        const DWORD a = fs.GetFileAttributes(temp.c_str());
        if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_READONLY))
            fs.SetFileAttributes(temp.c_str(), a & ~FILE_ATTRIBUTE_READONLY);
        fs.DeleteFile(temp.c_str());
        r.stage = stage;
        r.error = error;
        r.path = shown;
        return r;
    };
    constexpr DWORD OperationBuffer = 32768 * 10; // OPERATION_BUFFER
    std::vector<std::uint8_t> buffer(OperationBuffer);
    std::string out;
    bool crlfBreak = false;
    std::uint64_t done = 0;
    for (;;)
    {
        DWORD read = 0;
        const FileResult got = fs.ReadFromHandle(source, buffer.data(), OperationBuffer, &read);
        if (!got.success)
            return abandon(PaneConvertStage::Read, got.errorCode, path);
        if (read == 0)
            break;
        if (hooks.cancelled && hooks.cancelled())
            return abandon(PaneConvertStage::Cancelled, 0, path);
        out.clear();
        PaneConvertBytes(buffer.data(), read, table, eol, crlfBreak, out);
        DWORD written = 0;
        const FileResult put = fs.WriteToHandle(target, out.data(), static_cast<DWORD>(out.size()), &written);
        if (!put.success || written != out.size())
            return abandon(PaneConvertStage::Write, put.success ? ERROR_DISK_FULL : put.errorCode, temp);
        done += read;
        if (hooks.progress)
            hooks.progress(done);
    }
    const FileResult finalized = sally::conversion::FinalizeContents(fs, target, metadata);
    fs.CloseFileHandle(source);
    source = INVALID_HANDLE_VALUE;
    const FileResult closed = fs.CloseFileHandle(target);
    target = INVALID_HANDLE_VALUE;
    if (!finalized.success || !closed.success)
        return abandon(PaneConvertStage::Write, !finalized.success ? finalized.errorCode : closed.errorCode, temp);
    if (hooks.keepMode)
        hooks.keepMode(path, temp);
    return PaneConvertReplace(std::make_shared<PaneConvertReplacement>(flavor, fs, path, temp, metadata));
}
