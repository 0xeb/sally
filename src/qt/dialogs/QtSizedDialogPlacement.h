// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QMargins>
#include <QWidget>
#include <algorithm>

namespace sally::qt
{
    inline void PlaceResizableDialog(QWidget& window, const QRect& work, const QRect& owner, QMargins frame, bool nativeFrame,
                                     QSize desiredOuter, QSize minimumOuter, int workMargin, int ownerOffset)
    {
        const QMargins sizing = nativeFrame ? frame : QMargins(4, 30, 4, 4);
        const QSize sizingEdges(sizing.left() + sizing.right(), sizing.top() + sizing.bottom());
        const QSize frameEdges(frame.left() + frame.right(), frame.top() + frame.bottom());
        const QSize available = work.size() - QSize(workMargin, workMargin);
        const auto client = [&](QSize outer)
        {
            return (outer.boundedTo(available) - sizingEdges).boundedTo(work.size() - frameEdges).expandedTo(QSize(1, 1));
        };
        const QSize size = client(desiredOuter);
        const QSize outer = size + frameEdges;
        const QPoint pos(std::clamp(owner.x() + (owner.width() - outer.width()) / 2, work.x(), std::max(work.x(), work.right() + 1 - outer.width())),
                         std::clamp(owner.y() + ownerOffset, work.y(), std::max(work.y(), work.bottom() + 1 - outer.height())));
        window.setMinimumSize(client(minimumOuter));
        if (nativeFrame)
            window.setGeometry(QRect(pos + QPoint(frame.left(), frame.top()), size));
        else
        {
            window.resize(size);
            window.move(pos);
        }
    }
}
