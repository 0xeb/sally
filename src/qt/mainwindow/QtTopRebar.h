// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/ui/AccessibleSpec.h"
#include "common/ui/MainFramePalette.h"

#include <QWidget>

#include <vector>

class QPaintEvent;
class QResizeEvent;

namespace sally::qt
{
class QtMenuBar;

class QtTopRebar final : public QWidget, public SalAccessibleProvider
{
public:
    SalAccessibleNode AccessibleSelf() const override
    {
        const int frame = Frame();
        return AccessibleSurface(SalAccessibleRole::Client, std::wstring(), {frame, frame, width() - frame, height() - frame});
    }
    QtTopRebar(const MainFramePaletteColors& palette, bool dark, QWidget* parent);

    struct BandSpec
    {
        QWidget* child = nullptr;
        int height = 0;
        bool lineBreak = true;
        int cx = 0;
        bool gripper = true;
        int header = 2;
        int insertedHeader = -1;
    };
    void SetBands(const std::vector<BandSpec>& bands);
    void AddRowBand(QWidget* child, int height);
    void AddBandToLastRow(QWidget* child);
    void SetBandWidth(QWidget* child, int cx);
    QRect BandRect(const QWidget* child) const;
    QRect MenuBandRect() const;

    void ApplyDarkBandStyle();
    bool DarkBandStyle() const { return darkBandStyle_; }
    int NeededHeight() const;

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    struct Band
    {
        BandSpec spec;
        QRect rect;
    };
    struct Row
    {
        int height = 0;
        std::vector<size_t> bands;
    };
    std::vector<Band> bands_;
    std::vector<Row> Rows() const;

    void LayoutBands();
    int Frame() const;
    int ChildHeader(const Band& band) const;
    int RowGap() const;
    int Separator() const;
    int HeaderOf(const Band& band) const;

    MainFramePaletteColors palette_;
    bool dark_;
    bool darkBandStyle_ = false;
};
}
