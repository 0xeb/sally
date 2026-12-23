// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdint>

// Returns true when 'hotKey' (LOBYTE = Win32 VK, HIBYTE = HOTKEYF_*) belongs to Sally's
// built-in shortcuts (implemented in src/keyboard.cpp).
bool IsSallyHotKey(std::uint16_t hotKey);
