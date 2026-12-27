// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "image_engine.h"

namespace pictview
{
namespace engine
{

constexpr HRESULT BadImageResult = static_cast<HRESULT>(0x88982F60L);

ImageError MakeError(ImageErrorCode code, HRESULT hr, const wchar_t* message);
ImageError CanceledError(const wchar_t* message);

bool OrientationSwapsDimensions(uint16_t orientation);
bool OrientationNeedsTransform(uint16_t orientation);
ImageError ApplyOrientation(ImageSurface& surface, const ImageFrameInfo& frameInfo);

ImageError CheckDecodeLimits(uint32_t width, uint32_t height, const DecodeLimits& limits);
void FitWithinBounds(uint32_t sourceWidth, uint32_t sourceHeight, uint32_t maxWidth, uint32_t maxHeight, uint32_t& targetWidth,
                     uint32_t& targetHeight);
ImageError ValidateSaveSurface(const ImageSurface& surface);

void TrimMetadataValue(std::wstring& value);
std::wstring ExifTagDisplayName(const std::wstring& group, uint16_t tag);
std::wstring FormatRational(uint64_t packed, bool isSigned);
std::wstring FormatExifBytes(uint16_t tag, const uint8_t* bytes, size_t count);

template <typename T, typename Format>
std::wstring JoinVector(const T* values, size_t count, Format format)
{
    constexpr size_t maximumShown = 32;
    std::wstring text;
    for (size_t i = 0; i < count && i < maximumShown; ++i)
    {
        if (i != 0)
            text += L", ";
        text += format(values[i]);
    }
    if (count > maximumShown)
        text += L", ...";
    return text;
}

}
}
