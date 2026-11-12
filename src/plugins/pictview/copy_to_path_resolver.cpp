// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "copy_to_path_resolver.h"
#include <atomic>
#include <cstdint>
#include <map>
#include <limits>
#include <memory>
#include <mutex>
#include <utility>

namespace pictview
{
namespace
{
constexpr wchar_t ClassName[] = L"Sally.PictView.CopyToPathResolver.V1";
constexpr UINT ResolveMessage = WM_APP + 1;
struct Request
{
    std::wstring Path, Source;
    int Error = 0;
    bool Resolved = false;
    std::uintptr_t Service = 0;
    std::atomic<bool> Canceled{false};
    HANDLE Done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    ~Request() { if (Done) CloseHandle(Done); }
};
std::mutex Mutex;
std::map<std::uintptr_t, std::shared_ptr<Request>> Pending;
std::shared_ptr<const CopyToPathResolver> Resolver;
HWND Window = nullptr;
HINSTANCE Module = nullptr;
DWORD Thread = 0;
std::uintptr_t NextRequest = 1, Generation = 0;

LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM low, LPARAM high)
{
    if (message != ResolveMessage) return DefWindowProcW(window, message, low, high);
    std::shared_ptr<Request> request;
    std::shared_ptr<const CopyToPathResolver> resolver;
    {
        std::lock_guard<std::mutex> lock(Mutex);
        const auto found = Pending.find(low);
        if (window != Window || found == Pending.end()) return 0;
        request = std::move(found->second); Pending.erase(found);
        resolver = Resolver;
    }
    try
    {
        if (!request->Canceled && resolver)
            request->Resolved = (*resolver)(request->Path, request->Error, request->Source);
    }
    catch (...) { request->Resolved = false; }
    {
        std::lock_guard<std::mutex> lock(Mutex);
        if (!Window || request->Service != Generation) request->Canceled = true;
    }
    SetEvent(request->Done);
    return 0;
}
}

bool InitializeCopyToPathResolver(HINSTANCE module, CopyToPathResolver resolver)
{
    if (!resolver) return false;
    auto replacement = std::make_shared<const CopyToPathResolver>(std::move(resolver));
    std::lock_guard<std::mutex> lock(Mutex);
    if (Window) return Thread == GetCurrentThreadId();
    if (Generation == (std::numeric_limits<std::uintptr_t>::max)()) return false;
    WNDCLASSW type{};
    type.hInstance = module; type.lpfnWndProc = Procedure; type.lpszClassName = ClassName;
    if (!RegisterClassW(&type)) return false;
    // Creation pumps only standard setup messages; Procedure never enters Mutex
    // for them. This never-visible owner is closed after all viewer workers drain.
    Window = CreateWindowExW(0, ClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, module, nullptr);
    if (!Window) { UnregisterClassW(ClassName, module); return false; }
    Module = module; Thread = GetCurrentThreadId(); Resolver = std::move(replacement); ++Generation;
    return true;
}

void ReleaseCopyToPathResolver()
{
    HWND window;
    HINSTANCE module;
    std::map<std::uintptr_t, std::shared_ptr<Request>> canceled;
    std::shared_ptr<const CopyToPathResolver> retired;
    {
        std::lock_guard<std::mutex> lock(Mutex);
        if (!Window || Thread != GetCurrentThreadId()) return;
        window = Window; module = Module;
        Window = nullptr; Thread = 0; Module = nullptr;
        canceled.swap(Pending); retired = std::move(Resolver);
    }
    for (const auto& pair : canceled) { pair.second->Canceled = true; SetEvent(pair.second->Done); }
    DestroyWindow(window);
    UnregisterClassW(ClassName, module);
}

bool ResolveCopyToDirectory(std::wstring& path, int& error, const std::wstring& sourceDirectory, DWORD timeout)
{
    auto request = std::make_shared<Request>();
    if (!request->Done) return false;
    request->Path = path; request->Source = sourceDirectory;
    std::shared_ptr<const CopyToPathResolver> direct;
    std::uintptr_t ticket = 0;
    {
        std::lock_guard<std::mutex> lock(Mutex);
        if (!Window || !Resolver || !NextRequest) return false;
        request->Service = Generation;
        if (GetCurrentThreadId() == Thread) direct = Resolver;
        else
        {
            ticket = NextRequest++;
            Pending.emplace(ticket, request);
            if (!PostMessageW(Window, ResolveMessage, ticket, 0)) { Pending.erase(ticket); return false; }
        }
    }
    if (direct) request->Resolved = (*direct)(request->Path, request->Error, request->Source);
    else if (WaitForSingleObject(request->Done, timeout) != WAIT_OBJECT_0)
    {
        request->Canceled = true;
        std::lock_guard<std::mutex> lock(Mutex);
        Pending.erase(ticket);
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(Mutex);
        if (!Window || request->Service != Generation) return false;
    }
    error = request->Error;
    if (!request->Resolved || request->Canceled) return false;
    path = std::move(request->Path);
    return true;
}
}
