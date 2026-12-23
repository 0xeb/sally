// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "common/IFileSystem.h"
#include "command_actions_native.h"
#include <limits>
#include <map>
#include <mutex>
#include "common/text/ContentSearcher.h"
#include "common/text/EncodingDetector.h"
#include "common/text/LegacySearchTextEncoding.h"
#include "common/text/Utf16RegexBridge.h"
#include "common/text/RegexWordBoundary.h"

#include "cfgdlg.h"
#include "find.h"
#include "md5.h"
#include "common/IRegistry.h"
#include "common/unicode/helpers.h"
#include "common/unicode/PanelPathPolicy.h"
#include "common/widepath.h"
#include "common/fsutil.h" // SkipRootW
#include "common/find/FindWalk.h"
#include "common/find/FindRefine.h"
#include "common/find/FindDuplicates.h"

// find.h has declared these wchar_t*[] for some time; the definitions were
// still char*[]. Every other TU indexing them through the header saw wide pointers over
// narrow storage - class 6, and only visible here because both forms meet in this file.
wchar_t* FindNamedHistory[FIND_NAMED_HISTORY_SIZE];
wchar_t* FindLookInHistory[FIND_LOOKIN_HISTORY_SIZE];
wchar_t* FindGrepHistory[FIND_GREP_HISTORY_SIZE];

CFindOptions FindOptions;
CFindIgnore FindIgnore;
CFindDialogQueue FindDialogQueue(L"Find Dialogs");

HANDLE FindDialogContinue = NULL;


// wide: a registry VALUE NAME addresses the same value through either form,
// so this is a rename of the C++ constant only - no migration.
const wchar_t* FINDIGNOREITEM_PATH_REG = L"Path";
const wchar_t* FINDIGNOREITEM_ENABLED_REG = L"Enabled";

//*********************************************************************************
//
// InitializeFind, ReleaseFind
//

BOOL InitializeFind()
{
    int i;
    for (i = 0; i < FIND_NAMED_HISTORY_SIZE; i++)
        FindNamedHistory[i] = NULL;
    for (i = 0; i < FIND_LOOKIN_HISTORY_SIZE; i++)
        FindLookInHistory[i] = NULL;
    for (i = 0; i < FIND_GREP_HISTORY_SIZE; i++)
        FindGrepHistory[i] = NULL;

    FindDialogContinue = SalCreateEvent(false, false);
    if (FindDialogContinue == NULL)
    {
        TRACE_E("Unable to create FindDialogContinue event.");
        return FALSE;
    }

    return TRUE;
}

void ClearFindHistory(BOOL dataOnly)
{
    int i;
    for (i = 0; i < FIND_NAMED_HISTORY_SIZE; i++)
    {
        if (FindNamedHistory[i] != NULL)
        {
            free(FindNamedHistory[i]);
            FindNamedHistory[i] = NULL;
        }
    }

    for (i = 0; i < FIND_LOOKIN_HISTORY_SIZE; i++)
    {
        if (FindLookInHistory[i] != NULL)
        {
            free(FindLookInHistory[i]);
            FindLookInHistory[i] = NULL;
        }
    }

    for (i = 0; i < FIND_GREP_HISTORY_SIZE; i++)
    {
        if (FindGrepHistory[i] != NULL)
        {
            free(FindGrepHistory[i]);
            FindGrepHistory[i] = NULL;
        }
    }

    // we should also clear the comboboxes of open windows
    if (!dataOnly)
    {
        FindDialogQueue.BroadcastMessage(WM_USER_CLEARHISTORY, 0, 0);
    }
}

void ReleaseFind()
{
    ClearFindHistory(TRUE); // we only release data
    if (FindDialogContinue != NULL)
        SalCloseEvent(FindDialogContinue);
}

//*********************************************************************************
//
// CFindOptionsItem
//

void CFindOptionsItem::BuildItemName()
{
    ItemName = DefaultName(LoadStrW(IDS_FF_IN));
}

BOOL CFindOptionsItem::Save(HKEY hKey)
{
    return SaveTo(*gRegistry, hKey).success;
}

BOOL CFindOptionsItem::Load(HKEY hKey, DWORD cfgVersion)
{
    return LoadFrom(*gRegistry, hKey, cfgVersion).success;
}

//*********************************************************************************
//
// CFindOptions
//

struct CFindOptions::Impl
{
    std::mutex Mutex;
    bool Readable = true;
    std::shared_ptr<const CFindOptionsSnapshot> Current = std::make_shared<CFindOptionsSnapshot>();
    std::map<std::uint64_t, std::function<void()>> Observers;
    std::uint64_t NextObserver = 1;
    struct Watch
    {
        std::weak_ptr<Impl> Owner;
        std::uint64_t Id = 0;
        ~Watch()
        {
            // Capture cleanup may release another watcher or reenter Read().
            // Extract under the mutex; destroy the callback after unlocking.
            decltype(Impl::Observers)::node_type removed;
            if (const auto state = Owner.lock())
            {
                std::lock_guard<std::mutex> lock(state->Mutex);
                removed = state->Observers.extract(Id);
            }
        }
    };
};

CFindOptions::CFindOptions() : State(std::make_shared<Impl>()) {}

std::shared_ptr<const CFindOptionsSnapshot> CFindOptions::Read() const
{
    std::lock_guard<std::mutex> lock(State->Mutex);
    return State->Current;
}

bool CFindOptions::Replace(std::vector<CFindOptionsItem> items, std::uint64_t expectedRevision)
{
    auto snapshot = std::make_shared<CFindOptionsSnapshot>();
    snapshot->Items = std::move(items);
    for (const auto& item : snapshot->Items)
        snapshot->Actions.push_back({sally::commands::SavedFindActionId(item.ActionDefinition()), item.ItemName, item.AutoLoad != FALSE});
    std::vector<std::function<void()>> observers;
    {
        std::lock_guard<std::mutex> lock(State->Mutex);
        if (State->Current->Revision != expectedRevision || expectedRevision == (std::numeric_limits<std::uint64_t>::max)()) return false;
        for (const auto& observer : State->Observers) observers.push_back(observer.second);
        snapshot->Revision = expectedRevision + 1;
        State->Current = std::move(snapshot);
    }
    // Publication is already committed. One failed notification cannot undo it
    // or prevent other endpoints receiving their revocation/wakeup.
    for (const auto& observer : observers)
        try { observer(); } catch (...) { TRACE_E("Saved Find settings notification failed"); }
    return true;
}

std::shared_ptr<void> CFindOptions::Watch(std::function<void()> changed)
{
    if (!changed) return {};
    auto watcher = std::make_shared<Impl::Watch>();
    watcher->Owner = State;
    {
        std::lock_guard<std::mutex> lock(State->Mutex);
        if (!State->NextObserver || State->NextObserver == (std::numeric_limits<std::uint64_t>::max)()) return {};
        watcher->Id = State->NextObserver++;
        State->Observers.emplace(watcher->Id, std::move(changed));
    }
    return watcher;
}

BOOL CFindOptions::Save(HKEY hKey)
{
    std::shared_ptr<const CFindOptionsSnapshot> snapshot;
    {
        std::lock_guard<std::mutex> lock(State->Mutex);
        if (!State->Readable)
            return FALSE;
        snapshot = State->Current;
    }
    if (!ClearKey(hKey)) return FALSE;
    for (std::size_t index = 0; index < snapshot->Items.size(); ++index)
    {
        const auto name = std::to_wstring(index + 1);
        HKEY subKey;
        if (!CreateKey(hKey, name.c_str(), subKey)) return FALSE;
        auto item = snapshot->Items[index]; // legacy saving never mutates a pinned record
        const auto saved = item.Save(subKey);
        CloseKey(subKey);
        if (!saved) return FALSE;
    }
    return TRUE;
}

BOOL CFindOptions::Load(HKEY hKey, DWORD cfgVersion)
{
    const auto previous = Read();
    {
        std::lock_guard<std::mutex> lock(State->Mutex);
        State->Readable = false;
    }
    std::vector<CFindOptionsItem> items;
    for (std::size_t index = 1;; ++index)
    {
        const auto name = std::to_wstring(index);
        HKEY subKey;
        const auto opened = gRegistry->OpenKeyRead(hKey, name.c_str(), subKey);
        if (opened.notFound())
            break;
        if (!opened.success)
            return FALSE;
        CFindOptionsItem item;
        const auto loaded = item.Load(subKey, cfgVersion);
        CloseKey(subKey);
        if (!loaded) return FALSE;
        items.push_back(std::move(item));
    }
    if (!Replace(std::move(items), previous->Revision))
        return FALSE;
    std::lock_guard<std::mutex> lock(State->Mutex);
    State->Readable = true;
    return TRUE;
}

BOOL CFindOptions::Add(CFindOptionsItem* item)
{
    if (!item) return FALSE;
    for (;;)
    {
        const auto previous = Read();
        auto items = previous->Items;
        items.push_back(*item);
        if (Replace(std::move(items), previous->Revision))
        {
            delete item; // successful Add retains the legacy ownership contract
            return TRUE;
        }
        if (Read() == previous) return FALSE; // exhausted generation, not a race
    }
}

//*********************************************************************************
//
// CFindIgnoreItem
//

CFindIgnoreItem::CFindIgnoreItem()
{
    Enabled = TRUE;
}

CFindIgnoreItem::~CFindIgnoreItem()
{
}

//*********************************************************************************
//
// CFindIgnore
//

CFindIgnore::CFindIgnore()
    : Items(std::make_unique<TIndirectArray<CFindIgnoreItem>>(5, 5))
{
    Reset();
}

std::shared_ptr<const CFindIgnoreSnapshot> CFindIgnore::Read() const
{
    try
    {
        auto snapshot = std::make_shared<CFindIgnoreSnapshot>();
        std::lock_guard<std::mutex> lock(Mutex);
        snapshot->Revision = Revision;
        for (int i = 0; i < Items->Count; ++i) snapshot->Items.push_back(*(*Items)[i]);
        return snapshot;
    }
    catch (const std::bad_alloc&) { return {}; }
}
std::uint64_t CFindIgnore::Version() const
{
    std::lock_guard<std::mutex> lock(Mutex);
    return Revision;
}
bool CFindIgnore::Replace(const std::vector<CFindIgnoreItem>& items, std::uint64_t expectedRevision)
{
    try
    {
        auto candidate = std::make_unique<TIndirectArray<CFindIgnoreItem>>(5, 5);
        for (const auto& row : items)
        {
            auto item = std::make_unique<CFindIgnoreItem>(row);
            candidate->Add(item.get());
            if (!candidate->IsGood()) return false;
            item.release();
        }
        {
            std::lock_guard<std::mutex> lock(Mutex);
            if (Revision != expectedRevision || Revision == (std::numeric_limits<std::uint64_t>::max)()) return false;
            Items.swap(candidate);
            ++Revision;
        }
        // Destroy replaced storage outside the lock; published snapshots own copies.
        return true;
    }
    catch (const std::bad_alloc&) { return false; }
}
void CFindIgnore::Reset()
{
    CFindIgnoreItem volume, internet;
    volume.Path = L"\\System Volume Information";
    internet.Enabled = FALSE; internet.Path = L"Local Settings\\Temporary Internet Files";
    Replace({volume, internet}, Version());
}

BOOL CFindIgnore::Save(HKEY hKey)
{
    const auto snapshot = Read();
    if (!snapshot || !ClearKey(hKey)) return FALSE;
    for (std::size_t i = 0; i < snapshot->Items.size(); ++i)
    {
        HKEY subKey;
        if (!CreateKey(hKey, std::to_wstring(i + 1).c_str(), subKey)) return FALSE;
        const auto& item = snapshot->Items[i];
        const bool saved = gRegistry->SetString(subKey, FINDIGNOREITEM_PATH_REG, item.Path.c_str()).success &&
            (item.Enabled || SetValue(subKey, FINDIGNOREITEM_ENABLED_REG, REG_DWORD, &item.Enabled, sizeof(DWORD)));
        CloseKey(subKey);
        if (!saved) return FALSE;
    }
    return TRUE;
}

BOOL CFindIgnore::Load(HKEY hKey, DWORD cfgVersion)
{
    const auto previous = Version();
    std::vector<CFindIgnoreItem> items;
    for (std::size_t i = 1;; ++i)
    {
        HKEY subKey;
        if (!OpenKey(hKey, std::to_wstring(i).c_str(), subKey)) break;
        CFindIgnoreItem item;
        if (!gRegistry->GetString(subKey, FINDIGNOREITEM_PATH_REG, item.Path).success) item.Path.clear();
        if (!GetValue(subKey, FINDIGNOREITEM_ENABLED_REG, REG_DWORD, &item.Enabled, sizeof(DWORD))) item.Enabled = TRUE;
        CloseKey(subKey);
        if (cfgVersion < 32 && item.Path == L"Local Settings\\Temporary Internet Files") item.Enabled = FALSE;
        items.push_back(std::move(item));
    }
    return Replace(items, previous);
}
BOOL CFindIgnore::Load(const std::shared_ptr<const CFindIgnoreSnapshot>& source)
{
    return source && Replace(source->Items, Version());
}
BOOL CFindIgnore::Prepare(CFindIgnore* source)
{
    return source && Prepare(source->Read());
}
BOOL CFindIgnore::Prepare(const std::shared_ptr<const CFindIgnoreSnapshot>& source)
{
    if (!source) return FALSE;
    std::vector<sally::find::FindIgnoreEntry> entries;
    entries.reserve(source->Items.size());
    for (const auto& original : source->Items)
        entries.push_back({original.Enabled != FALSE, original.Path});
    std::lock_guard<std::mutex> lock(Mutex);
    Prepared = sally::find::FindIgnorePrepare(entries, L'\\');
    return TRUE;
}

BOOL CFindIgnore::Contains(const wchar_t* path, int startPathLen)
{
    std::lock_guard<std::mutex> lock(Mutex);
    const size_t rootLen = static_cast<size_t>(SkipRootW(path) - path);
    return sally::find::FindIgnoreContains(Prepared, path, startPathLen, rootLen) ? TRUE : FALSE;
}

BOOL CFindIgnore::Move(int srcIndex, int dstIndex)
{
    std::lock_guard<std::mutex> lock(Mutex);
    if (srcIndex < 0 || dstIndex < 0 || srcIndex >= Items->Count || dstIndex >= Items->Count || Revision == (std::numeric_limits<std::uint64_t>::max)()) return FALSE;
    CFindIgnoreItem* tmp = (*Items)[srcIndex];
    if (srcIndex < dstIndex)
    {
        int i;
        for (i = srcIndex; i < dstIndex; i++)
            (*Items)[i] = (*Items)[i + 1];
    }
    else
    {
        int i;
        for (i = srcIndex; i > dstIndex; i--)
            (*Items)[i] = (*Items)[i - 1];
    }
    (*Items)[dstIndex] = tmp;
    ++Revision;
    return TRUE;
}

BOOL CFindIgnore::AddLocked(BOOL enabled, const wchar_t* path)
{
    if (Revision == (std::numeric_limits<std::uint64_t>::max)()) return FALSE;
    try
    {
        auto item = std::make_unique<CFindIgnoreItem>();
        item->Enabled = enabled; item->Path = path ? path : L"";
        Items->Add(item.get());
        if (!Items->IsGood()) { Items->ResetState(); return FALSE; }
        item.release(); ++Revision;
        return TRUE;
    }
    catch (const std::bad_alloc&) { return FALSE; }
}
BOOL CFindIgnore::Add(BOOL enabled, const wchar_t* path)
{
    std::lock_guard<std::mutex> lock(Mutex);
    return AddLocked(enabled, path);
}
BOOL CFindIgnore::AddUnique(BOOL enabled, const wchar_t* path)
{
    if (!path || !*path) return FALSE;
    std::lock_guard<std::mutex> lock(Mutex);
    const auto length = std::wcslen(path);
    const auto count = length - (path[length - 1] == L'\\' ? 1 : 0);
    for (int i = 0; i < Items->Count; ++i)
    {
        auto& item = *(*Items)[i];
        const auto itemCount = item.Path.size() - (!item.Path.empty() && item.Path.back() == L'\\' ? 1 : 0);
        if (count != itemCount || StrNICmpW(path, item.Path.c_str(), static_cast<int>(count)) != 0) continue;
        if (!item.Enabled)
        {
            if (Revision == (std::numeric_limits<std::uint64_t>::max)()) return FALSE;
            item.Enabled = TRUE; ++Revision;
        }
        return TRUE;
    }
    return AddLocked(enabled, path);
}
void CFindIgnore::Delete(int index)
{
    std::lock_guard<std::mutex> lock(Mutex);
    if (index < 0 || index >= Items->Count || Revision == (std::numeric_limits<std::uint64_t>::max)()) return;
    Items->Delete(index); ++Revision;
}

BOOL CFindIgnore::Set(int index, BOOL enabled, const wchar_t* path)
{
    std::lock_guard<std::mutex> lock(Mutex);
    if (Revision == (std::numeric_limits<std::uint64_t>::max)()) return FALSE;
    if (index < 0 || index >= Items->Count)
    {
        TRACE_E("Index is out of range");
        return FALSE;
    }
    CFindIgnoreItem* item = (*Items)[index];
    item->Path = path ? path : L"";
    item->Enabled = enabled;
    ++Revision;
    return TRUE;
}

//*********************************************************************************
//
// CDuplicateCandidates
//
// Container for CFoundFilesData when searching for duplicate files.
// 1) In the first phase, all files matching the Find criteria are added
//    to the CDuplicateCandidates object using the Add method.
// 2) Then the Examine() method is called which sorts the array using data->FindDupFlags criteria. If file contents
//    are compared, MD5 digests are calculated for potentially identical files.
//    Then, the array is sorted again and single files are removed so
//    Only files that appear at least twice remain in the array.
//    These get a Group variable so that sets can be distinguished in the result window.
//

class CDuplicateCandidates : public TIndirectArray<CFoundFilesData>
{
public:
    CDuplicateCandidates() : TIndirectArray<CFoundFilesData>(2000, 4000) {}

    // - loading/calculating MD5 digests
    // - removing single files
    // - setting the Group variable
    // - setting the Different flag
    void Examine(CGrepData* data);

protected:
    // sort stored files by byName, bySize and byMD5 criteria
    void QuickSort(int left, int right, BOOL byName, BOOL bySize, BOOL byMD5);

    // goes through all stored items and uses CompareFunc to identify those that
    // appear only once; those are then removed from the array
    // before calling this method, the array must be sorted with QuickSort
    void RemoveSingleFiles(BOOL byName, BOOL bySize, BOOL byMD5);

    // goes through all stored items and uses CompareFunc assign them
    // to groups; Alternates the Different bit for the groups  (0, 1, 0, 1, 0, 1, ...)
    // before calling this method, the array must be sorted with QuickSort
    void SetDifferentFlag(BOOL byName, BOOL bySize, BOOL byMD5);

    // goes through all stored items and uses the Different flag to assign
    // Group values; groups are numbered increasingly (0, 1, 2, 3, 4, 5, ...)
    void SetGroupByDifferentFlag();

    // compute MD5 from the file 'file'
    // 'progress' is the numeric value shown in the status bar (optimized so we do not
    // update the same porgress repeatedly)
    // 'readSize' holds the number of bytes read so far across all files
    // 'totalSize' is the total number of bytes of all files for which the MD5 digest
    // will be determined
    // the method returns TRUE, if the MD5 value was successfully read; the digest is stored at
    // (BYTE*)data->Group
    // the method returns FALSE on read errors or when the user aborts the operation
    // (then, the variable data->StopSearch is set to TRUE)
    BOOL GetMD5Digest(CGrepData* data, CFoundFilesData* file,
                      int* progress, CQuadWord* readSize, const CQuadWord* totalSize);
};

// was a two-stage comparator: RegSetStrICmp on the CP_ACP mirrors, and when
// those tied while the wide names disagreed, a real signed wide comparison to preserve
// antisymmetry (QuickSort depends on it). The mirrors are gone, so the tie-break IS the
// comparison - the guard died with what it guarded.
static int CompareFoundStringsWide(const std::wstring& s1W, const std::wstring& s2W)
{
    return RegSetStrICmpW(s1W.c_str(), s2W.c_str());
}

// the candidates' order, the singles, the marks and the groups: common/find/FindDuplicates.h
void CDuplicateCandidates::QuickSort(int left, int right, BOOL byName, BOOL bySize, BOOL byMD5)
{
    sally::find::FindDuplicateQuickSort(*this, left, right, byName != FALSE, bySize != FALSE, byMD5 != FALSE,
                                        CompareFoundStringsWide);
}

#define DUPLICATES_BUFFER_SIZE 16384 // buffer size for MD5 calculation

BOOL CDuplicateCandidates::GetMD5Digest(CGrepData* data, CFoundFilesData* file,
                                        int* progress, CQuadWord* readSize, const CQuadWord* totalSize)
{
    // build full path to the file
    // this used to build the same path twice - once from the (now deleted) narrow
    // Name/Path, and once as a wstring with an AnsiToWide fallback. GetFullNameW()
    // is that construction, once.
    std::wstring fullPathW = file->GetFullNameW();

    data->SearchingText->Set(fullPathW.c_str()); // set the current file

    // open the file for reading with sequential access
    HANDLE hFile = SalCreateFileH(fullPathW.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                      NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (hFile != INVALID_HANDLE_VALUE)
    {
        BYTE buffer[DUPLICATES_BUFFER_SIZE];
        MD5 context;
        DWORD read; // number of bytes that were actually read
        while (TRUE)
        {
            // read a segment from a file 'file' into 'buffer'
            const FileResult readResult = gFileSystem->ReadFromHandle(hFile, buffer, DUPLICATES_BUFFER_SIZE, &read);
            if (!readResult.success)
            {
                // error reading the file
                DWORD err = readResult.errorCode;
                SalCloseFileH(hFile);

                std::wstring message = FormatStrW(LoadStrW(IDS_ERROR_READING_FILE2), GetErrorTextOwned(err).c_str());
                FIND_LOG_ITEM log;
                log.Flags = FLI_ERROR;
                log.Text = message.c_str();
                log.Path = fullPathW.c_str();
                SendMessage(data->HWindow, WM_USER_ADDLOG, (WPARAM)&log, 0);

                return FALSE;
            }

            // does the user want to stop the operation?
            if (data->StopSearch)
            {
                SalCloseFileH(hFile);
                return FALSE;
            }

            // if anything was read, update the MD5
            if (read > 0)
            {
                context.update(buffer, read);

                // compute and display progress (if the 'progress' value changed)
                *readSize += CQuadWord(read, 0);
                // NOT text: the reader does `int pos = buf[0]` - a 0..100 progress value
                // smuggled through the string API. Widening keeps that intact.
                wchar_t buff[100];
                int newProgress = *readSize >= *totalSize ? (totalSize->Value == 0 ? 0 : 100) : (int)((*readSize * CQuadWord(100, 0)) / *totalSize).Value;
                if (newProgress != *progress)
                {
                    *progress = newProgress;
                    buff[0] = (wchar_t)newProgress; // pass the numeric value directly instead of a string
                    buff[1] = 0;
                    data->SearchingText2->Set(buff); // update the total progress
                }
            }

            // if fewer bytes were read than the buffer size, we are done
            if (read != DUPLICATES_BUFFER_SIZE)
                break;
        }
        SalCloseFileH(hFile);

        context.finalize();
        memcpy((BYTE*)file->Group, context.digest, MD5_DIGEST_SIZE);

        return TRUE;
    }
    else
    {
        // error occured while opening the file
        DWORD err = GetLastError();

        std::wstring message = FormatStrW(LoadStrW(IDS_ERROR_OPENING_FILE2), GetErrorTextOwned(err).c_str());
        FIND_LOG_ITEM log;
        log.Flags = FLI_ERROR;
        log.Text = message.c_str();
        log.Path = fullPathW.c_str();
        SendMessage(data->HWindow, WM_USER_ADDLOG, (WPARAM)&log, 0);

        return FALSE;
    }
}

void CDuplicateCandidates::RemoveSingleFiles(BOOL byName, BOOL bySize, BOOL byMD5)
{
    sally::find::FindDuplicateRemoveSingles(*this, Count, [this](int index) { Delete(index); }, byName != FALSE,
                                            bySize != FALSE, byMD5 != FALSE, CompareFoundStringsWide);
}

void CDuplicateCandidates::SetDifferentFlag(BOOL byName, BOOL bySize, BOOL byMD5)
{
    sally::find::FindDuplicateSetDifferent(*this, Count, byName != FALSE, bySize != FALSE, byMD5 != FALSE,
                                           CompareFoundStringsWide);
}

void CDuplicateCandidates::SetGroupByDifferentFlag()
{
    sally::find::FindDuplicateSetGroups(*this, Count);
}

void CDuplicateCandidates::Examine(CGrepData* data)
{
    if (Count == 0)
        return;

    // we received a list of found files matching the criteria

    // extract criteria for duplicate search
    BOOL byName = (data->FindDupFlags & FIND_DUPLICATES_NAME) != 0;
    BOOL bySize = (data->FindDupFlags & FIND_DUPLICATES_SIZE) != 0;
    BOOL byContent = bySize && (data->FindDupFlags & FIND_DUPLICATES_CONTENT) != 0;

    // search completed, preparing results (MD5 computation may still follow)
    data->SearchingText->Set(LoadStrW(IDS_FIND_DUPS_RESULTS));

    // sort them according to selected criteria
    QuickSort(0, Count - 1, byName, bySize, FALSE);

    // remove items that occur only once
    RemoveSingleFiles(byName, bySize, FALSE);

    CMD5Digest* digest = NULL;
    if (byContent)
    {
        // for files larger than 0 bytes we'll compute MD5
        // allocate memory for MD5 digests at once

        // determine the number of files with size greater than 0 bytes
        DWORD count = 0;
        int i;
        for (i = 0; i < Count; i++)
        {
            CFoundFilesData* file = At(i);
            if (file->Size > CQuadWord(0, 0))
                count++;
        }

        if (count > 0)
        {
            // allocate memory for MD5 digests in one array
            digest = (CMD5Digest*)malloc(count * sizeof(CMD5Digest));
            if (digest == NULL)
            {
                TRACE_E(LOW_MEMORY);
                return;
            }

            // set up the pointers
            CMD5Digest* iterator = digest;
            for (i = 0; i < Count; i++)
            {
                CFoundFilesData* file = At(i);
                if (file->Size > CQuadWord(0, 0))
                {
                    file->Group = (DWORD_PTR)iterator;
                    iterator++;
                }
                else
                    file->Group = 0;
            }

            // determine total file size for progress
            CQuadWord totalSize(0, 0);
            for (i = 0; i < Count; i++)
                totalSize += At(i)->Size;

            // retrieve the MD5 digest of files
            CQuadWord readSize(0, 0);
            int progress = -1;
            for (i = Count - 1; i >= 0; i--)
            {
                CFoundFilesData* file = At(i);
                if (file->Size > CQuadWord(0, 0))
                {
                    if (!GetMD5Digest(data, file, &progress, &readSize, &totalSize))
                    {
                        if (data->StopSearch)
                        {
                            // the user wants to stop searching
                            // trim the unprocessed items
                            int j;
                            for (j = 0; j <= i; j++)
                                Delete(0);
                            break; // show at least the duplicates that have been already found
                        }
                        // an error occurred during reading the file but the user wants to continue
                        // exclude the file from candidates
                        Delete(i);
                    }
                }
            }

            // search finished, preparing results
            data->SearchingText->Set(LoadStrW(IDS_FIND_DUPS_RESULTS));

            // sort the files again
            if (Count > 0)
                QuickSort(0, Count - 1, byName, bySize, TRUE);

            // remove items that occur only once
            RemoveSingleFiles(byName, bySize, TRUE);
        }
    }

    // set the Different bit
    SetDifferentFlag(byName, bySize, byContent);

    if (digest != NULL)
        free(digest);

    // assign numbers starting from 0 to the Group variable
    // files with the same Different bit will share the same value
    SetGroupByDifferentFlag();

    // add them to the listview
    int i;
    for (i = 0; i < Count; i++)
    {
        data->FoundFilesListView->Add(At(i));
        if (!data->FoundFilesListView->IsGood())
        {
            TRACE_E(LOW_MEMORY);
            data->FoundFilesListView->ResetState();
            // cut off items that were not added
            int j;
            for (j = Count - 1; j >= i; j--)
                Delete(j);
            // detach the already added ones
            DetachMembers();
            return;
        }
    }
    DetachMembers();
    return;
}

//*********************************************************************************
//
// CSearchForData
//

void CSearchForData::Set(const wchar_t* dirW, const wchar_t* masksGroupW, BOOL includeSubDirs)
{
    // one overload. The other two had no caller, and all three stored a narrow
    // Dir beside DirW with an AnsiToWide() fallback between them.
    DirW = dirW != NULL ? dirW : L"";
    MasksGroup.SetMasksString(masksGroupW);
    IncludeSubDirs = includeSubDirs;
}

//*********************************************************************************
//
// Search engine: a file's content is searched by common/find/FindContent.h (the Qt frontend's too);
// here is what it needs from the Find thread - its data and window, the tracked file handles, the
// view's reads guarded
//

// TestFileContentAux uses __try/__except (SEH), which under /EHsc cannot
// coexist in the same function with a C++ object that needs unwind-driven destruction
// (MSVC C2712). The decoded std::wstring result must not live inline in the regexp-error
// branch below; isolating its construction and use in this helper keeps that object's
// lifetime entirely outside TestFileContentAux's own SEH-bearing scope.
void SendRegExpErrorLog(HWND hWindow, const char* lastErrorText)
{
    std::wstring lastErrW = sally::legacy_search::DecodeEngineAcp(lastErrorText);
    FIND_LOG_ITEM log;
    log.Flags = FLI_ERROR;
    log.Text = lastErrW.c_str();
    log.Path = NULL;
    SendMessage(hWindow, WM_USER_ADDLOG, (WPARAM)&log, 0);
}

// a view searched with its reads guarded: a file that cannot be read part-way (a network drive gone)
// becomes a log entry and is not searched further
BOOL TestFileContentAux(BOOL& ok, std::uint64_t& fileOffset, std::uint64_t totalSize, DWORD viewSize,
                        const wchar_t* path, char* txt, CGrepData* data, sally::find::FindContentContext& context)
{
    SAL_TRY
    {
        return sally::find::FindTestContentView(ok, fileOffset, totalSize, viewSize, txt, *data, context) ? TRUE : FALSE;
    }
    SAL_EXCEPT(HandleFileException(GetExceptionInformation(), txt, viewSize))
    {
        // file error
        FIND_LOG_ITEM log;
        log.Flags = FLI_ERROR;
        log.Text = LoadStrW(IDS_FILEREADERROR2);
        log.Path = path;
        SendMessage(data->HWindow, WM_USER_ADDLOG, (WPARAM)&log, 0);
        ok = FALSE;   // not found
        return FALSE; // do not continue searching
    }
}

namespace
{
class NativeFindContentContext final : public sally::find::FindContentContext
{
public:
    explicit NativeFindContentContext(CGrepData* data) : Data(data) {}

    bool Stopped() override { return Data->StopSearch != FALSE; }
    void Searching(const wchar_t* path) override { Data->SearchingText->Set(path); } // the current file
    void RegExpError(const char* lastErrorText) override { SendRegExpErrorLog(Data->HWindow, lastErrorText); }
    void FileError(const wchar_t* path, sally::find::FindContentFileError error, DWORD code) override
    {
        std::wstring message = FormatStrW(LoadStrW(error == sally::find::FindContentFileError::LinkSize ? IDS_GETLINKTGTFILESIZEERROR : IDS_ERROR_OPENING_FILE2),
                                          GetErrorTextOwned(code).c_str());
        FIND_LOG_ITEM log;
        log.Flags = FLI_ERROR;
        log.Text = message.c_str();
        log.Path = path;
        SendMessage(Data->HWindow, WM_USER_ADDLOG, (WPARAM)&log, 0);
    }
    HANDLE OpenFile(const wchar_t* path) override
    {
        return SalCreateFileH(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                              FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    }
    void CloseFile(HANDLE file) override { SalCloseFileH(file); }
    bool TestView(BOOL& ok, std::uint64_t& fileOffset, std::uint64_t totalSize, DWORD viewSize, const wchar_t* path,
                  char* txt, sally::find::FindContentData&) override
    {
        return TestFileContentAux(ok, fileOffset, totalSize, viewSize, path, txt, Data, *this) != FALSE;
    }

private:
    CGrepData* Data;
};
} // namespace

// links: their size is 0, the target's is read
BOOL TestFileContentW(DWORD sizeLow, DWORD sizeHigh, const wchar_t* pathW,
                      CGrepData* data, BOOL isLink)
{
    NativeFindContentContext context(data);
    return sally::find::FindTestFileContent(*gFileSystem, sizeLow, sizeHigh, pathW, isLink != FALSE, *data, context,
                                            sally::find::FindContentViewSize, AllocationGranularity)
               ? TRUE
               : FALSE;
}

BOOL AddFoundItem(const wchar_t* path, const wchar_t* name,
                  DWORD sizeLow, DWORD sizeHigh, DWORD attr, const FILETIME* lastWrite, BOOL isDir,
                  CGrepData* data, CDuplicateCandidates* duplicateCandidates)
{
    if (duplicateCandidates != NULL && isDir) // directories are irrelevant to us when searching for duplicates
        return TRUE;

    CFoundFilesData* foundData = new CFoundFilesData;
    if (foundData != NULL)
    {
        BOOL good = foundData->Set(path, name,
                                   CQuadWord(sizeLow, sizeHigh),
                                   attr, lastWrite, isDir);
        if (good)
        {
            if (duplicateCandidates == NULL)
            {
                // duplicateCandidates == NULL, adding the item to data->FoundFilesListView
                data->FoundFilesListView->Add(foundData);
                if (!data->FoundFilesListView->IsGood())
                {
                    data->FoundFilesListView->ResetState();
                    delete foundData;
                    foundData = NULL;
                }
                else
                {
                    // request a listview redraw after every 100 added items
                    // also after 0.5 seconds has passed since the last redraw
                    // we also call update for each item when grepping
                    if (data->FoundFilesListView->GetCount() >= data->FoundVisibleCount + 100 ||
                        SalGetTickCount() - data->FoundVisibleTick >= 500
                        /* || data->Grep*/) // a half-second update interval is enough even for grepping
                    {
                        SendMessage(data->HWindow, WM_USER_ADDFILE, 0, 0);
                    }
                    else
                        data->NeedRefresh = TRUE; // we will redraw at latest after 0.5 second
                }
            }
            else
            {
                // duplicateCandidates != NULL, adding the item to duplicateCandidates
                duplicateCandidates->Add(foundData);
                if (!duplicateCandidates->IsGood())
                {
                    duplicateCandidates->ResetState();
                    delete foundData;
                    foundData = NULL;
                }
            }
        }
        else
        {
            delete foundData;
            foundData = NULL;
        }
    }
    if (foundData == NULL)
    {
        FIND_LOG_ITEM log;
        log.Flags = FLI_ERROR;
        log.Text = LoadStrW(IDS_CANTSHOWRESULTS);
        log.Path = NULL;
        SendMessage(data->HWindow, WM_USER_ADDLOG, (WPARAM)&log, 0);

        data->StopSearch = TRUE;
        return FALSE;
    }
    return TRUE;
}

namespace
{
// the walk's file system: the tracked handles of this module
class NativeFindWalkEnumerator final : public sally::find::FindWalkEnumerator
{
public:
    HANDLE First(const wchar_t* pattern, WIN32_FIND_DATAW* data) override { return SalFindFirstFileHW(pattern, data); }
    BOOL Next(HANDLE find, WIN32_FIND_DATAW* data) override { return SalLPFindNextFile(find, data); }
    void Close(HANDLE find) override { SalLPFindClose(find); }
};

// the walk's checks and results for the Find thread: the found items list view (or the duplicates'
// candidates), the log, the "Searching:" text
class NativeFindWalkSink final : public sally::find::FindWalkSink
{
public:
    NativeFindWalkSink(CMaskGroup* masksGroup, CGrepData* data, CDuplicateCandidates* duplicateCandidates,
                       CFindIgnore* ignoreList)
        : MasksGroup(masksGroup), Data(data), DuplicateCandidates(duplicateCandidates), IgnoreList(ignoreList)
    {
    }

    bool Ignored(const std::wstring& pathWithSeparator, int startPathLen) override
    {
        return IgnoreList != NULL && IgnoreList->Contains(pathWithSeparator.c_str(), startPathLen);
    }
    void Skipped(const std::wstring& pathWithSeparator) override
    {
        FIND_LOG_ITEM log;
        log.Flags = FLI_INFO;
        log.Text = LoadStrW(IDS_FINDLOG_SKIP);
        log.Path = pathWithSeparator.c_str();
        SendMessage(Data->HWindow, WM_USER_ADDLOG, (WPARAM)&log, 0);
    }
    void Searching(const std::wstring& text) override { Data->SearchingText->Set(text.c_str()); }
    void Entry() override
    {
        // after finding an item without displaying it and once 0.5 s have passed since the last
        // redraw, we request the listview to redraw
        if (Data->NeedRefresh && SalGetTickCount() - Data->FoundVisibleTick >= 500)
        {
            SendMessage(Data->HWindow, WM_USER_ADDFILE, 0, 0);
            Data->NeedRefresh = FALSE;
        }
    }
    bool Accepts(const WIN32_FIND_DATAW& file, bool isDir) override
    {
        // the criteria: attributes, size, date and time
        CQuadWord size(file.nFileSizeLow, file.nFileSizeHigh);
        const BOOL fileTypeOK = Data->FileTypeMode == fftmAll || (Data->FileTypeMode == fftmFiles && !isDir) ||
                                (Data->FileTypeMode == fftmFolders && isDir);
        return fileTypeOK && Data->Criteria.Test(file.dwFileAttributes, &size, &file.ftLastWriteTime);
    }
    bool AcceptsName(const wchar_t* name) override { return MasksGroup->AgreeMasks(name, NULL) != FALSE; }
    bool AcceptsContent(const std::wstring& fullPath, const WIN32_FIND_DATAW& file, bool isLink) override
    {
        // links: nFileSizeLow == 0 && nFileSizeHigh == 0, the size is read by SalGetFileSize()
        return TestFileContentW(file.nFileSizeLow, file.nFileSizeHigh, fullPath.c_str(), Data, isLink) != FALSE;
    }
    void Found(const std::wstring& directory, const WIN32_FIND_DATAW& file, bool isDir) override
    {
        AddFoundItem(directory.c_str(), file.cFileName, file.nFileSizeLow, file.nFileSizeHigh, file.dwFileAttributes,
                     &file.ftLastWriteTime, isDir, Data, DuplicateCandidates);
    }
    void DirectoryError(const std::wstring& directory, DWORD error, bool atFirst) override
    {
        std::wstring message = FormatStrW(LoadStrW(IDS_DIRERRORFORMAT), GetErrorTextOwned(error).c_str());
        FIND_LOG_ITEM log;
        log.Flags = atFirst ? FLI_ERROR | FLI_IGNORE : FLI_ERROR;
        log.Text = message.c_str();
        log.Path = directory.c_str();
        SendMessage(Data->HWindow, WM_USER_ADDLOG, (WPARAM)&log, 0);
    }
    bool Stopped() override { return Data->StopSearch != FALSE; }

private:
    CMaskGroup* MasksGroup;
    CGrepData* Data;
    CDuplicateCandidates* DuplicateCandidates;
    CFindIgnore* IgnoreList;
};
} // namespace

// The walk is common/find/FindWalk.h's (the Qt frontend's too): per folder its entries in the file
// system's order, its subfolders after them; found items go to data->FoundFilesListView, or to
// 'duplicateCandidates' when that is not NULL.
void SearchDirectoryW(std::wstring& pathW, size_t endIndex, int startPathLen,
                      CMaskGroup* masksGroup, BOOL includeSubDirs, CGrepData* data,
                      CDuplicateCandidates* duplicateCandidates, CFindIgnore* ignoreList)
{
    SLOW_CALL_STACK_MESSAGE5("SearchDirectoryW(%ls, , %d, %ls, %d, , )", pathW.c_str(), startPathLen,
                             masksGroup->GetMasksString(), includeSubDirs);
    NativeFindWalkEnumerator files;
    NativeFindWalkSink sink(masksGroup, data, duplicateCandidates, ignoreList);
    sally::find::FindWalkDirectory(files, pathW, endIndex, startPathLen, includeSubDirs != FALSE, data->Grep != FALSE, L'\\',
                                   sink);
}

void RefineData(CMaskGroup* masksGroup, CGrepData* data)
{
    int refineCount = data->FoundFilesListView->GetDataForRefineCount();
    int oldProgress = -1;

    int i;
    for (i = 0; i < refineCount && !data->StopSearch; i++)
    {
        if (!data->Grep)
        {
            // if grepping is disabled, show progress in percent
            int progress = (int)((double)i / (double)refineCount * 100.0);
            if (progress != oldProgress)
            {
                wchar_t buf[20];
                _snwprintf_s(buf, _TRUNCATE, L"%d%%", progress);
                data->SearchingText->Set(buf); // set the current path
                oldProgress = progress;
            }
        }

        CFoundFilesData* refineData = data->FoundFilesListView->GetDataForRefine(i);

        // the type, the criteria (attributes, size, date, time), the name, the content
        // (common/find/FindRefine.h)
        BOOL ok = sally::find::FindRefineAccepts(
            data->FileTypeMode, refineData->IsDir != 0,
            [&] { return data->Criteria.Test(refineData->Attr, &refineData->Size, &refineData->LastWrite) != FALSE; },
            // wide: the genuine wide name, not the CP_ACP mirror
            [&] { return masksGroup->AgreeMasks(refineData->NameW.c_str(), NULL) != FALSE; },
            data->Grep != FALSE,
            [&] {
                std::wstring fullPathW = refineData->GetFullNameW();
                // links: refineData->Size == 0, the file size must be obtained via SalGetFileSize()
                BOOL isLink = (refineData->Attr & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
                return TestFileContentW(refineData->Size.LoDWord, refineData->Size.HiDWord,
                                        fullPathW.c_str(), data, isLink) != FALSE;
            })
                      ? TRUE
                      : FALSE;

        // if refine==1 (intersect) and the item matches, add it
        // if refine==2 (subtract) and the item does not match, add it
        if (sally::find::FindRefineKeeps(data->Refine, ok != FALSE))
        {
            AddFoundItem(refineData->PathW.c_str(), refineData->NameW.c_str(),
                          refineData->Size.LoDWord, refineData->Size.HiDWord,
                          refineData->Attr, &refineData->LastWrite,
                          refineData->IsDir, data, NULL);
        }
    }
}

unsigned GrepThreadFBody(void* ptr)
{
    CALL_STACK_MESSAGE1("GrepThreadFBody()");

    SetThreadNameInVCAndTrace(L"Grep");
    TRACE_I("Begin");
    //  Sleep(200);  // give the dialog a moment to redraw...
    CGrepData* data = (CGrepData*)ptr;
    data->NeedRefresh = FALSE;
    data->Criteria.PrepareForTest();
    if (data->Refine != 0)
    {
        if (data->Data->Count > 0)
        {
            CMaskGroup* mg = &data->Data->At(0)->MasksGroup;
            int errorPos;
            if (mg->PrepareMasks(errorPos))
            {
                RefineData(mg, data);
            }
            else
            {
                TRACE_E("PrepareMasks failed errorPos=" << errorPos);
                data->StopSearch = TRUE;
            }
        }
    }
    else
    {
        // if we search for duplicates, data are primarily placed into this array
        // after scanning all directories, the array is sorted (by name or by size)
        // if content is checked, MD5 is calculated for ambiguous cases
        // afterwards the data are passed to FoundFilesListView
        CDuplicateCandidates* duplicateCandidates = NULL;
        if (data->FindDuplicates)
        {
            duplicateCandidates = new CDuplicateCandidates;
            if (duplicateCandidates == NULL)
            {
                TRACE_E(LOW_MEMORY); // the algorithm will run even without the stack
                data->StopSearch = TRUE;
            }
        }

        if (!data->StopSearch)
        {
            int i;
            for (i = 0; i < data->Data->Count; i++)
            {
                CSearchForData* searchData = data->Data->At(i);
                // DirW is the only representation now, so the AnsiToWide()
                // fallback is gone. 'pathA' existed only to compute startPathLen from the ANSI
                // mirror; CFindIgnore compares against WIDE lengths, so that is pathW.length().
                std::wstring pathW = searchData->DirW;
                if (!pathW.empty() && pathW[pathW.length() - 1] != L'\\' && pathW[pathW.length() - 1] != L'/')
                    pathW.push_back(L'\\');
                const int len = (int)pathW.length();
                CMaskGroup* mg = &searchData->MasksGroup;
                int errorPos;
                if (!mg->PrepareMasks(errorPos))
                {
                    TRACE_E("PrepareMasks failed errorPos=" << errorPos);
                    data->StopSearch = TRUE;
                    break;
                }

                BOOL includeSubDirs = searchData->IncludeSubDirs;

                // create a local copy of the ignore list since it has to be processed anyway
                // and as a bonus the user can edit the ignore list while searching
                CFindIgnore* ignoreList = new CFindIgnore;
                if (ignoreList == NULL)
                    TRACE_E(LOW_MEMORY); // the algorithm will run even without the ignore list
                else
                {
                    if (!ignoreList->Prepare(data->IgnoreSnapshot))
                    {
                        delete ignoreList;
                        ignoreList = NULL;
                    }
                }

                SearchDirectoryW(pathW, pathW.length(), len, mg, includeSubDirs, data, duplicateCandidates, ignoreList);

                if (ignoreList != NULL)
                    delete ignoreList;

                if (data->StopSearch)
                    break;
            }
        }
        if (duplicateCandidates != NULL)
        {
            if (!data->StopSearch)
                duplicateCandidates->Examine(data);
            delete duplicateCandidates;
        }
    }

    data->SearchStopped = data->StopSearch;
    SendMessage(data->HWindow, WM_USER_ADDFILE, 0, 0); // update the listview
    PostMessage(data->HWindow, WM_COMMAND, IDC_FIND_STOP, 0);
    TRACE_I("End");
    return 0;
}

unsigned GrepThreadFEH(void* param)
{
#ifndef CALLSTK_DISABLE
    SAL_TRY
    {
#endif // CALLSTK_DISABLE
        return GrepThreadFBody(param);
#ifndef CALLSTK_DISABLE
    }
    SAL_EXCEPT(CCallStack::HandleException(GetExceptionInformation()))
    {
        TRACE_I("Thread Grep: calling ExitProcess(1).");
        //    ExitProcess(1);
        gProcess->TerminateCurrentProcess(1); // harder exit (this call still performs some operations)
        return 1;
    }
#endif // CALLSTK_DISABLE
}

DWORD WINAPI GrepThreadF(void* param)
{
#ifndef CALLSTK_DISABLE
    CCallStack stack;
#endif // CALLSTK_DISABLE
    return GrepThreadFEH(param);
}

//*********************************************************************************
//
// CSearchingString
//

CSearchingString::CSearchingString()
{
    BaseLen = 0;
    Dirty = FALSE;
}

CSearchingString::~CSearchingString()
{
}

void CSearchingString::SetBase(const wchar_t* buf)
{
    Section.Enter();
    Buffer = buf != NULL ? buf : L"";
    BaseLen = Buffer.length();
    Section.Leave();
}

void CSearchingString::Set(const wchar_t* buf)
{
    Section.Enter();
    if (Buffer.length() > BaseLen)
        Buffer.resize(BaseLen);
    Buffer.append(buf != NULL ? buf : L"");
    Dirty = TRUE;
    Section.Leave();
}

void CSearchingString::Get(wchar_t* buf, int bufSize)
{
    Section.Enter();
    SalStrCopyN(buf, Buffer.c_str(), bufSize);
    Section.Leave();
}

std::wstring CSearchingString::GetWString()
{
    Section.Enter();
    std::wstring text = Buffer;
    Section.Leave();
    return text;
}

void CSearchingString::SetDirty(BOOL dirty)
{
    Section.Enter();
    Dirty = dirty;
    Section.Leave();
}

BOOL CSearchingString::GetDirty()
{
    BOOL r;
    Section.Enter();
    r = Dirty;
    Section.Leave();
    return r;
}

//*********************************************************************************
//
// Find Dialog Thread functions
//

struct CTFDData
{
    CFindDialog* FindDialog;
    BOOL Success;
};

unsigned ThreadFindDialogMessageLoopBody(void* parameter)
{
    CALL_STACK_MESSAGE1("ThreadFindDialogMessageLoopBody()");
    BOOL ok;

    { // this block ensures destructors are called properly before calling _end_thread() (see below)
        SetThreadNameInVCAndTrace(L"FindDialog");
        TRACE_I("Begin");
        CTFDData* data = (CTFDData*)parameter;
        CFindDialog* findDialog = data->FindDialog;
        findDialog->SetZeroOnDestroy(&findDialog); // on WM_DESTROY the pointer is zeroed
                                                   // protection against accessing an invalid pointer
                                                   // from the message loop after the window is destroyed

        data->Success = TRUE;

        SalSetCurrentThreadPriority(THREAD_PRIORITY_ABOVE_NORMAL);

        if (findDialog->Create() != NULL)
        {
            SetForegroundWindow(findDialog->HWindow);
            UpdateWindow(findDialog->HWindow);
        }
        else
            data->Success = FALSE;

        ok = data->Success;
        data = NULL;                  // no longer valid afterwards
        SalSetEvent(FindDialogContinue); // let the main thread continue

        if (ok) // if the window was created, run the message loop
        {
            CALL_STACK_MESSAGE1("ThreadFindDialogMessageLoopBody::message_loop");

            MSG msg;
            HWND findDialogHWindow = findDialog->HWindow; // because of WM_QUIT, when the window will no longer be allocated
            BOOL haveMSG = FALSE;                         // FALSE means GetMessageW() should be called in the loop condition
            while (haveMSG || GetMessageW(&msg, NULL, 0, 0))
            {
                haveMSG = FALSE;
                if ((msg.message == WM_SYSKEYDOWN || msg.message == WM_KEYDOWN) &&
                    msg.wParam != VK_MENU && msg.wParam != VK_CONTROL && msg.wParam != VK_SHIFT)
                    SetCurrentToolTip(NULL, 0); // turn off the tooltip
                // ensure messages reach our menu (avoids the need for a keyboard hook)
                if (findDialog == NULL || !findDialog->IsMenuBarMessage(&msg))
                {
                    if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE && findDialog != NULL)
                        findDialog->SetProcessingEscape(TRUE);
                    if (findDialog == NULL ||
                        (!findDialog->TranslateActionShortcut(msg)) &&
                            (!findDialog->ManageHiddenShortcuts(&msg)) &&
                            (!IsDialogMessage(findDialogHWindow, &msg)))
                    {
                        TranslateMessage(&msg); // prevent generating WM_CHAR -> would cause a beep on Cancel
                        DispatchMessageW(&msg);
                    }
                    if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE && findDialog != NULL)
                        findDialog->SetProcessingEscape(FALSE);
                }

                if (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE))
                {
                    if (msg.message == WM_QUIT)
                        break;      // equivalent to the situation when GetMessageW() is returning FALSE
                    haveMSG = TRUE; // a message is pending; process it without calling GetMessageW()
                }
                else // if there is no message in the queue, perform Idle processing
                {
                    if (findDialog != NULL)
                        findDialog->OnEnterIdle();
                }
            }
        }

        TRACE_I("End");
    }

#ifndef CALLSTK_DISABLE
    CCallStack::ReleaseBeforeExitThread(); // before exiting the thread, we must release call-stack data (still in protected section - generating our bug report)
#endif                                     // CALLSTK_DISABLE
    SalExitCurrentThread(ok ? 0 : 1);
}

unsigned ThreadFindDialogMessageLoopEH(void* param)
{
#ifndef CALLSTK_DISABLE
    SAL_TRY
    {
#endif // CALLSTK_DISABLE
        return ThreadFindDialogMessageLoopBody(param);
#ifndef CALLSTK_DISABLE
    }
    SAL_EXCEPT(CCallStack::HandleException(GetExceptionInformation()))
    {
        TRACE_I("Thread FindDialogMessageLoop: calling ExitProcess(1).");
        //    ExitProcess(1);
        gProcess->TerminateCurrentProcess(1); // harder exit (this call still performs some operations)
        return 1;
    }
#endif // CALLSTK_DISABLE
}

DWORD WINAPI ThreadFindDialogMessageLoop(void* param)
{
    CCallStack stack;
    return ThreadFindDialogMessageLoopEH(param);
}

BOOL OpenFindDialog(HWND hCenterAgainst, const wchar_t* initPath)
{
    CALL_STACK_MESSAGE3("OpenFindDialog(0x%p, %ls)", hCenterAgainst, initPath);
    return OpenFindDialog(hCenterAgainst, sally::find::BuildLookInSeed(initPath));
}

BOOL OpenFindDialog(HWND hCenterAgainst, const sally::find::LookInSeed& seed)
{

    HCURSOR hOldCur = SetCursor(LoadCursor(NULL, IDC_WAIT));

    const auto dispatcher = sally::commands::MainActionDispatcher();
    CFindDialog* findDlg = new CFindDialog(hCenterAgainst, seed, dispatcher);
    if (findDlg)
    {
        findDlg->ActionTargets = sally::commands::MainActionTargetService();
        findDlg->WindowActionService = sally::commands::MainActionWindowService();
    }
    if (findDlg != NULL && findDlg->IsGood())
    {
        CTFDData data;
        data.FindDialog = findDlg;

        DWORD ThreadID;
        HANDLE loop = SalCreateThread(ThreadFindDialogMessageLoop, &data, &ThreadID);
        if (loop == NULL)
        {
            TRACE_E("Unable to start ThreadFindDialogMessageLoop thread.");
            goto ERROR_TFD_CREATE;
        }

        SalWaitForSingleObject(FindDialogContinue, INFINITE); // wait until the thread starts
        if (!data.Success)
        {
            SalCloseThread(loop);
            goto ERROR_TFD_CREATE;
        }
        AddAuxThread(loop); // add the thread among existing viewers (killed on exit)
        SetCursor(hOldCur);
        return TRUE;
    }
    else
    {
        TRACE_E(LOW_MEMORY);

    ERROR_TFD_CREATE:

        if (findDlg != NULL)
            delete findDlg;

        SetCursor(hOldCur);
        return FALSE;
    }
    SetCursor(hOldCur);
    return TRUE;
}
