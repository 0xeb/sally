// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "../platform/QtGdiText.h"
#include <QWidget>
#include <functional>

namespace sally::qt
{
    struct QtSyncErrorText
    {
        std::wstring heading, path, reason, retry, back, shortBack, backDescription;
    };

    class QtSyncErrorLabel;
    class QtSyncErrorButton;

    class QtSyncErrorPane final : public QWidget
    {
    public:
        QtSyncErrorPane(const QtMenuFontSpec& font, QWidget* parent);
        void Present(QtSyncErrorText text, bool canRetry);
        void FocusAction();
        std::function<void(bool retry)> recover;
        std::function<void()> activated;

    protected:
        bool eventFilter(QObject* object, QEvent* event) override;
        void paintEvent(QPaintEvent*) override;
        void resizeEvent(QResizeEvent*) override;
        void mousePressEvent(QMouseEvent*) override;

    private:
        void Layout();
        QtGdiText font_;
        QtSyncErrorText text_;
        QtSyncErrorLabel *heading_, *path_, *reason_;
        QtSyncErrorButton *retry_, *back_;
    };
}
