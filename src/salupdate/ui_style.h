// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>
#include "common/DialogFont.h"
#include "common/ApplicationAppearance.h"

namespace salupdate
{
inline LOGFONTW DialogFontForDpi(unsigned dpi)
{
    return Sally::Appearance::SystemDialogFont(dpi);
}

inline LOGFONTW DialogFontForDpi(const Sally::Appearance::Snapshot& appearance, unsigned dpi, LANGID language)
{
    return Sally::Appearance::LocalizedDialogFont(Sally::Appearance::FontForDpi(appearance, dpi), language);
}
} // namespace salupdate
