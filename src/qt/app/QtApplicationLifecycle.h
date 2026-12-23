// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "../platform/QtPlatformBootstrap.h"

namespace sally::qt
{
class QtLifecycleTrace;
class QtStartupContext;

class QtApplicationLifecycle
{
public:
    QtApplicationLifecycle(const QtStartupContext& startupContext,
                           QtPlatformBootstrap& bootstrap,
                           QtLifecycleTrace& trace);
    int Run();

private:
    const QtStartupContext& startupContext_;
    QtPlatformBootstrap& bootstrap_;
    QtLifecycleTrace& trace_;
    bool run_ = false;
};
}
