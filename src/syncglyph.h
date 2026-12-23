// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "common/PanelSynchronization.h"
void DrawSynchronizationGlyph(HDC dc, RECT bounds, unsigned marker, COLORREF ink,
    sally::tabs::SynchronizationState state = sally::tabs::SynchronizationState::Ready);
HICON CreateSynchronizationGlyphIcon(unsigned marker, COLORREF ink, int size);
