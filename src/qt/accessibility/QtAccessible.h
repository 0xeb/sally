// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

class QWidget;

namespace sally::qt
{
void InstallQtAccessibility();

void NotifyAccessibleTextCaret(QWidget* provider, int child, int offset);
}
