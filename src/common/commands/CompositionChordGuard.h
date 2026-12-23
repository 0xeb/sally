// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <cstdint>
#include <bitset>

namespace sally::commands
{
class CompositionChordGuard
{
public:
    bool Protect(std::uintptr_t focus, unsigned key, bool down, bool composing, bool modifiersHeld)
    {
        if (Focus != focus) Reset();
        Focus = focus;
        if (!modifiersHeld) ProtectedModifiers = false;
        if (!down && key < Keys.size()) Keys.reset(key);
        if (composing && modifiersHeld) ProtectedModifiers = true;
        const bool protect = composing || Pending();
        const bool modifier = (key >= 0x10 && key <= 0x12) || (key >= 0xa0 && key <= 0xa5);
        if (Pending() && down && !modifier && key < Keys.size()) Keys.set(key);
        return protect;
    }
    bool Pending() const { return ProtectedModifiers || Keys.any(); }
    void Reset() { Focus = 0; ProtectedModifiers = false; Keys.reset(); }
private:
    std::uintptr_t Focus = 0;
    bool ProtectedModifiers = false;
    std::bitset<256> Keys;
};
}
