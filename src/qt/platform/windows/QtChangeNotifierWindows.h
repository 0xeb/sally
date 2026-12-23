// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/IChangeNotifier.h"

#include <memory>

namespace sally::qt
{
std::unique_ptr<IChangeNotifier> QtCreateWindowsChangeNotifier(void (*onChange)(void* context, ChangeWatchOwner owner),
                                                              void* context);
}
