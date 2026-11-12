// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
namespace sally::plugin_actions
{
inline bool ProtectedDialogKey(unsigned key, bool control, bool shift, bool alt, bool editable, bool capture, bool composing, bool fileDialog = false)
{
    if (capture || composing || alt || key == 0x1b || key == 0x0d || key == 0x09 || key == 0x70 ||
        key == 0x5d || (key == 0x79 && shift) || key == 0xe5 || key == 0xe7 || (key >= 0x21 && key <= 0x28)) return true;
    if (!control && ((key >= '0' && key <= 'Z') || (key >= 0x60 && key <= 0x6f) ||
        (key >= 0xba && key <= 0xe2) || key == 0x20 || key == 0x2d || key == 0x2e || key == 0x08)) return true;
    if (fileDialog)
    {
        if (key == 0x71 || key == 0x72 || key == 0x73 || key == 0x74 || key == 0x75 || key == 0x79) return true;
        if (control)
            switch (key)
            {
            case 'A': case 'C': case 'V': case 'X': case 'Z': case 'Y':
            case 'L': case 'E': case 'F': case 'N': case 'H': return true;
            }
    }
    if (control && editable)
        switch (key)
        {
        case 'A': case 'C': case 'V': case 'X': case 'Z': case 'Y': case 0x2d: case 0x2e: case 0x08: return true;
        }
    return false;
}
}
