// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtPathText.h"

#include "../platform/QtGdiText.h"

#include <QImage>

namespace sally::qt
{
void QtDrawPathText(const QtGdiText& font, QImage& target, int left, int y, const std::wstring& path,
                    const std::vector<PathTextPiece>& runs, const QColor& ink)
{
    const bool byName = PathTextHasRightToLeft(path);
    for (const PathTextPiece& run : runs)
    {
        const std::wstring part =
            run.ellipsis ? L"..." : path.substr(static_cast<size_t>(run.from), static_cast<size_t>(run.count));
        if (byName)
            font.DrawScript(target, left + run.x, y, part, ink);
        else
            font.DrawPlain(target, left + run.x, y, part, ink);
    }
}
}
