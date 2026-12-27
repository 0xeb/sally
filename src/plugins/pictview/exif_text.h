// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

#include "engine/image_engine.h"

namespace pictview
{

std::wstring ExifTagTitle(const ImageExifEntry& entry);
std::wstring ExifValueText(const ImageExifEntry& entry);

}
