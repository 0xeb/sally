// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>
#include "ConfigurationDraft.h"

namespace sally::configuration
{
    void CaptureDraftControls(HWND page, DraftState& output, bool modelPage, int immediateControl = 0);
    void CaptureInvalidColumnWidthControls(HWND page, DraftState& output, int leftControl, int rightControl);
    void CaptureDraftFont(const LOGFONTW& font, DraftState& output);
}
