// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "common/SharedMemCompat.h"

namespace sally::ipc
{

SharedMemVerdict DecideSharedMemUse(const SharedMemObservation& observation)
{
    if (observation.expectedSize == 0)
        return SharedMemVerdict::UnusableDegrade;

    if (observation.mappedBytes < observation.expectedSize)
        return SharedMemVerdict::UnusableDegrade;

    if (observation.created)
    {
        return SharedMemVerdict::CreatedUseIt;
    }

    if (observation.observedSize == 0)
    {
        return SharedMemVerdict::UnusableDegrade;
    }

    if (observation.observedSize != observation.expectedSize)
        return SharedMemVerdict::IncompatibleDegrade;

    return SharedMemVerdict::CompatibleUseIt;
}

bool VerdictAllowsUse(SharedMemVerdict verdict)
{
    return verdict == SharedMemVerdict::CreatedUseIt ||
           verdict == SharedMemVerdict::CompatibleUseIt;
}

}
