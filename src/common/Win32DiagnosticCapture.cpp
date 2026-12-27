// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "common/diagnostics/WindowsDiagnosticCapture.h"
#include "common/Win32TextCodec.h"
#include <tlhelp32.h>
#include <dbghelp.h>
#include <algorithm>
#include <cstring>
#include <iomanip>
#include <new>
#include <sstream>

namespace sally::diagnostics
{
namespace
{
std::wstring MappingName(DWORD pid) { return L"Local\\Sally.DiagnosticContext.V1." + std::to_wstring(pid); }
std::string Hex(std::uint64_t value) { std::ostringstream out; out << "0x" << std::hex << std::uppercase << value; return out.str(); }
std::string Utf8(const std::wstring& value)
{
    std::string out;
    Win32EncodeText(CP_UTF8, value, out);
    return out;
}
template<class T> bool Read(HANDLE process, std::uint64_t address, T& value)
{
    SIZE_T read = 0;
    return ReadProcessMemory(process, reinterpret_cast<const void*>(static_cast<std::uintptr_t>(address)),
                             &value, sizeof(value), &read) && read == sizeof(value);
}
struct Image { std::uint64_t base, size; std::string name, symbols; std::wstring path; };
std::string SymbolIdentity(HANDLE process, const MODULEENTRY32W& module)
{
    const auto base = reinterpret_cast<std::uintptr_t>(module.modBaseAddr);
    IMAGE_DOS_HEADER dos{}; IMAGE_NT_HEADERS nt{};
    if (!Read(process, base, dos) || dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < 0 ||
        static_cast<DWORD>(dos.e_lfanew) > module.modBaseSize || !Read(process, base + dos.e_lfanew, nt) ||
        nt.Signature != IMAGE_NT_SIGNATURE) return "unavailable (PE header unreadable)";
    const auto debug = nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG];
    if (debug.VirtualAddress < module.modBaseSize && debug.Size <= module.modBaseSize - debug.VirtualAddress)
        for (unsigned index = 0; index < debug.Size / sizeof(IMAGE_DEBUG_DIRECTORY) && index < 128; ++index) {
            IMAGE_DEBUG_DIRECTORY entry{};
            if (!Read(process, base + debug.VirtualAddress + index * sizeof(entry), entry)) break;
            struct CodeView { DWORD signature; GUID guid; DWORD age; } record{};
            if (entry.Type != IMAGE_DEBUG_TYPE_CODEVIEW || entry.AddressOfRawData >= module.modBaseSize ||
                sizeof(record) > module.modBaseSize - entry.AddressOfRawData || !Read(process, base + entry.AddressOfRawData, record) ||
                record.signature != 0x53445352) continue;
            std::ostringstream out;
            out << "PDB-" << std::hex << std::uppercase << std::setfill('0') << std::setw(8) << record.guid.Data1
                << std::setw(4) << record.guid.Data2 << std::setw(4) << record.guid.Data3;
            for (auto byte : record.guid.Data4) out << std::setw(2) << static_cast<unsigned>(byte);
            out << '-' << record.age;
            return out.str();
        }
    return "PE-" + Hex(nt.FileHeader.TimeDateStamp) + "-" + Hex(module.modBaseSize);
}
std::string Version(const std::wstring& file)
{
    DWORD ignored = 0;
    const DWORD size = GetFileVersionInfoSizeW(file.c_str(), &ignored);
    if (!size || size > 1024 * 1024) return "unavailable (binary version unreadable)";
    std::vector<char> data(size);
    if (!GetFileVersionInfoW(file.c_str(), 0, size, data.data())) return "unavailable (binary version unreadable)";
    VS_FIXEDFILEINFO* version = nullptr; UINT length = 0;
    if (!VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&version), &length) || length < sizeof(*version))
        return "unavailable (binary version missing)";
    return "Sally " + std::to_string(HIWORD(version->dwProductVersionMS)) + '.' + std::to_string(LOWORD(version->dwProductVersionMS)) +
           '.' + std::to_string(HIWORD(version->dwProductVersionLS)) + '.' + std::to_string(LOWORD(version->dwProductVersionLS));
}
}
void InitializeWindowsDiagnostics(bool qtFrontend)
{
    static bool initialized = false;
    if (initialized) return;
    const auto mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0,
                                            sizeof(RuntimeContext), MappingName(GetCurrentProcessId()).c_str());
    if (!mapping) return;
    if (GetLastError()==ERROR_ALREADY_EXISTS) { CloseHandle(mapping); return; }
    auto* context = static_cast<RuntimeContext*>(MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(RuntimeContext)));
    if (!context) { CloseHandle(mapping); return; }
    new (context) RuntimeContext();
    const auto build = BuildIdentity();
    strncpy_s(context->build, build.c_str(), _TRUNCATE);
    strcpy_s(context->frontend, qtFrontend ? "Qt" : "native");
    activeHistory.store(&context->history, std::memory_order_release);
    initialized = true;
}
std::string RealWindowsVersion()
{
    using GetVersion = LONG (WINAPI*)(OSVERSIONINFOW*);
    const auto function = reinterpret_cast<GetVersion>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
    OSVERSIONINFOW version{}; version.dwOSVersionInfoSize = sizeof(version);
    if (!function || function(&version) != 0) return "unavailable (RtlGetVersion failed)";
    return "Windows " + std::to_string(version.dwMajorVersion) + '.' + std::to_string(version.dwMinorVersion) +
           " (Build " + std::to_string(version.dwBuildNumber) + ')';
}
Report CaptureWindowsReport(HANDLE process, DWORD processId, DWORD threadId,
                            const EXCEPTION_RECORD& exception, const CONTEXT& originalContext)
{
    Report report; report.id = NewReportId(); report.created = UtcNow(); report.os = RealWindowsVersion();
    report.exception = Hex(exception.ExceptionCode);
    report.faultAddress = Hex(reinterpret_cast<std::uintptr_t>(exception.ExceptionAddress));
    if ((exception.ExceptionCode == EXCEPTION_ACCESS_VIOLATION || exception.ExceptionCode == EXCEPTION_IN_PAGE_ERROR) && exception.NumberParameters > 1)
    {
        report.access = exception.ExceptionInformation[0] == 0 ? "read" : exception.ExceptionInformation[0] == 1 ? "write" : "execute";
        report.faultAddress = Hex(exception.ExceptionInformation[1]);
    }
    const auto mapping = OpenFileMappingW(FILE_MAP_READ, FALSE, MappingName(processId).c_str());
    if (mapping) {
        auto* metadata = static_cast<const RuntimeContext*>(MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, sizeof(RuntimeContext)));
        if (metadata && metadata->schema == ReportSchema) {
            report.build.assign(metadata->build, strnlen(metadata->build, sizeof(metadata->build)));
            report.frontend.assign(metadata->frontend, strnlen(metadata->frontend, sizeof(metadata->frontend)));
            report.actions = RecentActions(metadata->history);
        }
        if (metadata) UnmapViewOfFile(metadata);
        CloseHandle(mapping);
    }
    std::vector<Image> images;
    const auto snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, processId);
    if (snapshot != INVALID_HANDLE_VALUE) {
        MODULEENTRY32W module{}; module.dwSize = sizeof(module);
        if (Module32FirstW(snapshot, &module)) do {
            Image image{reinterpret_cast<std::uintptr_t>(module.modBaseAddr), module.modBaseSize,
                         ModuleBasename(Utf8(module.szModule)), SymbolIdentity(process, module), module.szExePath};
            if (images.empty()) report.version = Version(image.path);
            report.modules.push_back({image.name, image.symbols}); images.push_back(std::move(image));
        } while (images.size() < 256 && Module32NextW(snapshot, &module));
        CloseHandle(snapshot);
    }
    auto frameFor = [&](std::uint64_t address) {
        Frame frame{"unavailable", Hex(address), "unavailable (module not found)"};
        for (const auto& image : images) if (address >= image.base && address - image.base < image.size) {
            frame = {image.name, Hex(address - image.base), image.symbols}; break;
        }
        return frame;
    };
    auto fault = frameFor(reinterpret_cast<std::uintptr_t>(exception.ExceptionAddress));
    report.faultModule = fault.module; report.faultOffset = fault.offset;
    if (report.frontend.empty()) report.frontend = !images.empty() && images[0].name == "sally-qt.exe" ? "Qt" : "native";
    report.frames.push_back(fault);
    HMODULE dbg = LoadLibraryExW(L"dbghelp.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (dbg) {
        auto init = reinterpret_cast<decltype(&SymInitialize)>(GetProcAddress(dbg, "SymInitialize"));
        auto cleanup = reinterpret_cast<decltype(&SymCleanup)>(GetProcAddress(dbg, "SymCleanup"));
        auto walk = reinterpret_cast<decltype(&StackWalk64)>(GetProcAddress(dbg, "StackWalk64"));
        auto table = reinterpret_cast<PFUNCTION_TABLE_ACCESS_ROUTINE64>(GetProcAddress(dbg, "SymFunctionTableAccess64"));
        auto module = reinterpret_cast<PGET_MODULE_BASE_ROUTINE64>(GetProcAddress(dbg, "SymGetModuleBase64"));
        auto options = reinterpret_cast<decltype(&SymSetOptions)>(GetProcAddress(dbg, "SymSetOptions"));
        if (options) options(SYMOPT_DEFERRED_LOADS | SYMOPT_FAIL_CRITICAL_ERRORS | SYMOPT_NO_PROMPTS | SYMOPT_IGNORE_NT_SYMPATH);
        if (init && cleanup && walk && table && module && init(process, "", TRUE)) {
            HANDLE thread = OpenThread(THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, threadId);
            CONTEXT context = originalContext; STACKFRAME64 frame{}; DWORD machine = 0;
#if defined(_M_AMD64) || defined(__x86_64__)
            machine = IMAGE_FILE_MACHINE_AMD64; report.architecture = "x64";
            frame.AddrPC.Offset = context.Rip; frame.AddrStack.Offset = context.Rsp; frame.AddrFrame.Offset = context.Rbp;
#elif defined(_M_ARM64) || defined(__aarch64__)
            machine = IMAGE_FILE_MACHINE_ARM64; report.architecture = "arm64";
            frame.AddrPC.Offset = context.Pc; frame.AddrStack.Offset = context.Sp; frame.AddrFrame.Offset = context.Fp;
#else
            machine = IMAGE_FILE_MACHINE_I386; report.architecture = "x86";
            frame.AddrPC.Offset = context.Eip; frame.AddrStack.Offset = context.Esp; frame.AddrFrame.Offset = context.Ebp;
#endif
            frame.AddrPC.Mode = frame.AddrStack.Mode = frame.AddrFrame.Mode = AddrModeFlat;
            std::uint64_t previous = 0;
            for (unsigned depth = 0; thread && depth < 63 && walk(machine, process, thread, &frame, &context, nullptr, table, module, nullptr); ++depth) {
                if (!frame.AddrPC.Offset || frame.AddrPC.Offset == previous) break;
                previous = frame.AddrPC.Offset;
                if (frame.AddrPC.Offset != reinterpret_cast<std::uintptr_t>(exception.ExceptionAddress)) report.frames.push_back(frameFor(frame.AddrPC.Offset));
            }
            if (thread) CloseHandle(thread);
            cleanup(process);
        }
        FreeLibrary(dbg);
    }
    report.stackStatus = report.frames.size() > 1 ? "captured" : "partial";
    report.stackReason = report.frames.size() > 1 ? "faulting thread exception context" : "fault instruction captured; stack unwind unavailable";
    if (report.architecture.empty()) {
#if defined(_M_ARM64) || defined(__aarch64__)
        report.architecture = "arm64";
#elif defined(_WIN64)
        report.architecture = "x64";
#else
        report.architecture = "x86";
#endif
    }
    return report;
}
Report CaptureWindowsManualReport()
{
    CONTEXT context{}; RtlCaptureContext(&context);
    EXCEPTION_RECORD exception{};
#if defined(_M_AMD64) || defined(__x86_64__)
    exception.ExceptionAddress = reinterpret_cast<void*>(context.Rip);
#elif defined(_M_ARM64) || defined(__aarch64__)
    exception.ExceptionAddress = reinterpret_cast<void*>(context.Pc);
#else
    exception.ExceptionAddress = reinterpret_cast<void*>(context.Eip);
#endif
    auto report = CaptureWindowsReport(GetCurrentProcess(),GetCurrentProcessId(),GetCurrentThreadId(),exception,context);
    report.kind="manual"; report.exception="none (manual report)";
    report.dumpStatus="not-requested"; report.dumpReason="live manual report";
    report.stackReason="live manual report context";
    return report;
}
}
