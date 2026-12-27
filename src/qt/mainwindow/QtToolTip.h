// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtMainFrameSpec.h"
#include "common/ui/ToolTipSpec.h"
#include "../platform/QtGdiText.h"

#include <QTimer>
#include <QWidget>

#include <functional>
#include <memory>
#include <string>

namespace sally::qt
{
class QtToolTip final : public QWidget
{
public:
    QtToolTip(const QtToolTipLook& look, QWidget* parent);

    void SetCurrent(QWidget* owner, unsigned id, std::function<std::wstring(unsigned id)> text);
    void SetScreen(const QRect& screen) { screen_ = screen; }
    void setVisible(bool visible) override;
    void ShowHint(QWidget* owner, const std::wstring& text, int x, int y);
    void Track(QWidget* owner, const std::wstring& text, int x, int y);
    void Untrack() { hide(); }

protected:
    void paintEvent(QPaintEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    bool ShowAt(QWidget* owner, unsigned id, int x, int y, int& length);
    bool Place(QWidget* owner, const std::wstring& text, int x, int y, int cursorHeight);
    void EndHint();

    QtToolTipLook look_;
    QtGdiText text_;
    std::wstring shownText_;
    QRect screen_;
    QTimer timer_;
    std::function<std::wstring(unsigned)> textFor_;
    std::unique_ptr<ToolTipModel> model_;
    QWidget* ownerNow_ = nullptr;
    QMetaObject::Connection ownerGone_;
    bool hint_ = false;
    int swallowKey_ = 0;
};
}
