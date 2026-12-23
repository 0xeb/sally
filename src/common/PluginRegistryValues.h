// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IRegistry.h"
#include <cstring>
#include <limits>

namespace sally::plugins
{
    inline bool ReadRegistryValue(IRegistry& store, HKEY key, const wchar_t* name, DWORD expected,
                                  void* buffer, DWORD capacity, DWORD* size = nullptr)
    {
        RegValueType type = RegValueType::None;
        std::vector<uint8_t> data;
        if (!store.GetValue(key, name, type, data).success || static_cast<DWORD>(type) != expected ||
            (expected == REG_DWORD && data.size() != sizeof(DWORD)) ||
            (expected == REG_QWORD && data.size() != sizeof(uint64_t)) ||
            data.size() > (std::numeric_limits<DWORD>::max)())
            return false;
        if (size)
            *size = static_cast<DWORD>(data.size());
        else if (!data.empty())
        {
            if (!buffer || data.size() > capacity)
                return false;
            std::memcpy(buffer, data.data(), data.size());
        }
        return true;
    }
}
