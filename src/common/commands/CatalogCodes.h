// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#ifdef _WIN32
#include <windows.h>
#else
namespace sally::commands
{
    enum : unsigned
    {
        IDOK = 1, IDHELP = 9,
        VK_BACK = 0x08, VK_TAB = 0x09, VK_RETURN = 0x0d, VK_ESCAPE = 0x1b, VK_SPACE = 0x20,
        VK_PRIOR = 0x21, VK_NEXT = 0x22, VK_END = 0x23, VK_HOME = 0x24, VK_LEFT = 0x25, VK_UP = 0x26,
        VK_RIGHT = 0x27, VK_DOWN = 0x28, VK_INSERT = 0x2d, VK_DELETE = 0x2e, VK_APPS = 0x5d,
        VK_NUMPAD0 = 0x60, VK_MULTIPLY = 0x6a, VK_ADD = 0x6b, VK_SUBTRACT = 0x6d, VK_DIVIDE = 0x6f,
        VK_F1 = 0x70, VK_F2, VK_F3, VK_F4, VK_F5, VK_F6, VK_F7, VK_F8, VK_F9, VK_F10, VK_F11, VK_F12,
        VK_OEM_1 = 0xba, VK_OEM_PLUS = 0xbb, VK_OEM_COMMA = 0xbc, VK_OEM_PERIOD = 0xbe, VK_OEM_2 = 0xbf,
        VK_OEM_3 = 0xc0, VK_OEM_4 = 0xdb, VK_OEM_5 = 0xdc, VK_OEM_6 = 0xdd, VK_OEM_102 = 0xe2
    };
}
#endif
