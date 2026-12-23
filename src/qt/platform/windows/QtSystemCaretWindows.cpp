// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "qt/platform/QtSystemCaret.h"

#include <QRect>
#include <QWidget>

#include <windows.h>

namespace sally::qt
{
namespace
{
HWND caretWindow = nullptr;
QSize caretSize;
}

void PlaceSystemCaret(QWidget* widget, const QRect& caret)
{
    if (widget == nullptr || caret.isEmpty())
        return;
    QWidget* top = widget->window();
    const HWND window = reinterpret_cast<HWND>(top->winId());
    if (window != caretWindow || caret.size() != caretSize)
    {
        if (caretWindow != nullptr)
            DestroyCaret();
        if (!CreateCaret(window, nullptr, caret.width(), caret.height()))
        {
            caretWindow = nullptr;
            return;
        }
        caretWindow = window;
        caretSize = caret.size();
    }
    const QPoint at = widget->mapTo(top, caret.topLeft());
    SetCaretPos(at.x(), at.y());
}

void RemoveSystemCaret(QWidget*)
{
    if (caretWindow == nullptr)
        return;
    DestroyCaret();
    caretWindow = nullptr;
}
}
