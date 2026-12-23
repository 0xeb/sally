// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/ui/MainFramePalette.h"

#include <QImage>

#include <vector>

namespace sally::qt
{
class QtToolBarImages
{
public:
    static QtToolBarImages Build(SalRgb face, int iconSize = 16);
    static QtToolBarImages BuildHeader(SalRgb face, int iconSize = 16);

    bool IsValid() const { return count_ > 0; }
    int Count() const { return count_; }
    int IconSize() const { return size_; }
    void Draw(QImage& target, int index, int x, int y, bool grayed, bool transparent = false) const;
    std::vector<unsigned char> Ink(int index) const;

private:
    void Finish(const QImage& color, SalRgb magenta);
    int size_ = 16;
    int count_ = 0;
    SalRgb face_ = {0, 0, 0};
    QImage color_;
    QImage gray_;
    std::vector<unsigned char> mask_;
};
}
