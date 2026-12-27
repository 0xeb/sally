// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "common/commands/CommandCatalog.h"
#include <QKeyEvent>

namespace sally::qt
{
    commands::Chord QtActionChord(const QKeyEvent& event);
    std::wstring QtActionChordText(commands::Chord key);
    unsigned QtSignKey(int key);
    uint16_t QtLegacyHotKey(commands::Chord key);
    bool QtActionReserved(const commands::CommandCatalog& catalog, const commands::BindingMap& preset, const commands::Binding& binding);
}
