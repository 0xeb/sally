// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SalWin32Posix.h"
#include "common/SalThread.h"

#include <mutex>
#include <unordered_set>
#include "linux/PosixPath.h"

#include <cerrno>
#include <chrono>
#include <ctime>
#include <dlfcn.h>
#include <cstring>
#include <cwctype>
#include <string>
#include <sys/random.h>
#include <thread>
#include <unistd.h>

namespace
{

ULONGLONG Ticks(const FILETIME* time)
{
    return (static_cast<ULONGLONG>(time->dwHighDateTime) << 32) | time->dwLowDateTime;
}
void SetTicks(LPFILETIME time, ULONGLONG ticks)
{
    time->dwLowDateTime = static_cast<DWORD>(ticks);
    time->dwHighDateTime = static_cast<DWORD>(ticks >> 32);
}
constexpr ULONGLONG UnixEpoch = 116444736000000000ULL;

long long DaysFromCivil(int y, unsigned m, unsigned d)
{
    y -= m <= 2;
    const long long era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<long long>(doe) - 719468;
}

long LocalOffset(time_t utc)
{
    tm local{};
    localtime_r(&utc, &local);
    return local.tm_gmtoff;
}

int CopyOut(const std::wstring& text, LPWSTR buffer, int size)
{
    if (buffer == nullptr || size <= 0)
        return static_cast<int>(text.size()) + 1;
    const size_t n = text.size() < static_cast<size_t>(size - 1) ? text.size() : static_cast<size_t>(size - 1);
    wmemcpy(buffer, text.c_str(), n);
    buffer[n] = 0;
    return static_cast<int>(n);
}
}

HRESULT CoCreateGuid(GUID* guid)
{
    if (!guid)
        return E_INVALIDARG;
    GUID value{};
    if (getentropy(&value, sizeof(value)) != 0)
        return E_FAIL;
    value.Data3 = (value.Data3 & 0x0fff) | 0x4000;
    value.Data4[0] = (value.Data4[0] & 0x3f) | 0x80;
    *guid = value;
    return S_OK;
}

HANDLE CreateThread(LPSECURITY_ATTRIBUTES security, size_t stackSize, LPTHREAD_START_ROUTINE entry,
                    LPVOID parameter, DWORD flags, LPDWORD threadId)
{
    if (!entry || security || stackSize != 0 || flags != 0)
    {
        SetLastError(entry ? ERROR_NOT_SUPPORTED : ERROR_INVALID_PARAMETER);
        return nullptr;
    }
    try
    {
        HANDLE worker = SalCreateThread(entry, parameter, threadId);
        if (!worker)
            SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return worker;
    }
    catch (const std::bad_alloc&)
    {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return nullptr;
    }
}

#ifdef SAL_POSIX_PLUGIN
DWORD& SalLastErrorSlot()
{
    static DWORD* (*program)() = reinterpret_cast<DWORD* (*)()>(dlsym(RTLD_DEFAULT, "SalPosixLastErrorSlot"));
    if (program != nullptr)
        return *program();
    static thread_local DWORD error = 0;
    return error;
}
#else
extern "C" __attribute__((visibility("default"))) DWORD* SalPosixLastErrorSlot() { return &SalLastErrorSlot(); }
#endif

DWORD GetLastError() { return SalLastErrorSlot(); }
void SetLastError(DWORD error) { SalLastErrorSlot() = error; }

DWORD GetTickCount() { return static_cast<DWORD>(GetTickCount64()); }
ULONGLONG GetTickCount64()
{
    return static_cast<ULONGLONG>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                      std::chrono::steady_clock::now().time_since_epoch())
                                      .count());
}
void Sleep(DWORD milliseconds) { std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds)); }
DWORD GetCurrentThreadId() { return static_cast<DWORD>(std::hash<std::thread::id>()(std::this_thread::get_id())); }
DWORD GetCurrentProcessId() { return static_cast<DWORD>(getpid()); }
UINT RegisterWindowMessageW(LPCWSTR name)
{
    if (name == nullptr || *name == L'\0')
        return 0;
    uint32_t hash = 2166136261u;
    for (; *name; ++name)
        hash = (hash ^ static_cast<uint32_t>(*name)) * 16777619u;
    return 0xC000u + hash % 0x3FFFu;
}
BOOL Beep(DWORD, DWORD) { return TRUE; }
DWORD_PTR SHGetFileInfoW(LPCWSTR path, DWORD fileAttributes, SHFILEINFOW* info, UINT size, UINT flags)
{
    if (path == nullptr || info == nullptr || size < sizeof(SHFILEINFOW))
        return 0;
    std::memset(info, 0, sizeof(*info));
    std::wstring name(path);
    while (name.size() > 1 && (name.back() == L'/' || name.back() == L'\\'))
        name.pop_back();
    const size_t slash = name.find_last_of(L"/\\");
    const std::wstring leaf = slash == std::wstring::npos ? name : name.substr(slash + 1);
    bool folder = (flags & SHGFI_USEFILEATTRIBUTES) != 0 && (fileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    if ((flags & SHGFI_USEFILEATTRIBUTES) == 0)
    {
        const DWORD attributes = GetFileAttributesW(path);
        if (attributes == INVALID_FILE_ATTRIBUTES)
            return 0;
        folder = (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    }
    if (flags & SHGFI_DISPLAYNAME)
        wcsncpy(info->szDisplayName, leaf.c_str(), MAX_PATH - 1);
    if (flags & SHGFI_TYPENAME)
    {
        std::wstring type = L"File folder";
        if (!folder)
        {
            const size_t dot = leaf.find_last_of(L'.');
            type = L"File";
            if (dot != std::wstring::npos && dot > 0 && dot + 1 < leaf.size())
            {
                std::wstring extension = leaf.substr(dot + 1);
                for (wchar_t& c : extension)
                    c = static_cast<wchar_t>(std::towupper(c));
                type = extension + L" File";
            }
        }
        wcsncpy(info->szTypeName, type.c_str(), 79);
    }
    if (flags & SHGFI_ICON)
    {
        const int directory = (flags & SHGFI_USEFILEATTRIBUTES) != 0 ? (folder ? 1 : 0) : -1;
        info->hIcon = SalPosixFileIcon(path, directory, (flags & SHGFI_SMALLICON) != 0 ? 16 : 32);
        if (info->hIcon == nullptr)
            return 0;
    }
    return 1;
}
HANDLE GetCurrentThread() { return reinterpret_cast<HANDLE>(static_cast<intptr_t>(-2)); }
HANDLE GetCurrentProcess() { return reinterpret_cast<HANDLE>(static_cast<intptr_t>(-1)); }

DWORDLONG VerSetConditionMask(DWORDLONG mask, DWORD, BYTE) { return mask; }
BOOL VerifyVersionInfoW(LPOSVERSIONINFOEXW, DWORD, DWORDLONG) { return TRUE; }

DWORD GetModuleFileNameW(HMODULE module, LPWSTR buffer, DWORD size)
{
    Dl_info info{};
    const void* address = module != nullptr ? static_cast<const void*>(module) : reinterpret_cast<const void*>(&GetModuleFileNameW);
    std::wstring path;
    if (module == nullptr)
    {
        char self[4096];
        const ssize_t n = readlink("/proc/self/exe", self, sizeof(self) - 1);
        if (n > 0)
            path = SalWideFromUtf8(std::string(self, static_cast<size_t>(n)));
    }
    else if (dladdr(address, &info) != 0 && info.dli_fname != nullptr)
        path = SalWideFromUtf8(info.dli_fname);
    if (path.empty() || size == 0)
    {
        SetLastError(ERROR_MOD_NOT_FOUND);
        return 0;
    }
    if (path.size() >= size)
    {
        CopyOut(path, buffer, static_cast<int>(size));
        SetLastError(ERROR_INSUFFICIENT_BUFFER);
        return size;
    }
    return static_cast<DWORD>(CopyOut(path, buffer, static_cast<int>(size)));
}
HMODULE GetModuleHandleW(LPCWSTR) { return nullptr; }
DWORD GetShortPathNameW(LPCWSTR longPath, LPWSTR shortPath, DWORD size)
{
    const std::wstring path = longPath != nullptr ? longPath : L"";
    if (size <= path.size())
        return static_cast<DWORD>(path.size() + 1);
    return static_cast<DWORD>(CopyOut(path, shortPath, static_cast<int>(size)));
}
UINT GetSystemDirectoryW(LPWSTR buffer, UINT size) { return static_cast<UINT>(CopyOut(L"/usr/lib", buffer, static_cast<int>(size))); }
UINT GetWindowsDirectoryW(LPWSTR buffer, UINT size) { return static_cast<UINT>(CopyOut(L"/", buffer, static_cast<int>(size))); }
BOOL GetVolumePathNameW(LPCWSTR, LPWSTR volumePath, DWORD size)
{
    CopyOut(L"/", volumePath, static_cast<int>(size));
    return TRUE;
}
DWORD ExpandEnvironmentStringsW(LPCWSTR source, LPWSTR destination, DWORD size)
{
    const std::wstring text = source != nullptr ? source : L"";
    if (destination == nullptr || size <= text.size())
        return static_cast<DWORD>(text.size() + 1);
    CopyOut(text, destination, static_cast<int>(size));
    return static_cast<DWORD>(text.size() + 1);
}
DWORD GetEnvironmentVariableW(LPCWSTR name, LPWSTR buffer, DWORD size)
{
    const char* value = name != nullptr ? getenv(SalUtf8FromWide(name).c_str()) : nullptr;
    if (value == nullptr)
    {
        SetLastError(ERROR_ENVVAR_NOT_FOUND);
        return 0;
    }
    const std::wstring text = SalWideFromUtf8(value);
    if (buffer == nullptr || size <= text.size())
        return static_cast<DWORD>(text.size() + 1);
    return static_cast<DWORD>(CopyOut(text, buffer, static_cast<int>(size)));
}
DWORD GetTempPathW(DWORD size, LPWSTR buffer)
{
    const char* tmp = getenv("TMPDIR");
    std::wstring text = SalWideFromUtf8(tmp != nullptr && *tmp != 0 ? tmp : "/tmp");
    if (text.empty() || text.back() != L'/')
        text += L'/';
    if (buffer == nullptr || size <= text.size())
        return static_cast<DWORD>(text.size() + 1);
    return static_cast<DWORD>(CopyOut(text, buffer, static_cast<int>(size)));
}
extern "C" __attribute__((visibility("default"))) DWORD* SalPosixDialogErrorSlot()
{
    static thread_local DWORD error = 0;
    return &error;
}
DWORD& SalPosixCommDlgError()
{
    static DWORD* (*program)() = reinterpret_cast<DWORD* (*)()>(dlsym(RTLD_DEFAULT, "SalPosixDialogErrorSlot"));
    return program != nullptr ? *program() : *SalPosixDialogErrorSlot();
}
DWORD CommDlgExtendedError() { return SalPosixCommDlgError(); }

int MultiByteToWideChar(UINT, DWORD, LPCSTR text, int length, LPWSTR wide, int wideLength)
{
    if (text == nullptr)
        return 0;
    const std::string bytes = length < 0 ? std::string(text) + '\0' : std::string(text, static_cast<size_t>(length));
    const std::wstring out = SalWideFromUtf8(bytes.c_str()) + (length < 0 ? std::wstring(1, L'\0') : std::wstring());
    if (wideLength == 0)
        return static_cast<int>(out.size());
    if (static_cast<size_t>(wideLength) < out.size())
    {
        SetLastError(ERROR_INSUFFICIENT_BUFFER);
        return 0;
    }
    wmemcpy(wide, out.data(), out.size());
    return static_cast<int>(out.size());
}
int WideCharToMultiByte(UINT, DWORD, LPCWSTR wide, int wideLength, LPSTR text, int length, LPCSTR, LPBOOL usedDefault)
{
    if (usedDefault != nullptr)
        *usedDefault = FALSE;
    if (wide == nullptr)
        return 0;
    const std::wstring in = wideLength < 0 ? std::wstring(wide) : std::wstring(wide, static_cast<size_t>(wideLength));
    std::string out = SalUtf8FromWide(in);
    if (wideLength < 0)
        out.push_back('\0');
    if (length == 0)
        return static_cast<int>(out.size());
    if (static_cast<size_t>(length) < out.size())
    {
        SetLastError(ERROR_INSUFFICIENT_BUFFER);
        return 0;
    }
    memcpy(text, out.data(), out.size());
    return static_cast<int>(out.size());
}
LPWSTR CharUpperW(LPWSTR text)
{
    if (IS_INTRESOURCE(text))
        return reinterpret_cast<LPWSTR>(static_cast<ULONG_PTR>(towupper(static_cast<wint_t>(reinterpret_cast<ULONG_PTR>(text)))));
    for (LPWSTR p = text; *p != 0; ++p)
        *p = static_cast<wchar_t>(towupper(static_cast<wint_t>(*p)));
    return text;
}
LPWSTR CharLowerW(LPWSTR text)
{
    if (IS_INTRESOURCE(text))
        return reinterpret_cast<LPWSTR>(static_cast<ULONG_PTR>(towlower(static_cast<wint_t>(reinterpret_cast<ULONG_PTR>(text)))));
    for (LPWSTR p = text; *p != 0; ++p)
        *p = static_cast<wchar_t>(towlower(static_cast<wint_t>(*p)));
    return text;
}
DWORD CharUpperBuffW(LPWSTR text, DWORD length)
{
    for (DWORD i = 0; i < length; ++i)
        text[i] = static_cast<wchar_t>(towupper(static_cast<wint_t>(text[i])));
    return length;
}
DWORD CharLowerBuffW(LPWSTR text, DWORD length)
{
    for (DWORD i = 0; i < length; ++i)
        text[i] = static_cast<wchar_t>(towlower(static_cast<wint_t>(text[i])));
    return length;
}
BOOL IsCharAlphaW(WCHAR ch) { return iswalpha(static_cast<wint_t>(ch)) != 0; }
BOOL IsCharAlphaNumericW(WCHAR ch) { return iswalnum(static_cast<wint_t>(ch)) != 0; }
int lstrlenW(LPCWSTR text) { return text != nullptr ? static_cast<int>(wcslen(text)) : 0; }
int lstrlenA(LPCSTR text) { return text != nullptr ? static_cast<int>(strlen(text)) : 0; }
int lstrcmpiW(LPCWSTR a, LPCWSTR b) { return wcscasecmp(a, b); }
int lstrcmpW(LPCWSTR a, LPCWSTR b) { return wcscmp(a, b); }
LPWSTR lstrcpyW(LPWSTR d, LPCWSTR s) { return wcscpy(d, s); }
LPWSTR lstrcpynW(LPWSTR d, LPCWSTR s, int n)
{
    if (n <= 0)
        return d;
    wcsncpy(d, s, static_cast<size_t>(n - 1));
    d[n - 1] = 0;
    return d;
}
LPSTR lstrcpynA(LPSTR d, LPCSTR s, int n)
{
    if (n <= 0)
        return d;
    strncpy(d, s, static_cast<size_t>(n - 1));
    d[n - 1] = 0;
    return d;
}
int CompareStringW(LCID, DWORD flags, LPCWSTR a, int an, LPCWSTR b, int bn)
{
    const std::wstring x = an < 0 ? std::wstring(a) : std::wstring(a, static_cast<size_t>(an));
    const std::wstring y = bn < 0 ? std::wstring(b) : std::wstring(b, static_cast<size_t>(bn));
    const int c = (flags & NORM_IGNORECASE) != 0 ? wcscasecmp(x.c_str(), y.c_str()) : wcscmp(x.c_str(), y.c_str());
    return c < 0 ? CSTR_LESS_THAN : c > 0 ? CSTR_GREATER_THAN : CSTR_EQUAL;
}

HLOCAL LocalAlloc(UINT flags, SIZE_T bytes) { return (flags & LMEM_ZEROINIT) != 0 ? calloc(1, bytes ? bytes : 1) : malloc(bytes ? bytes : 1); }
HLOCAL LocalFree(HLOCAL memory)
{
    free(memory);
    return nullptr;
}
namespace
{
struct PrivateHeap
{
    std::mutex lock;
    std::unordered_set<void*> blocks;
};
char processHeapToken;
HANDLE ProcessHeap() { return &processHeapToken; }
}
HANDLE HeapCreate(DWORD, SIZE_T, SIZE_T) { return new PrivateHeap; }
HANDLE GetProcessHeap() { return ProcessHeap(); }
BOOL HeapDestroy(HANDLE heap)
{
    auto* h = static_cast<PrivateHeap*>(heap);
    if (h == nullptr || heap == ProcessHeap())
        return FALSE;
    for (void* block : h->blocks)
        free(block);
    delete h;
    return TRUE;
}
LPVOID HeapAlloc(HANDLE heap, DWORD flags, SIZE_T bytes)
{
    auto* h = static_cast<PrivateHeap*>(heap);
    if (h == nullptr)
        return nullptr;
    void* block = (flags & HEAP_ZERO_MEMORY) != 0 ? calloc(1, bytes ? bytes : 1) : malloc(bytes ? bytes : 1);
    if (block != nullptr && heap != ProcessHeap())
    {
        std::lock_guard<std::mutex> guard(h->lock);
        h->blocks.insert(block);
    }
    return block;
}
BOOL HeapFree(HANDLE heap, DWORD, LPVOID memory)
{
    auto* h = static_cast<PrivateHeap*>(heap);
    if (h == nullptr || memory == nullptr)
        return memory == nullptr;
    if (heap != ProcessHeap())
    {
        std::lock_guard<std::mutex> guard(h->lock);
        if (h->blocks.erase(memory) == 0)
            return FALSE;
    }
    free(memory);
    return TRUE;
}
HGLOBAL GlobalAlloc(UINT flags, SIZE_T bytes) { return (flags & GMEM_ZEROINIT) != 0 ? calloc(1, bytes ? bytes : 1) : malloc(bytes ? bytes : 1); }
HGLOBAL GlobalFree(HGLOBAL memory)
{
    free(memory);
    return nullptr;
}
LPVOID GlobalLock(HGLOBAL memory) { return memory; }
BOOL GlobalUnlock(HGLOBAL) { return TRUE; }

BOOL FileTimeToLocalFileTime(const FILETIME* fileTime, LPFILETIME localFileTime)
{
    const ULONGLONG ticks = Ticks(fileTime);
    const time_t utc = static_cast<time_t>((static_cast<long long>(ticks) - static_cast<long long>(UnixEpoch)) / 10000000LL);
    SetTicks(localFileTime, ticks + static_cast<ULONGLONG>(static_cast<long long>(LocalOffset(utc)) * 10000000LL));
    return TRUE;
}
BOOL LocalFileTimeToFileTime(const FILETIME* localFileTime, LPFILETIME fileTime)
{
    const ULONGLONG ticks = Ticks(localFileTime);
    const time_t guess = static_cast<time_t>((static_cast<long long>(ticks) - static_cast<long long>(UnixEpoch)) / 10000000LL);
    SetTicks(fileTime, ticks - static_cast<ULONGLONG>(static_cast<long long>(LocalOffset(guess - LocalOffset(guess))) * 10000000LL));
    return TRUE;
}
BOOL FileTimeToSystemTime(const FILETIME* fileTime, LPSYSTEMTIME systemTime)
{
    const ULONGLONG ticks = Ticks(fileTime);
    const long long seconds = static_cast<long long>(ticks / 10000000ULL) - 11644473600LL;
    long long days = seconds >= 0 ? seconds / 86400 : (seconds - 86399) / 86400;
    long long rest = seconds - days * 86400;
    days += 719468;
    const long long era = (days >= 0 ? days : days - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(days - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    const unsigned d = doy - (153 * mp + 2) / 5 + 1;
    const unsigned m = mp < 10 ? mp + 3 : mp - 9;
    const long long y = static_cast<long long>(yoe) + era * 400 + (m <= 2);
    systemTime->wYear = static_cast<WORD>(y);
    systemTime->wMonth = static_cast<WORD>(m);
    systemTime->wDay = static_cast<WORD>(d);
    systemTime->wDayOfWeek = static_cast<WORD>(((seconds >= 0 ? seconds / 86400 : (seconds - 86399) / 86400) % 7 + 11) % 7);
    systemTime->wHour = static_cast<WORD>(rest / 3600);
    systemTime->wMinute = static_cast<WORD>(rest / 60 % 60);
    systemTime->wSecond = static_cast<WORD>(rest % 60);
    systemTime->wMilliseconds = static_cast<WORD>(ticks / 10000ULL % 1000ULL);
    return TRUE;
}
BOOL SystemTimeToFileTime(const SYSTEMTIME* st, LPFILETIME fileTime)
{
    if (st->wMonth < 1 || st->wMonth > 12 || st->wDay < 1 || st->wDay > 31 || st->wHour > 23 || st->wMinute > 59 ||
        st->wSecond > 59 || st->wMilliseconds > 999)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    const long long seconds = DaysFromCivil(st->wYear, st->wMonth, st->wDay) * 86400LL + st->wHour * 3600LL + st->wMinute * 60LL + st->wSecond;
    const long long ticks = (seconds + 11644473600LL) * 10000000LL + st->wMilliseconds * 10000LL;
    if (ticks < 0)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    SetTicks(fileTime, static_cast<ULONGLONG>(ticks));
    return TRUE;
}
void GetSystemTimeAsFileTime(LPFILETIME fileTime)
{
    timespec now{};
    clock_gettime(CLOCK_REALTIME, &now);
    SetTicks(fileTime, UnixEpoch + static_cast<ULONGLONG>(now.tv_sec) * 10000000ULL + static_cast<ULONGLONG>(now.tv_nsec) / 100ULL);
}
void GetSystemTime(LPSYSTEMTIME systemTime)
{
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    FileTimeToSystemTime(&now, systemTime);
}
void GetLocalTime(LPSYSTEMTIME systemTime)
{
    FILETIME now, local;
    GetSystemTimeAsFileTime(&now);
    FileTimeToLocalFileTime(&now, &local);
    FileTimeToSystemTime(&local, systemTime);
}
BOOL DosDateTimeToFileTime(WORD fatDate, WORD fatTime, LPFILETIME fileTime)
{
    SYSTEMTIME st{};
    st.wYear = static_cast<WORD>(1980 + (fatDate >> 9));
    st.wMonth = static_cast<WORD>((fatDate >> 5) & 0x0F);
    st.wDay = static_cast<WORD>(fatDate & 0x1F);
    st.wHour = static_cast<WORD>(fatTime >> 11);
    st.wMinute = static_cast<WORD>((fatTime >> 5) & 0x3F);
    st.wSecond = static_cast<WORD>((fatTime & 0x1F) * 2);
    return SystemTimeToFileTime(&st, fileTime);
}
BOOL FileTimeToDosDateTime(const FILETIME* fileTime, LPWORD fatDate, LPWORD fatTime)
{
    SYSTEMTIME st;
    FileTimeToSystemTime(fileTime, &st);
    if (st.wYear < 1980 || st.wYear > 2107)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    *fatDate = static_cast<WORD>(((st.wYear - 1980) << 9) | (st.wMonth << 5) | st.wDay);
    *fatTime = static_cast<WORD>((st.wHour << 11) | (st.wMinute << 5) | (st.wSecond / 2));
    return TRUE;
}
LONG CompareFileTime(const FILETIME* a, const FILETIME* b)
{
    const ULONGLONG x = Ticks(a), y = Ticks(b);
    return x < y ? -1 : x > y ? 1 : 0;
}
void OutputDebugStringW(LPCWSTR) {}
void OutputDebugStringA(LPCSTR) {}
void DebugBreak() {}

DWORD FormatMessageW(DWORD flags, LPCVOID, DWORD messageId, DWORD, LPWSTR buffer, DWORD size, va_list*)
{
    const std::wstring text = SalWideFromUtf8(strerror(static_cast<int>(messageId)));
    if ((flags & FORMAT_MESSAGE_ALLOCATE_BUFFER) != 0)
    {
        auto* out = static_cast<wchar_t*>(LocalAlloc(LPTR, (text.size() + 1) * sizeof(wchar_t)));
        if (out == nullptr)
            return 0;
        wmemcpy(out, text.c_str(), text.size() + 1);
        *reinterpret_cast<LPWSTR*>(buffer) = out;
        return static_cast<DWORD>(text.size());
    }
    return static_cast<DWORD>(CopyOut(text, buffer, static_cast<int>(size)));
}
