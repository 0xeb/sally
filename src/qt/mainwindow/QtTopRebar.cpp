// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtTopRebar.h"
#include "../platform/QtPlatformServices.h"

#include "QtMenuBar.h"
#include "QtRebarRow.h"

#include <QColor>

#include <algorithm>
#include <QPainter>

namespace sally::qt
{
namespace
{
QColor ToQColor(const SalRgb& rgb)
{
    return QColor(rgb.R, rgb.G, rgb.B);
}

constexpr int RebarFrame = 2;
constexpr int BandPreGripper = 2;
constexpr int GripperWidth = 3;
constexpr int BandPreChild = 4;
constexpr int GripperInset = 2;
constexpr int HeaderWithGripper = BandPreGripper + GripperWidth + BandPreChild;
constexpr int HeaderWithoutGripper = 2;
constexpr int RowBorder = 2;
}

QtTopRebar::QtTopRebar(const MainFramePaletteColors& palette, bool dark, QWidget* parent)
    : QWidget(parent),
      palette_(palette),
      dark_(dark)
{
    setAttribute(Qt::WA_OpaquePaintEvent);
}

int QtTopRebar::Frame() const
{
    return darkBandStyle_ ? 0 : RebarFrame;
}

int QtTopRebar::RowGap() const
{
    return darkBandStyle_ ? 0 : RowBorder;
}

int QtTopRebar::Separator() const
{
    return darkBandStyle_ ? 0 : RebarBandSeparator;
}

int QtTopRebar::HeaderOf(const Band& band) const
{
    if (darkBandStyle_)
        return 0;
    return band.spec.gripper ? HeaderWithGripper : band.spec.header;
}

int QtTopRebar::ChildHeader(const Band& band) const
{
    return !darkBandStyle_ && band.spec.insertedHeader >= 0 ? band.spec.insertedHeader : HeaderOf(band);
}

void QtTopRebar::SetBands(const std::vector<BandSpec>& bands)
{
    bands_.clear();
    for (const BandSpec& spec : bands)
        bands_.push_back({spec, QRect()});
    LayoutBands();
    update();
}

void QtTopRebar::AddRowBand(QWidget* child, int height)
{
    BandSpec spec;
    spec.child = child;
    spec.height = height;
    spec.header = HeaderWithoutGripper;
    bands_.push_back({spec, QRect()});
    LayoutBands();
    update();
}

void QtTopRebar::AddBandToLastRow(QWidget* child)
{
    if (bands_.empty())
        return;
    BandSpec spec;
    spec.child = child;
    spec.lineBreak = false;
    spec.gripper = false;
    spec.header = 0;
    bands_.push_back({spec, QRect()});
    LayoutBands();
    update();
}

void QtTopRebar::SetBandWidth(QWidget* child, int cx)
{
    for (Band& band : bands_)
        if (band.spec.child == child && band.spec.cx != cx)
        {
            band.spec.cx = cx;
            LayoutBands();
            update();
        }
}

QRect QtTopRebar::BandRect(const QWidget* child) const
{
    for (const Band& band : bands_)
        if (band.spec.child == child)
            return band.rect;
    return {};
}

QRect QtTopRebar::MenuBandRect() const
{
    for (const Band& band : bands_)
        if (dynamic_cast<const QtMenuBar*>(band.spec.child) != nullptr)
            return band.rect;
    return bands_.empty() ? QRect() : bands_.front().rect;
}

void QtTopRebar::ApplyDarkBandStyle()
{
    darkBandStyle_ = true;
    LayoutBands();
    update();
}

std::vector<QtTopRebar::Row> QtTopRebar::Rows() const
{
    std::vector<Row> rows;
    for (size_t i = 0; i < bands_.size(); i++)
    {
        if (rows.empty() || bands_[i].spec.lineBreak)
            rows.push_back(Row());
        rows.back().bands.push_back(i);
        rows.back().height = std::max(rows.back().height, bands_[i].spec.height);
    }
    return rows;
}

int QtTopRebar::NeededHeight() const
{
    const std::vector<Row> rows = Rows();
    int height = 2 * Frame();
    for (size_t i = 0; i < rows.size(); i++)
        height += rows[i].height + (i > 0 ? RowGap() : 0);
    return height;
}

void QtTopRebar::LayoutBands()
{
    const std::vector<Row> rows = Rows();
    int top = Frame();
    for (size_t r = 0; r < rows.size(); r++)
    {
        const Row& row = rows[r];
        if (r > 0)
            top += RowGap();
        std::vector<QtRebarRowBand> fit;
        const auto postChild = [&row](size_t b) {
            return QtPlatformWindowsRebar() && b + 1 == row.bands.size() ? 0 : RebarPostChild;
        };
        for (size_t b = 0; b < row.bands.size(); b++)
            fit.push_back({bands_[row.bands[b]].spec.cx, HeaderOf(bands_[row.bands[b]]) + postChild(b)});
        const std::vector<int> widths = LayoutRebarRow(width() - 2 * Frame(), fit, Separator());
        int left = Frame();
        for (size_t b = 0; b < row.bands.size(); b++)
        {
            Band& band = bands_[row.bands[b]];
            if (b > 0)
                left += Separator();
            band.rect = QRect(left, top, widths[b], row.height);
            left += widths[b];
            const int header = ChildHeader(band);
            band.spec.child->setGeometry(band.rect.left() + header, band.rect.top(),
                                         band.rect.width() - header - postChild(b), band.rect.height());
        }
        top += row.height;
    }
}

void QtTopRebar::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    for (Band& band : bands_)
        band.spec.insertedHeader = -1;
    LayoutBands();
}

void QtTopRebar::paintEvent(QPaintEvent* event)
{
    (void)event;
    QPainter painter(this);
    const int w = width();
    const int h = height();
    painter.fillRect(0, 0, w, h, ToQColor(palette_.Fill));
    const std::vector<Row> rows = Rows();
    if (dark_)
    {
        painter.setPen(ToQColor(palette_.LineDark));
        const int frame = Frame();
        for (size_t r = 1; r < rows.size(); r++)
        {
            const int y = bands_[rows[r].bands.front()].rect.top();
            painter.drawLine(frame, y, w - frame - 1, y);
        }
        return;
    }
    if (w < 2 || h < 2)
    {
        return;
    }

    painter.setPen(ToQColor(palette_.LineDark));
    painter.drawLine(0, 0, w - 2, 0);
    painter.drawLine(0, 0, 0, h - 2);
    painter.drawLine(0, h - 2, w - 2, h - 2);
    painter.drawLine(w - 2, 0, w - 2, h - 2);
    painter.setPen(ToQColor(palette_.LineLight));
    painter.drawLine(1, 1, w - 3, 1);
    painter.drawLine(1, 1, 1, h - 3);
    painter.drawLine(0, h - 1, w - 1, h - 1);
    painter.drawLine(w - 1, 0, w - 1, h - 1);

    auto gripper = [&](const QRect& band) {
        const int left = band.left() + BandPreGripper;
        const int right = left + GripperWidth - 1;
        const int top = band.top() + GripperInset;
        const int bottom = band.bottom() - GripperInset;
        painter.setPen(ToQColor(palette_.LineLight));
        painter.drawLine(left, top, right - 1, top);
        painter.drawLine(left, top, left, bottom - 1);
        painter.setPen(ToQColor(palette_.LineDark));
        painter.drawLine(right, top, right, bottom);
        painter.drawLine(left, bottom, right, bottom);
    };
    for (size_t r = 0; r < rows.size(); r++)
    {
        const Row& row = rows[r];
        for (size_t b = 0; b < row.bands.size(); b++)
        {
            const Band& band = bands_[row.bands[b]];
            if (band.spec.gripper)
                gripper(band.rect);
            if (b > 0)
            {
                painter.setPen(ToQColor(palette_.LineDark));
                painter.drawLine(band.rect.left() - 2, band.rect.top(), band.rect.left() - 2, band.rect.bottom());
                painter.setPen(ToQColor(palette_.LineLight));
                painter.drawLine(band.rect.left() - 1, band.rect.top(), band.rect.left() - 1, band.rect.bottom());
            }
        }
        if (r + 1 < rows.size())
        {
            const int y = bands_[row.bands.front()].rect.bottom() + 1;
            painter.setPen(ToQColor(palette_.LineDark));
            painter.drawLine(RebarFrame, y, w - RebarFrame - 1, y);
            painter.setPen(ToQColor(palette_.LineLight));
            painter.drawLine(RebarFrame, y + 1, w - RebarFrame - 1, y + 1);
        }
    }
}
}
