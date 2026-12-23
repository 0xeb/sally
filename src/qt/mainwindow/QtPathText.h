// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/ui/PathTextRuns.h"

#include <QColor>

#include <string>
#include <vector>

class QImage;

namespace sally::qt
{
class QtGdiText;

void QtDrawPathText(const QtGdiText& font, QImage& target, int left, int y, const std::wstring& path,
                    const std::vector<PathTextPiece>& runs, const QColor& ink);
}
