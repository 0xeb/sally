// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>

namespace sally::ipc
{

enum class SharedMemVerdict
{
    CreatedUseIt,
    CompatibleUseIt,
    IncompatibleDegrade,
    UnusableDegrade,
};

struct SharedMemObservation
{
    bool created = false;
    std::size_t observedSize = 0;
    std::size_t expectedSize = 0;
    std::size_t mappedBytes = 0;
};

SharedMemVerdict DecideSharedMemUse(const SharedMemObservation& observation);

bool VerdictAllowsUse(SharedMemVerdict verdict);

}
