// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SalWinTypes.h"

#include <cstdint>
#include <string>

namespace Sally::Update
{

#ifdef _WIN32
constexpr wchar_t kPathSeparator = L'\\';
#else
constexpr wchar_t kPathSeparator = L'/';
#endif

constexpr wchar_t kRelativeSeparator = L'\\';

inline std::wstring ChildRelativeName(const std::wstring& parent, const std::wstring& name)
{
    return parent.empty() ? name : parent + kRelativeSeparator + name;
}

inline bool IsRelativeNamePart(const std::wstring& name)
{
    return !name.empty() && name.find(kRelativeSeparator) == std::wstring::npos;
}

inline std::wstring JoinPath(const std::wstring& root, const std::wstring& relative)
{
    if (relative.empty())
        return root;
    std::wstring tail = relative;
#ifndef _WIN32
    for (wchar_t& ch : tail)
    {
        if (ch == kRelativeSeparator)
            ch = kPathSeparator;
    }
#endif
    if (!root.empty() && root.back() == kPathSeparator)
        return root + tail;
    return root + kPathSeparator + tail;
}

class UpdateFile
{
public:
    enum class Mode
    {
        Read,
        CreateNew,
        Replace,
    };

    UpdateFile() = default;
    UpdateFile(const UpdateFile&) = delete;
    UpdateFile& operator=(const UpdateFile&) = delete;
    ~UpdateFile() { Close(); }

    bool Open(const std::wstring& path, Mode mode, DWORD& error);
    bool IsOpen() const;
    bool Size(uint64_t& size, DWORD& error);
    bool ReadAt(uint64_t offset, void* buffer, size_t size, DWORD& error);
    bool Read(void* buffer, size_t size, size_t& read, DWORD& error);
    bool Write(const void* data, size_t size, DWORD& error);
    bool Flush(DWORD& error);
    void Close();

private:
#ifdef _WIN32
    HANDLE m_handle = INVALID_HANDLE_VALUE;
#else
    int m_fd = -1;
#endif
};

bool DeleteUpdateFile(const std::wstring& path, DWORD& error);
bool CreateUpdateFolder(const std::wstring& path, DWORD& error);
DWORD UpdatePathAttributes(const std::wstring& path);
bool ReplaceUpdateFile(const std::wstring& from, const std::wstring& to, DWORD& error);
bool SetUpdateFileMode(const std::wstring& path, uint32_t unixMode, DWORD& error);

}
