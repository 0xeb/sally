// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QColor>

#include <memory>
#include <string>
#include <vector>

class QImage;

namespace sally::qt
{
struct QtMenuFontSpec;

struct QtGdiTextMetrics
{
    int ascent = 0;
    int descent = 0;
    int height = 0;
    int aveCharWidth = 0;
    int internalLeading = 0;
};

class QtGdiText
{
public:
    explicit QtGdiText(const QtMenuFontSpec& font);
    ~QtGdiText();
    QtGdiText(const QtGdiText&) = delete;
    QtGdiText& operator=(const QtGdiText&) = delete;
    void Swap(QtGdiText& other) noexcept { impl_.swap(other.impl_); }

    bool IsValid() const;
    QtGdiTextMetrics Metrics() const;
    int TextWidth(const std::wstring& text) const;
    void Draw(QImage& target, int x, int y, const std::wstring& text, const QColor& color, bool hidePrefix) const;

    int PlainWidth(const std::wstring& text) const;
    std::wstring CompactPath(const std::wstring& path, int width) const;
    std::vector<int> CumulativeWidths(const std::wstring& text, bool completeExtents = false) const;
    void DrawPlain(QImage& target, int x, int y, const std::wstring& text, const QColor& color) const;
    void DrawScript(QImage& target, int x, int y, const std::wstring& text, const QColor& color,
                    const QColor& background = QColor()) const;
    int MissingGlyphs(const std::wstring& text) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
