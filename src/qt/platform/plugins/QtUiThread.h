// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QCoreApplication>
#include <QMetaObject>
#include <QThread>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>

#ifdef _WIN32
#include <windows.h>
#endif

#ifndef _WIN32
namespace sally::qt::pluginwindows
{
void OwnRunOnUiThread(void (*fn)(void*), void* arg);
}
#endif
namespace sally::qt
{
template <class F>
auto OnUiThread(F&& ask) -> decltype(ask())
{
    QCoreApplication* app = QCoreApplication::instance();
    if (app == nullptr || QThread::currentThread() == app->thread())
        return ask();
    decltype(ask()) answer{};
#ifdef _WIN32
    HANDLE done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (done != nullptr)
    {
        QMetaObject::invokeMethod(app, [&answer, &ask, done] {
            answer = ask();
            SetEvent(done);
        }, Qt::QueuedConnection);
        bool quit = false;
        int quitCode = 0;
        while (MsgWaitForMultipleObjects(1, &done, FALSE, INFINITE, QS_ALLINPUT) == WAIT_OBJECT_0 + 1)
        {
            MSG msg;
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
            {
                if (msg.message == WM_QUIT)
                {
                    quit = true, quitCode = static_cast<int>(msg.wParam);
                    continue;
                }
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
        CloseHandle(done);
        if (quit)
            PostQuitMessage(quitCode);
        return answer;
    }
    QMetaObject::invokeMethod(app, [&answer, &ask] { answer = ask(); }, Qt::BlockingQueuedConnection);
    return answer;
#else
    auto run = [&answer, &ask] { answer = ask(); };
    pluginwindows::OwnRunOnUiThread([](void* context) { (*static_cast<decltype(run)*>(context))(); }, &run);
    return answer;
#endif
}

inline std::atomic<bool>& UiThreadInPlugin()
{
    static std::atomic<bool> inside{false};
    return inside;
}

struct UiThreadWaiting
{
    UiThreadWaiting() : before_(UiThreadInPlugin().exchange(true)) {}
    ~UiThreadWaiting() { UiThreadInPlugin() = before_; }
    UiThreadWaiting(const UiThreadWaiting&) = delete;
    UiThreadWaiting& operator=(const UiThreadWaiting&) = delete;

private:
    bool before_;
};

template <class F>
auto TryOnUiThread(F ask) -> std::optional<decltype(ask())>
{
    using Answer = decltype(ask());
    QCoreApplication* app = QCoreApplication::instance();
    if (app == nullptr || QThread::currentThread() == app->thread())
        return ask();
    struct Question
    {
        std::mutex guard;
        std::condition_variable changed;
        bool given_up = false;
        std::optional<Answer> answer;
    };
    if (UiThreadInPlugin())
        return std::nullopt;
#ifdef _WIN32
    if ((InSendMessageEx(nullptr) & (ISMEX_SEND | ISMEX_REPLIED)) == ISMEX_SEND)
        return std::nullopt;
#endif
    auto question = std::make_shared<Question>();
    QMetaObject::invokeMethod(app, [question, ask]() mutable {
        const std::lock_guard<std::mutex> lock(question->guard);
        if (!question->given_up)
            question->answer = ask();
        question->changed.notify_all();
    }, Qt::QueuedConnection);
    for (;;)
    {
        {
            std::unique_lock<std::mutex> lock(question->guard);
            if (question->changed.wait_for(lock, std::chrono::milliseconds(10), [&] { return question->answer.has_value(); }))
                return std::move(question->answer);
            if (UiThreadInPlugin())
            {
                question->given_up = true;
                return std::nullopt;
            }
        }
#ifdef _WIN32
        MSG message;
        PeekMessageW(&message, nullptr, 0, 0, PM_NOREMOVE);
#endif
    }
}
}
