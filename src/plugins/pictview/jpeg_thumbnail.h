// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace pictview
{

enum class JpegThumbnailKind
{
    NotJpeg,
    Exif,
    NoExif,
};

enum class JpegRewriteStatus
{
    Ok,
    NotJpeg,
    Corrupt,
    TooLarge,
};

JpegThumbnailKind ClassifyJpegForThumbnail(const std::vector<uint8_t>& file);

JpegRewriteStatus ReplaceExifThumbnail(const std::vector<uint8_t>& file, const std::vector<uint8_t>& thumbnail,
                                       std::vector<uint8_t>& out);
JpegRewriteStatus InsertJfxxThumbnail(const std::vector<uint8_t>& file, const std::vector<uint8_t>& thumbnail,
                                      std::vector<uint8_t>& out);

bool StripJpegApplicationSegments(const std::vector<uint8_t>& jpeg, std::vector<uint8_t>& out);

std::vector<uint8_t> ExifThumbnailBytes(const std::vector<uint8_t>& file);
std::vector<uint8_t> JfxxThumbnailBytes(const std::vector<uint8_t>& file);
size_t JpegScanOffset(const std::vector<uint8_t>& file);

}
