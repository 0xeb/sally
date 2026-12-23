// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

namespace sally::qt
{
inline std::FILE* PerfMarksFile()
{
    static std::FILE* file = []() -> std::FILE*
    {
#ifdef _WIN32
        size_t size = 0;
        if (_wgetenv_s(&size, nullptr, 0, L"SALLY_PERF_MARKS") != 0 || size <= 1)
            return nullptr;
        std::wstring path(size, L'\0');
        if (_wgetenv_s(&size, path.data(), path.size(), L"SALLY_PERF_MARKS") != 0)
            return nullptr;
        path.resize(size > 0 ? size - 1 : 0);
        std::FILE* opened = nullptr;
        return _wfopen_s(&opened, path.c_str(), L"a") == 0 ? opened : nullptr;
#else
        const char* path = std::getenv("SALLY_PERF_MARKS");
        return path != nullptr && *path != 0 ? std::fopen(path, "a") : nullptr;
#endif
    }();
    return file;
}

inline void PerfMark(const char* name)
{
    std::FILE* file = PerfMarksFile();
    if (file == nullptr)
        return;
    static std::mutex lock;
    const long long us = std::chrono::duration_cast<std::chrono::microseconds>(
                             std::chrono::steady_clock::now().time_since_epoch())
                             .count();
    const std::size_t thread = std::hash<std::thread::id>{}(std::this_thread::get_id()) % 100000;
    std::lock_guard<std::mutex> guard(lock);
    std::fprintf(file, "%lld %zu %s\n", us, thread, name);
    std::fflush(file);
}

class PerfMarkScope
{
public:
    explicit PerfMarkScope(const char* begin, const char* end) : end_(end) { PerfMark(begin); }
    ~PerfMarkScope() { PerfMark(end_); }
    PerfMarkScope(const PerfMarkScope&) = delete;
    PerfMarkScope& operator=(const PerfMarkScope&) = delete;

private:
    const char* end_;
};
}
