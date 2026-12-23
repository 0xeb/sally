// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef SALLY_TOOLBAR_FONT_POLICY_STANDALONE
#include "precomp.h"
#endif

#include "toolbar_font_policy.h"

LOGFONT MakeBoldToolbarLogFont(const LOGFONT& base)
{
    LOGFONT lf = base;
    lf.lfWeight = FW_BOLD;
    return lf;
}
