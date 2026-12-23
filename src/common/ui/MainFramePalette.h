// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

struct SalRgb
{
    unsigned char R;
    unsigned char G;
    unsigned char B;
};

struct MainFramePaletteColors
{
    SalRgb Fill;
    SalRgb LineDark;
    SalRgb LineLight;
    SalRgb Border;
};

constexpr MainFramePaletteColors MainFrameDarkPalette = {
    {45, 45, 48},
    {28, 28, 28},
    {62, 62, 66},
    {70, 70, 70},
};
