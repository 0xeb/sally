// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

class QWidget;
class QRect;

namespace sally::qt
{
void PlaceSystemCaret(QWidget* widget, const QRect& caret);
void RemoveSystemCaret(QWidget* widget);
}
