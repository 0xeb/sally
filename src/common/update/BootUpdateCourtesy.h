// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#ifdef SAL_ENABLE_BOOT_UPDATE_COURTESY
#include "ISecureRandom.h"
#include <vector>

namespace Sally::Update
{
enum class BootCourtesy { Denied, Granted, Unavailable };

class IBootUpdateCourtesy
{
public:
    virtual ~IBootUpdateCourtesy() = default;
    virtual BootCourtesy Evaluate() = 0;
};

// The Win32 adapter owns the cross-process lock for this evaluation only.
class IBootCourtesyStorage
{
public:
    virtual ~IBootCourtesyStorage() = default;
    virtual DWORD ReadBootId(DWORD& boot) = 0;
    virtual DWORD Acquire(bool& abandoned) = 0;
    virtual void Release() = 0;
    virtual DWORD Read(std::vector<unsigned char>& record) = 0;
    virtual DWORD Write(const std::vector<unsigned char>& record) = 0;
};

BootCourtesy EvaluateBootCourtesy(IBootCourtesyStorage& storage, ISecureRandom& random);
IBootUpdateCourtesy& Win32BootUpdateCourtesy();
void InitializeBootUpdateCourtesy();
} // namespace Sally::Update
#endif
