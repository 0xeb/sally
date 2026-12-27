// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QApplication>
#include <QWidget>

inline QWidget* QtModalOver(const QWidget* window)
{
    QWidget* modal = QApplication::activeModalWidget();
    if (modal == nullptr || modal->windowModality() != Qt::WindowModal || window == nullptr || modal == window)
        return modal;
    for (const QWidget* owner = modal->parentWidget(); owner != nullptr; owner = owner->window()->parentWidget())
        if (owner->window() == window)
            return modal;
    return nullptr;
}
