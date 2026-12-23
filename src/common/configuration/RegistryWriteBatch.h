// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "../IRegistry.h"

namespace sally::configuration
{
    struct RegistryWriteBatch
    {
        RegistryResult result = RegistryResult::Ok();

        bool Add(RegistryResult next)
        {
            if (result.success && !next.success)
                result = next;
            return next.success;
        }
    };
}
