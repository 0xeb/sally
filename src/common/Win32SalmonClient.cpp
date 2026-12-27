// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "common/Win32SalmonClient.h"
#include "common/diagnostics/WindowsDiagnosticCapture.h"

#include "common/Win32TaskListCore.h"
#include "plugins/shared/spl_vers.h"
#include "registry_names.h"
#include "salmon_registry_mutex_policy.h"
#include "salmoncl.h"

#include <objbase.h>
#include <psapi.h>
#include <shlobj.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <new>
#include <sstream>
#include <string>
#include <vector>

namespace sally::salmon
{
namespace
{
std::atomic<bool> gHandlingException{false};

HANDLE OpenBugReporterRegistryMutex()
{
    SECURITY_ATTRIBUTES secAttr{};
    BYTE secDesc[SECURITY_DESCRIPTOR_MIN_LENGTH]{};
    secAttr.nLength = sizeof(secAttr);
    secAttr.bInheritHandle = FALSE;
    secAttr.lpSecurityDescriptor = &secDesc;
    InitializeSecurityDescriptor(secAttr.lpSecurityDescriptor, SECURITY_DESCRIPTOR_REVISION);
    SetSecurityDescriptorDacl(secAttr.lpSecurityDescriptor, TRUE, nullptr, FALSE);
    // the mutex will be truly global so concurrent startups across sessions serialize UID writes.
    const wchar_t* mutexName = BugReporterRegistryMutexName();
    HANDLE hMutex = CreateMutexW(&secAttr, FALSE, mutexName);
    if (hMutex == nullptr)
        hMutex = OpenMutexW(SYNCHRONIZE, FALSE, mutexName);
    return hMutex;
}

void LoadOrCreateBugReportUID(DWORD64& uid)
{
    HANDLE hMutex = OpenBugReporterRegistryMutex();
    if (hMutex != nullptr)
        WaitForSingleObject(hMutex, INFINITE);

    uid = 0;
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, SAL_REG_KEY_BUG_REPORTER_W, 0, KEY_READ, &hKey) == ERROR_SUCCESS)
    {
        DWORD type = 0;
        DWORD size = sizeof(uid);
        if (RegQueryValueExW(hKey, SAL_REG_VALUE_BUG_REPORTER_UID_W, nullptr, &type,
                             reinterpret_cast<BYTE*>(&uid), &size) != ERROR_SUCCESS ||
            type != REG_QWORD)
        {
            uid = 0;
        }
        RegCloseKey(hKey);
    }

    if (uid == 0)
    {
        GUID guid{};
        if (CoCreateGuid(&guid) == S_OK)
        {
            const auto* dw64 = reinterpret_cast<const DWORD64*>(&guid);
            uid = dw64[0] ^ dw64[1];
            DWORD disp = 0;
            if (RegCreateKeyExW(HKEY_CURRENT_USER, SAL_REG_KEY_BUG_REPORTER_W, 0, nullptr,
                                REG_OPTION_NON_VOLATILE, KEY_READ | KEY_WRITE, nullptr, &hKey, &disp) == ERROR_SUCCESS)
            {
                if (RegSetValueExW(hKey, SAL_REG_VALUE_BUG_REPORTER_UID_W, 0, REG_QWORD,
                                   reinterpret_cast<const BYTE*>(&uid), sizeof(uid)) != ERROR_SUCCESS)
                {
                    uid = 0;
                }
                RegCloseKey(hKey);
            }
        }
    }

    if (hMutex != nullptr)
    {
        ReleaseMutex(hMutex);
        CloseHandle(hMutex);
    }
}

void EnableExceptionsOn64()
{
    using SetPolicyFn = BOOL(WINAPI*)(DWORD);
    using GetPolicyFn = BOOL(WINAPI*)(LPDWORD);
    using IsWow64Fn = BOOL(WINAPI*)(HANDLE, PBOOL);
    constexpr DWORD kProcessCallbackFilterEnabled = 0x1;

    HMODULE kernel32 = GetModuleHandleW(L"kernel32.dll");
    if (kernel32 == nullptr)
        return;
    const auto isWow64 = reinterpret_cast<IsWow64Fn>(GetProcAddress(kernel32, "IsWow64Process"));
    const auto setPolicy = reinterpret_cast<SetPolicyFn>(GetProcAddress(kernel32, "SetProcessUserModeExceptionPolicy"));
    const auto getPolicy = reinterpret_cast<GetPolicyFn>(GetProcAddress(kernel32, "GetProcessUserModeExceptionPolicy"));
    if (isWow64 != nullptr && setPolicy != nullptr && getPolicy != nullptr)
    {
        BOOL wow64 = FALSE;
        if (isWow64(GetCurrentProcess(), &wow64) && wow64)
        {
            DWORD flags = 0;
            if (getPolicy(&flags))
                setPolicy(flags & ~kProcessCallbackFilterEnabled);
        }
    }
}

bool GetCurrentExePath(std::wstring& out)
{
    DWORD capacity = 260;
    while (capacity <= 32768)
    {
        std::vector<wchar_t> buf(capacity, L'\0');
        SetLastError(ERROR_SUCCESS);
        const DWORD len = GetModuleFileNameW(nullptr, buf.data(), capacity);
        if (len == 0)
            return false;
        if (len < capacity - 1 || (len == capacity - 1 && GetLastError() != ERROR_INSUFFICIENT_BUFFER))
        {
            out.assign(buf.data(), len);
            return true;
        }
        capacity *= 2;
    }
    return false;
}

const char* ExceptionName(DWORD code)
{
    switch (code)
    {
    case EXCEPTION_ACCESS_VIOLATION:
        return "Access Violation";
    case EXCEPTION_STACK_OVERFLOW:
        return "Stack Overflow";
    case EXCEPTION_INT_DIVIDE_BY_ZERO:
        return "Integer Divide by Zero";
    case EXCEPTION_ILLEGAL_INSTRUCTION:
        return "Illegal Instruction";
    case EXCEPTION_PRIV_INSTRUCTION:
        return "Privileged Instruction";
    case EXCEPTION_IN_PAGE_ERROR:
        return "In Page Error";
    case SALLY_EXCEPTION_BREAK:
        return "Break";
    default:
        return "Unknown";
    }
}

std::string ModuleLocationForAddress(void* address)
{
    HMODULE mod = nullptr;
    if (address == nullptr ||
        !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(address), &mod) ||
        mod == nullptr)
    {
        return "unknown";
    }
    wchar_t path[MAX_PATH]{};
    const DWORD n = GetModuleFileNameW(mod, path, MAX_PATH);
    const wchar_t* name = path;
    if (n > 0)
    {
        for (DWORD i = n; i > 0; i--)
        {
            if (path[i - 1] == L'\\' || path[i - 1] == L'/')
            {
                name = path + i;
                break;
            }
        }
    }
    char narrow[MAX_PATH]{};
    WideCharToMultiByte(CP_ACP, 0, name, -1, narrow, MAX_PATH, nullptr, nullptr);
    const auto offset = reinterpret_cast<uintptr_t>(address) - reinterpret_cast<uintptr_t>(mod);
    char formatted[MAX_PATH + 32]{};
    std::snprintf(formatted, sizeof(formatted), "%s + 0x%llX", narrow[0] ? narrow : "module",
                  static_cast<unsigned long long>(offset));
    return formatted;
}
} // namespace

Win32SalmonClient& Win32SalmonClient::Instance()
{
    // Native Sally's custom /ENTRY:MyEntryPoint calls SalmonInit() before
    // WinMainCRTStartup() initializes the CRT onexit/atexit table; avoid
    // registering a dynamic atexit destructor here.
    alignas(Win32SalmonClient) static unsigned char storage[sizeof(Win32SalmonClient)];
    static Win32SalmonClient* client = nullptr;
    if (client == nullptr)
        client = new (storage) Win32SalmonClient();
    return *client;
}

Win32SalmonClient::~Win32SalmonClient()
{
    Shutdown();
}

bool Win32SalmonClient::Init(const wchar_t* initialSlgName, bool installExceptionFilter)
{
    diagnostics::InitializeWindowsDiagnostics(installExceptionFilter);
    if (sharedMemory_ != nullptr)
        return true;

    EnableExceptionsOn64();

    std::wstring mappingName;
    DWORD ti = (GetTickCount() >> 3) & 0xFFFu;
    for (;;)
    {
        wchar_t buf[32]{};
        std::swprintf(buf, _countof(buf), L"Salmon%X", ti++);
        mappingName = buf;
        fileMapping_ = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0,
                                          sizeof(CSalmonSharedMemory), mappingName.c_str());
        if (fileMapping_ == nullptr || GetLastError() != ERROR_ALREADY_EXISTS)
            break;
        CloseHandle(fileMapping_);
        fileMapping_ = nullptr;
    }
    if (fileMapping_ == nullptr)
        return false;

    sharedMemory_ = static_cast<CSalmonSharedMemory*>(MapViewOfFile(fileMapping_, FILE_MAP_WRITE, 0, 0, 0));
    if (sharedMemory_ == nullptr)
    {
        CloseHandle(fileMapping_);
        fileMapping_ = nullptr;
        return false;
    }

    ZeroMemory(sharedMemory_, sizeof(CSalmonSharedMemory));

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.lpSecurityDescriptor = nullptr;
    sa.bInheritHandle = TRUE;

    sharedMemory_->Version = SALMON_SHARED_MEMORY_VERSION;
    sharedMemory_->ProcessId = GetCurrentProcessId();
    sharedMemory_->Process =
        OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, TRUE, sharedMemory_->ProcessId);
    sharedMemory_->Fire = CreateEventW(&sa, TRUE, FALSE, nullptr);
    sharedMemory_->Done = CreateEventW(&sa, TRUE, FALSE, nullptr);
    sharedMemory_->SetLanguage = CreateEventW(&sa, TRUE, FALSE, nullptr);
    sharedMemory_->CheckBugs = CreateEventW(&sa, TRUE, FALSE, nullptr);

    if (SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, sharedMemory_->BugPath) == S_OK)
    {
        const int len = lstrlenW(sharedMemory_->BugPath);
        if (len > 0 && sharedMemory_->BugPath[len - 1] == L'\\')
            sharedMemory_->BugPath[len - 1] = L'\0';
        wcscat_s(sharedMemory_->BugPath, L"\\Open Salamander");
    }
    const auto explicitLength = GetEnvironmentVariableW(L"SALLY_DIAGNOSTIC_DIRECTORY", nullptr, 0);
    if (explicitLength > 0 && explicitLength <= sizeof(sharedMemory_->BugPath) / sizeof(wchar_t))
    {
        std::wstring explicitDirectory(explicitLength, L'\0');
        const auto copied = GetEnvironmentVariableW(L"SALLY_DIAGNOSTIC_DIRECTORY", explicitDirectory.data(), explicitLength);
        if (copied > 0 && copied < explicitDirectory.size())
            wcscpy_s(sharedMemory_->BugPath, explicitDirectory.c_str());
    }

    wcscpy_s(sharedMemory_->BugName, L"AS" VERSINFO_SAL_SHORT_VERSION);

    if (sharedMemory_->Process == nullptr || sharedMemory_->Fire == nullptr || sharedMemory_->Done == nullptr ||
        sharedMemory_->SetLanguage == nullptr || sharedMemory_->CheckBugs == nullptr || sharedMemory_->BugPath[0] == L'\0')
    {
        Shutdown();
        return false;
    }

    LoadOrCreateBugReportUID(sharedMemory_->UID);

    // Start utils\salmon.exe beside this executable with our directory on PATH.
    std::wstring exePath;
    if (GetCurrentExePath(exePath))
    {
        const size_t slash = exePath.find_last_of(L'\\');
        if (slash != std::wstring::npos)
        {
            const std::wstring exeDir(exePath, 0, slash + 1);
            const std::wstring salmonExe = exeDir + L"utils\\salmon.exe";
            const std::wstring slg = initialSlgName != nullptr ? initialSlgName : L"";
            std::wstring cmd = L"\"" + salmonExe + L"\" \"" + mappingName + L"\" \"" + slg + L"\"";

            std::wstring oldPath;
            const DWORD pathLen = GetEnvironmentVariableW(L"PATH", nullptr, 0);
            const bool hadPath = pathLen > 0;
            if (hadPath)
            {
                std::vector<wchar_t> tmp(pathLen, L'\0');
                const DWORD got = GetEnvironmentVariableW(L"PATH", tmp.data(), pathLen);
                if (got > 0 && got < pathLen)
                    oldPath.assign(tmp.data(), got);
            }
            bool extendedPath = false;
            if (!oldPath.empty())
            {
                const std::wstring nextPath = oldPath + L";" + exeDir;
                extendedPath = SetEnvironmentVariableW(L"PATH", nextPath.c_str()) != FALSE;
            }

            STARTUPINFOW si{};
            si.cb = sizeof(si);
            si.wShowWindow = SW_SHOWNORMAL;
            PROCESS_INFORMATION pi{};
            std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
            cmdBuf.push_back(L'\0');
            if (CreateProcessW(nullptr, cmdBuf.data(), nullptr, nullptr, TRUE,
                               CREATE_DEFAULT_ERROR_MODE | HIGH_PRIORITY_CLASS, nullptr,
                               exeDir.c_str(), &si, &pi))
            {
                salmonProcess_ = pi.hProcess;
                salmonPid_ = pi.dwProcessId;
                CloseHandle(pi.hThread);
                AllowSetForegroundWindow(salmonPid_);
            }

            if (extendedPath)
                SetEnvironmentVariableW(L"PATH", hadPath ? oldPath.c_str() : nullptr);
        }
    }

    if (installExceptionFilter)
    {
        previousFilter_ = SetUnhandledExceptionFilter(TopLevelExceptionFilter);
        filterInstalled_ = true;
    }
    return true;
}

void Win32SalmonClient::Shutdown()
{
    if (filterInstalled_)
    {
        SetUnhandledExceptionFilter(previousFilter_);
        previousFilter_ = nullptr;
        filterInstalled_ = false;
    }
    if (salmonProcess_ != nullptr)
    {
        CloseHandle(salmonProcess_);
        salmonProcess_ = nullptr;
    }
    salmonPid_ = 0;
    if (sharedMemory_ != nullptr)
    {
        if (sharedMemory_->Fire != nullptr)
            CloseHandle(sharedMemory_->Fire);
        if (sharedMemory_->Done != nullptr)
            CloseHandle(sharedMemory_->Done);
        if (sharedMemory_->SetLanguage != nullptr)
            CloseHandle(sharedMemory_->SetLanguage);
        if (sharedMemory_->CheckBugs != nullptr)
            CloseHandle(sharedMemory_->CheckBugs);
        if (sharedMemory_->Process != nullptr)
            CloseHandle(sharedMemory_->Process);
        UnmapViewOfFile(sharedMemory_);
        sharedMemory_ = nullptr;
    }
    if (fileMapping_ != nullptr)
    {
        CloseHandle(fileMapping_);
        fileMapping_ = nullptr;
    }
}

bool Win32SalmonClient::IsSalmonRunning() const
{
    return salmonProcess_ != nullptr && WaitForSingleObject(salmonProcess_, 0) == WAIT_TIMEOUT;
}

void Win32SalmonClient::ReportMissingOnce(const std::wstring& title, const std::wstring& text)
{
    if (missingReported_ || text.empty())
        return;
    missingReported_ = true;
#ifndef _DEBUG
    MessageBoxW(nullptr, text.c_str(), title.c_str(), MB_OK | MB_ICONERROR);
#else
    (void)title;
#endif
}

void Win32SalmonClient::SetLanguage(const std::wstring& slgName, const std::wstring& missingTitle,
                                    const std::wstring& missingText)
{
    if (sharedMemory_ == nullptr)
        return;
    if (salmonProcess_ == nullptr)
    {
        ReportMissingOnce(missingTitle, missingText);
        return;
    }
    ResetEvent(sharedMemory_->Done);
    wcsncpy_s(sharedMemory_->LanguageTag, slgName.c_str(), _TRUNCATE);
    SetEvent(sharedMemory_->SetLanguage);
    HANDLE arr[2] = {salmonProcess_, sharedMemory_->Done};
    const DWORD waitRet = WaitForMultipleObjects(2, arr, FALSE, INFINITE);
    if (waitRet != WAIT_OBJECT_0 + 1)
        ReportMissingOnce(missingTitle, missingText);
    ResetEvent(sharedMemory_->Done);
}

void Win32SalmonClient::CheckBugs(const std::wstring& missingTitle, const std::wstring& missingText)
{
    if (sharedMemory_ == nullptr)
        return;
    if (salmonProcess_ == nullptr)
    {
        ReportMissingOnce(missingTitle, missingText);
        return;
    }
    ResetEvent(sharedMemory_->Done);
    SetEvent(sharedMemory_->CheckBugs);
    HANDLE arr[2] = {salmonProcess_, sharedMemory_->Done};
    const DWORD waitRet = WaitForMultipleObjects(2, arr, FALSE, INFINITE);
    if (waitRet != WAIT_OBJECT_0 + 1)
        ReportMissingOnce(missingTitle, missingText);
    ResetEvent(sharedMemory_->Done);
}

std::wstring Win32SalmonClient::FireAndWait(const EXCEPTION_POINTERS* exceptionInfo)
{
    if (sharedMemory_ == nullptr || salmonProcess_ == nullptr || exceptionInfo == nullptr ||
        exceptionInfo->ExceptionRecord == nullptr || exceptionInfo->ContextRecord == nullptr)
    {
        return {};
    }

    sharedMemory_->ThreadId = GetCurrentThreadId();
    sharedMemory_->ExceptionRecord = *exceptionInfo->ExceptionRecord;
    sharedMemory_->ContextRecord = *exceptionInfo->ContextRecord;
    ResetEvent(sharedMemory_->Done);
    SetEvent(sharedMemory_->Fire);

    HANDLE arr[2] = {salmonProcess_, sharedMemory_->Done};
    const DWORD waitRet = WaitForMultipleObjects(2, arr, FALSE, INFINITE);
    ResetEvent(sharedMemory_->Done);
    if (waitRet != WAIT_OBJECT_0 + 1 || sharedMemory_->BaseName[0] == L'\0')
        return {};

    std::wstring path = sharedMemory_->BugPath;
    if (!path.empty() && path.back() != L'\\')
        path.push_back(L'\\');
    path += sharedMemory_->BaseName;
    path += L".TXT";
    return path;
}

void Win32SalmonClient::OfferReports()
{
    if (sharedMemory_ && IsSalmonRunning()) SetEvent(sharedMemory_->CheckBugs);
}

std::wstring Win32SalmonClient::ReportDirectory() const
{
    return sharedMemory_ ? std::wstring(sharedMemory_->BugPath) : std::wstring();
}

bool Win32SalmonClient::WriteTextReport(const std::wstring& path, const EXCEPTION_POINTERS* exceptionInfo)
{
    if (path.empty() || exceptionInfo == nullptr || exceptionInfo->ExceptionRecord == nullptr)
        return false;

    const size_t slash = path.find_last_of(L'\\');
    if (slash != std::wstring::npos)
        CreateDirectoryW(path.substr(0, slash).c_str(), nullptr);

    SYSTEMTIME lt{};
    GetLocalTime(&lt);

    const EXCEPTION_RECORD* rec = exceptionInfo->ExceptionRecord;
    const CONTEXT* ctx = exceptionInfo->ContextRecord;
    const std::string origin = ModuleLocationForAddress(rec->ExceptionAddress);

    std::ostringstream out;
    out << "Sally Bug Report File\r\n";
    out << "Sally " << VERSINFO_SALAMANDER_VERSION << "\r\n";
    out << "\r\n";
    if (rec->ExceptionCode == SALLY_EXCEPTION_BREAK)
        out << "Break was used.\r\n\r\n";

    char line[512]{};
    out << "Information About Exception:\r\n";
    std::snprintf(line, sizeof(line), "  Exception: 0x%08lX (%s)\r\n",
                  static_cast<unsigned long>(rec->ExceptionCode), ExceptionName(rec->ExceptionCode));
    out << line;
    std::snprintf(line, sizeof(line), "  Exception origin: thread ID = 0x%lX, time = %02u:%02u:%02u - %02u.%02u.%04u\r\n",
                  static_cast<unsigned long>(GetCurrentThreadId()), lt.wHour, lt.wMinute, lt.wSecond,
                  lt.wDay, lt.wMonth, lt.wYear);
    out << line;
    std::snprintf(line, sizeof(line), "  Exception origin: %s\r\n", origin.c_str());
    out << line;
    std::snprintf(line, sizeof(line), "  Address: 0x%llX (%s)\r\n\r\n",
                  static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(rec->ExceptionAddress)), origin.c_str());
    out << line;

    SYSTEM_INFO si{};
    GetNativeSystemInfo(&si);
    const char* arch = "unknown";
    if (si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_AMD64)
        arch = "x64 (AMD64)";
    else if (si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_ARM64)
        arch = "ARM64";
    else if (si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_INTEL)
        arch = "x86";
    out << "System Version:\r\n";
    const auto realVersion = diagnostics::RealWindowsVersion();
    out << "  SalGetVersionEx Version " << (realVersion.rfind("Windows ", 0) == 0 ? realVersion.substr(8) : realVersion) << "\r\n";
    out << "  GetNativeSystemInfo architecture " << arch << "\r\n\r\n";

    out << "Call Stacks:\r\n";
    std::snprintf(line, sizeof(line), "  Thread with Exception (ID: 0x%lX):\r\n",
                  static_cast<unsigned long>(GetCurrentThreadId()));
    out << line;
    out << "  ----\r\n\r\n";

    if (ctx != nullptr)
    {
        out << "Registers:\r\n";
#ifdef _M_AMD64
        std::snprintf(line, sizeof(line),
                      "  RAX=0x%016llX RBX=0x%016llX RCX=0x%016llX RDX=0x%016llX\r\n"
                      "  RSI=0x%016llX RDI=0x%016llX RBP=0x%016llX RSP=0x%016llX\r\n"
                      "  RIP=0x%016llX EFlags=0x%08lX\r\n\r\n",
                      static_cast<unsigned long long>(ctx->Rax), static_cast<unsigned long long>(ctx->Rbx),
                      static_cast<unsigned long long>(ctx->Rcx), static_cast<unsigned long long>(ctx->Rdx),
                      static_cast<unsigned long long>(ctx->Rsi), static_cast<unsigned long long>(ctx->Rdi),
                      static_cast<unsigned long long>(ctx->Rbp), static_cast<unsigned long long>(ctx->Rsp),
                      static_cast<unsigned long long>(ctx->Rip), static_cast<unsigned long>(ctx->EFlags));
        out << line;
#else
        out << "  (non-x64 context)\r\n\r\n";
#endif
    }

    out << "Stack Back Trace:\r\n  Fault-context frames are captured out of process in the PUBLIC diagnostic report.\r\n\r\n";

    out << "Drives:\r\n";
    const DWORD drives = GetLogicalDrives();
    for (int d = 0; d < 26; d++)
    {
        if ((drives & (1u << d)) != 0)
        {
            std::snprintf(line, sizeof(line), "  %c:\\\r\n", static_cast<char>('A' + d));
            out << line;
        }
    }

    const std::string body = out.str();
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    DWORD written = 0;
    const BOOL ok = WriteFile(file, body.data(), static_cast<DWORD>(body.size()), &written, nullptr);
    CloseHandle(file);
    return ok != FALSE && written == body.size();
}

LONG WINAPI Win32SalmonClient::TopLevelExceptionFilter(EXCEPTION_POINTERS* exceptionInfo)
{
#ifdef _DEBUG
    if (IsDebuggerPresent())
        return EXCEPTION_CONTINUE_SEARCH;
#endif
    bool expected = false;
    if (!gHandlingException.compare_exchange_strong(expected, true))
    {
        Sleep(15000);
        return EXCEPTION_EXECUTE_HANDLER;
    }

    Win32SalmonClient& client = Instance();
    const std::wstring reportPath = client.FireAndWait(exceptionInfo);
    if (!reportPath.empty())
        WriteTextReport(reportPath, exceptionInfo);

    const DWORD code = (exceptionInfo != nullptr && exceptionInfo->ExceptionRecord != nullptr)
                           ? exceptionInfo->ExceptionRecord->ExceptionCode
                           : 1u;
    TerminateProcess(GetCurrentProcess(), code);
    return EXCEPTION_EXECUTE_HANDLER;
}
} // namespace sally::salmon
