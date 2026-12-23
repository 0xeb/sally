// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QEvent>
#include <QMouseEvent>
#include <QObject>
#include <QWidget>

#include <functional>

namespace sally::qt
{
class QtRightClick final : public QObject
{
public:
    using Menu = std::function<bool(const QPoint& local, const QPoint& global)>;

    QtRightClick(QWidget* target, Menu menu)
        : QObject(target),
          menu_(std::move(menu))
    {
        target->installEventFilter(this);
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (event->type() == QEvent::MouseButtonRelease && menu_)
        {
            const auto* mouse = static_cast<QMouseEvent*>(event);
            if (mouse->button() == Qt::RightButton && mouse->buttons() == Qt::NoButton)
                return menu_(mouse->position().toPoint(), mouse->globalPosition().toPoint());
        }
        return QObject::eventFilter(watched, event);
    }

private:
    Menu menu_;
};
}
