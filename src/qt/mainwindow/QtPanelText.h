// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "../platform/QtGdiText.h"
#include "common/ui/NameDisplayText.h"

#include <string>
#include <vector>

namespace sally::qt
{
class QtPanelText
{
public:
    explicit QtPanelText(const QtMenuFontSpec& font)
        : text_(font), pictures_(text_.IsValid() && text_.MissingGlyphs(NameControlPictures()) == 0)
    {
    }
    std::wstring Shown(const std::wstring& text) const { return NameDisplayText(text, pictures_); }

    const QtGdiText& Gdi() const { return text_; }
    bool IsValid() const { return text_.IsValid(); }
    QtGdiTextMetrics Metrics() const { return text_.Metrics(); }
    int PlainWidth(const std::wstring& text) const { return text_.PlainWidth(Shown(text)); }
    std::vector<int> CumulativeWidths(const std::wstring& text, bool completeExtents = false) const
    {
        return text_.CumulativeWidths(Shown(text), completeExtents);
    }
    void DrawPlain(QImage& target, int x, int y, const std::wstring& text, const QColor& color) const
    {
        text_.DrawPlain(target, x, y, Shown(text), color);
    }
    int MissingGlyphs(const std::wstring& text) const { return text_.MissingGlyphs(Shown(text)); }

private:
    QtGdiText text_;
    bool pictures_ = false;
};
}
