// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "color.h"
#include "common/ui/ColorHls.h"

// RGB<->HSL colour space conversion: the algorithms live in common/ui/ColorHls.h, shared with
// the Qt frontend.

void ColorRGBToHLS(COLORREF clrRGB, WORD* pwHue, WORD* pwLuminance, WORD* pwSaturation)
{
    sally::ui::ColorRgbToHls(clrRGB, pwHue, pwLuminance, pwSaturation);
}

// utility routine for HLStoRGB
WORD HueToRGB(WORD n1, WORD n2, WORD hue)
{
    return sally::ui::ColorHueToRgb(n1, n2, hue);
}

COLORREF ColorHLSToRGB(WORD wHue, WORD wLuminance, WORD wSaturation)
{
    return sally::ui::ColorHlsToRgb(wHue, wLuminance, wSaturation);
}
