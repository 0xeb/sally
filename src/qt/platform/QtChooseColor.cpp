// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtChooseColor.h"

#include <QColor>
#include <QColorDialog>
#include <QGuiApplication>
#include <QWidget>

#ifdef _WIN32
#include <windows.h>
#include <commdlg.h>
#endif

namespace
{
constexpr int kCustomColors = 16;

[[maybe_unused]] QColor ColorOf(DWORD colorref)
{
    return QColor(colorref & 0xFF, (colorref >> 8) & 0xFF, (colorref >> 16) & 0xFF);
}

[[maybe_unused]] DWORD ColorrefOf(const QColor& color)
{
    return static_cast<DWORD>(color.red()) | (static_cast<DWORD>(color.green()) << 8) |
           (static_cast<DWORD>(color.blue()) << 16);
}
}

#ifdef _WIN32
bool QtChooseColor(QWidget* owner, SalRgb& colour, DWORD* custom)
{
    static DWORD fallback[kCustomColors] = {};
    CHOOSECOLORW cc = {};
    cc.lStructSize = sizeof(cc);
    cc.hwndOwner = owner != nullptr ? reinterpret_cast<HWND>(owner->window()->winId()) : nullptr;
    cc.rgbResult = RGB(colour.R, colour.G, colour.B);
    cc.lpCustColors = custom != nullptr ? custom : fallback;
    cc.Flags = CC_RGBINIT | CC_FULLOPEN;
    if (!ChooseColorW(&cc))
        return false;
    colour = SalRgb{GetRValue(cc.rgbResult), GetGValue(cc.rgbResult), GetBValue(cc.rgbResult)};
    return true;
}
#else
bool QtChooseColor(QWidget* owner, SalRgb& colour, DWORD* custom)
{
    if (custom != nullptr)
        for (int i = 0; i < kCustomColors; i++)
            QColorDialog::setCustomColor(i, ColorOf(custom[i]));
    QColorDialog box(QColor(colour.R, colour.G, colour.B), owner);
    box.setObjectName(QStringLiteral("colorDialog"));
    if (const QString platform = QGuiApplication::platformName();
        platform == QStringLiteral("minimal") || platform == QStringLiteral("offscreen"))
        box.setOption(QColorDialog::DontUseNativeDialog);
    if (box.exec() != QColorDialog::Accepted)
        return false;
    const QColor picked = box.selectedColor();
    if (!picked.isValid())
        return false;
    colour = SalRgb{static_cast<unsigned char>(picked.red()), static_cast<unsigned char>(picked.green()),
                    static_cast<unsigned char>(picked.blue())};
    if (custom != nullptr)
        for (int i = 0; i < kCustomColors; i++)
            custom[i] = ColorrefOf(QColorDialog::customColor(i));
    return true;
}
#endif
