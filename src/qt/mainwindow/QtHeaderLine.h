// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtMainClientSpec.h"
#include "QtMainFrameSpec.h"
#include "common/ui/AccessibleSpec.h"
#include "common/ui/HeaderLineLayout.h"
#include "common/ui/MainFramePalette.h"
#include "../platform/QtGdiText.h"

#include <QColor>
#include <QCursor>
#include <QImage>
#include <QWidget>

#include <functional>
#include <string>
#include <vector>

class QMouseEvent;
class QPaintEvent;

namespace sally::qt
{
QCursor QtCursorFromFile(const QString& path, Qt::CursorShape fallback);

struct QtMenuFontSpec;

struct QtHeaderLineColors
{
    QColor face;
    QColor highlight;
    QColor shadow;
    QColor text;
    QColor hot;
    QColor arrowFace, arrowHighlight, arrowShadow;

    static QtHeaderLineColors For(const MainFramePaletteColors& system, const MainFramePaletteColors& dark,
                                  SalRgb buttonText, bool darkTheme, SalRgb hotLight);
};

class QtHeaderLine final : public QWidget, public SalAccessibleProvider
{
public:
    QtHeaderLine(const QtHeaderLineColors& colors, const QtMenuFontSpec& font, const QtAccessibleNames& names,
                 QWidget* parent);

    void SetColumns(const QtHeaderColumns& recording);
    int MinimumWidth(const QtHeaderColumns::Column& column,const std::wstring& extLabel) const;
    std::function<void()> dpiChanged;

    void SetWidths(const std::vector<int>& widths);
    void SetFixed(const std::vector<bool>& fixed);
    void SetDragged(std::function<void(int index, int width, bool done)> dragged) { dragged_ = std::move(dragged); }
    void SetContextMenu(std::function<void(int index, const QPoint& global)> menu) { menu_ = std::move(menu); }
    void SetSortClicked(std::function<void(int index, bool ext)> clicked) { sortClicked_ = std::move(clicked); }
    int FontHeight() const { return text_.Metrics().height; }
    void SetXOffset(int xOffset);

    SalAccessibleNode AccessibleSelf() const override;
    int AccessibleChildCount() const override;
    SalAccessibleNode AccessibleChild(int index) const override;

protected:
    bool event(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    struct Column
    {
        std::wstring label;
        int width = 0;
        bool sortable = true;
        bool sorted = false;
        bool ext = false;
        int minWidth = 0;
    };
    void PaintItem(QImage& image, int index, int x) const;
    HeaderHitResult HitTest(const QPoint& point) const;
    bool ExtPart(const HeaderHitResult& hit, int x) const;
    void UpdateHot(const QPoint& point);
    void EndDrag();
    void Cancel();
    const QtGdiText& PixelFont() const;
    int ExtSplit(const Column& column) const;

    QtHeaderLineColors colors_;
    QtGdiText text_;
    QtMenuFontSpec fontSpec_;
    mutable qreal fontDpr_=0;
    mutable std::unique_ptr<QtGdiText> scaledFont_;
    QtAccessibleNames names_;
    std::vector<Column> columns_;
    std::wstring extLabel_;
    bool extSorted_ = false;
    bool reverse_ = false;
    int xOffset_ = 0;
    QImage arrows_;
    std::vector<bool> fixed_;
    int dragIndex_ = -1;
    int dragLeft_ = 0;
    std::function<void(int, int, bool)> dragged_;
    std::function<void(int, const QPoint&)> menu_;
    std::function<void(int, bool)> sortClicked_;
    int hotIndex_ = -1;
    bool hotExt_ = false;
    int downIndex_ = -1;
    bool downVisible_ = false;
    bool downExt_ = false;
    mutable QImage backBuffer_;
    mutable QImage itemBuffer_;
};
}
