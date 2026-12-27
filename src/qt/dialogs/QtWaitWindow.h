// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/ui/AccessibleSpec.h"
#include "qt/platform/QtGdiText.h"

#include <QColor>
#include <QWidget>

#include <functional>
#include <string>
#include <vector>

namespace sally::qt
{
struct QtMenuFontSpec;

class QtWaitWindow final : public QWidget, public SalAccessibleProvider
{
public:
    QtWaitWindow(const std::wstring& text, const QtMenuFontSpec& envFont, QColor face, QColor ink, QWidget* centreOn,
                 std::function<void()> closePressed, int progressMax = -1);
    void SetProgress(const std::wstring& detail, int completed);
    void SetText(const std::wstring& text);

    SalAccessibleNode AccessibleSelf() const override;
    int AccessibleChildCount() const override { return 1; }
    SalAccessibleNode AccessibleChild(int index) const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private:
    QtGdiText text_;
    std::wstring wholeText_;
    std::vector<std::wstring> lines_;
    QColor face_, ink_;
    int textLeft_ = 0, textTop_ = 0;
    QRect progressRect_;
    int progressMax_ = -1, completed_ = 0;
    QWidget* centreOn_;
    std::function<void()> closePressed_;
};
}
