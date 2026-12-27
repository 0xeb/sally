// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "Frontend.h"
#include <atomic>
#include <deque>
#include <future>
#include <mutex>
#include <type_traits>
#include <algorithm>

namespace winscp::sdk {
// A hidden SDK window dispatches copied questions on the host's UI thread. The
// worker receives a promise immediately and continues servicing its SSH loop.
class UiDispatcher
{
public:
    UiDispatcher(HINSTANCE module, HWND parent) : module_(module), rejected_(std::make_exception_ptr(OperationCancelled()))
    {
        WNDCLASSW type{}; type.lpfnWndProc = Procedure; type.hInstance = module_;
        type.lpszClassName = ClassName;
        if (!RegisterClassW(&type)) throw std::runtime_error("Registering WinSCP UI dispatch failed");
        registered_ = true;
        window_ = CreateWindowExW(0, ClassName, L"", WS_CHILD, 0, 0, 0, 0, parent, nullptr, module_, this);
        if (!window_) { UnregisterClassW(ClassName, module_); registered_ = false; throw std::runtime_error("Creating WinSCP UI dispatch failed"); }
    }
    ~UiDispatcher()
    {
        Stop(); if (window_) DestroyWindow(window_);
        if (registered_) UnregisterClassW(ClassName, module_);
    }
    UiDispatcher(const UiDispatcher&) = delete;
    UiDispatcher& operator=(const UiDispatcher&) = delete;
    template<class Function> auto Async(Function function) -> std::future<std::invoke_result_t<Function>>
    {
        using Result = std::invoke_result_t<Function>;
        auto request = std::make_shared<Request<Function, Result>>(std::move(function));
        auto future = request->promise.get_future();
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (stopped_) { request->Reject(rejected_); return future; }
            pending_.push_back(request); all_.push_back(request);
        }
        if (!PostMessageW(window_, MessageDispatch, 0, 0)) request->Reject(rejected_);
        return future;
    }
    void Stop() noexcept
    {
        std::vector<std::shared_ptr<RequestBase>> requests;
        { std::lock_guard<std::mutex> lock(mutex_); stopped_ = true; requests.swap(all_); pending_.clear(); }
        for (const auto& request : requests) request->Reject(rejected_);
    }
private:
    struct RequestBase
    {
        virtual ~RequestBase() = default;
        virtual void Run() noexcept = 0;
        virtual void Reject(std::exception_ptr) noexcept = 0;
    };
    template<class Function, class Result> struct Request final : RequestBase
    {
        Function function;
        std::promise<Result> promise;
        std::atomic<bool> done{false};
        explicit Request(Function value) : function(std::move(value)) {}
        void Run() noexcept override
        {
            if (done.load()) return;
            try {
                if constexpr (std::is_void_v<Result>) { function(); if (!done.exchange(true)) promise.set_value(); }
                else { auto value = function(); if (!done.exchange(true)) promise.set_value(std::move(value)); }
            } catch (...) { Reject(std::current_exception()); }
        }
        void Reject(std::exception_ptr error) noexcept override
        { if (!done.exchange(true)) { try { promise.set_exception(error); } catch (...) {} } }
    };
    void Pump() noexcept
    {
        for (;;) {
            std::shared_ptr<RequestBase> request;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (pending_.empty() || stopped_) return;
                request = std::move(pending_.front()); pending_.pop_front();
            }
            request->Run();
            std::lock_guard<std::mutex> lock(mutex_);
            const auto found = std::find(all_.begin(), all_.end(), request);
            if (found != all_.end()) all_.erase(found);
        }
    }
    static LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM wp, LPARAM lp)
    {
        auto* self = reinterpret_cast<UiDispatcher*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (message == WM_NCCREATE) {
            self = static_cast<UiDispatcher*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        if (self && message == MessageDispatch) { self->Pump(); return 0; }
        if (self && message == WM_NCDESTROY) { self->Stop(); self->window_ = nullptr; SetWindowLongPtrW(window, GWLP_USERDATA, 0); }
        return DefWindowProcW(window, message, wp, lp);
    }
    static constexpr UINT MessageDispatch = WM_APP + 0x173;
    static constexpr const wchar_t* ClassName = L"SallyWinScpUiDispatch";
    HINSTANCE module_;
    std::atomic<HWND> window_{nullptr};
    std::exception_ptr rejected_;
    bool registered_ = false, stopped_ = false;
    std::mutex mutex_;
    std::deque<std::shared_ptr<RequestBase>> pending_;
    std::vector<std::shared_ptr<RequestBase>> all_;
};
}
