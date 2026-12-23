// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include <string>

namespace wmobile
{

void AppendDeviceComponent(std::wstring& path, const wchar_t* name);

struct OperationTarget
{
    std::wstring path;
    std::wstring mask;
};

bool DecodeOperationTarget(const std::wstring& payload, bool hasMask,
                           OperationTarget& target);

bool ResolveRelativeDeviceTarget(const wchar_t* fsName, const std::wstring& currentPath,
                                 const std::wstring& enteredPath, std::wstring& fullTarget,
                                 size_t& userPartOffset, std::wstring& nextFocus);

class PathComposer
{
public:
    PathComposer() = default;

    bool SetBase(const wchar_t* base);

    bool SetLeaf(const wchar_t* leaf);

    const wchar_t* Get() const { return Buffer_.c_str(); }
    operator const wchar_t*() const { return Buffer_.c_str(); }
    wchar_t* Leaf() { return HasBase_ ? Buffer_.data() + BaseLength_ : nullptr; }

private:
    std::wstring Buffer_;
    size_t BaseLength_ = 0;
    bool HasBase_ = false;
};

}
