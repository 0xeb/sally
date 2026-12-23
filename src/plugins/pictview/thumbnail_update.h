// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace pictview
{

class ImageEngine;

enum class ThumbnailUpdateQuestion
{
    OpenFailed,
    NotJpeg,
    NoExif,
    ReadOnly,
    WriteFailed,
};

enum class ThumbnailUpdateAnswer
{
    Yes,
    All,
    Skip,
    SkipAll,
    Cancel,
};

struct ThumbnailUpdateHost
{
    std::function<ThumbnailUpdateAnswer(ThumbnailUpdateQuestion question, const std::wstring& path, const std::wstring& detail)> Ask;
    std::function<bool(size_t index, size_t count, const std::wstring& path)> Progress;
    std::function<void(const std::wstring& directory)> PathChanged;
};

struct ThumbnailUpdateSummary
{
    size_t Total = 0;
    size_t Updated = 0;
    bool Canceled = false;
};

constexpr uint32_t UpdatedThumbnailWidth = 160;
constexpr uint32_t UpdatedThumbnailHeight = 120;

std::vector<uint8_t> MakeJpegThumbnail(const ImageEngine& engine, const std::vector<uint8_t>& file, bool& isJpeg,
                                       std::wstring& error);

ThumbnailUpdateSummary UpdateJpegThumbnails(const std::vector<std::wstring>& paths, const ThumbnailUpdateHost& host);

}
