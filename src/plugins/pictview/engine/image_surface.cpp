// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "engine_support.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <new>
#include <utility>

namespace pictview
{

ImageError ImageError::Ok()
{
    return ImageError();
}

ImageError ImageError::Failure(ImageErrorCode code, HRESULT hr, const wchar_t* message)
{
    ImageError error;
    error.Code = code;
    error.Hr = hr;
    error.Win32Error = HRESULT_FACILITY(hr) == FACILITY_WIN32 ? HRESULT_CODE(hr) : ERROR_SUCCESS;
    if (message != nullptr)
        error.Message = message;
    return error;
}

CancellationToken::CancellationToken() = default;

CancellationToken::CancellationToken(std::shared_ptr<std::atomic_bool> state)
    : m_state(std::move(state))
{
}

bool CancellationToken::IsCancellationRequested() const
{
    return m_state != nullptr && m_state->load(std::memory_order_acquire);
}

CancellationSource::CancellationSource()
    : m_state(std::make_shared<std::atomic_bool>(false))
{
}

CancellationToken CancellationSource::Token() const
{
    return CancellationToken(m_state);
}

void CancellationSource::Cancel()
{
    m_state->store(true, std::memory_order_release);
}

namespace engine
{

ImageError MakeError(ImageErrorCode code, HRESULT hr, const wchar_t* message)
{
    return ImageError::Failure(code, hr, message);
}

ImageError CanceledError(const wchar_t* message)
{
    return MakeError(ImageErrorCode::Canceled, HRESULT_FROM_WIN32(ERROR_CANCELLED), message);
}

bool OrientationSwapsDimensions(uint16_t orientation)
{
    return orientation >= 5 && orientation <= 8;
}

bool OrientationNeedsTransform(uint16_t orientation)
{
    return orientation >= 2 && orientation <= 8;
}

void SourcePointForOrientation(uint16_t orientation,
                               uint32_t dstX,
                               uint32_t dstY,
                               uint32_t srcWidth,
                               uint32_t srcHeight,
                               uint32_t& srcX,
                               uint32_t& srcY)
{
    switch (orientation)
    {
    case 2:
        srcX = srcWidth - 1 - dstX;
        srcY = dstY;
        break;
    case 3:
        srcX = srcWidth - 1 - dstX;
        srcY = srcHeight - 1 - dstY;
        break;
    case 4:
        srcX = dstX;
        srcY = srcHeight - 1 - dstY;
        break;
    case 5:
        srcX = dstY;
        srcY = dstX;
        break;
    case 6:
        srcX = dstY;
        srcY = srcHeight - 1 - dstX;
        break;
    case 7:
        srcX = srcWidth - 1 - dstY;
        srcY = srcHeight - 1 - dstX;
        break;
    case 8:
        srcX = srcWidth - 1 - dstY;
        srcY = dstX;
        break;
    default:
        srcX = dstX;
        srcY = dstY;
        break;
    }
}

ImageError ApplyOrientation(ImageSurface& surface, const ImageFrameInfo& frameInfo)
{
    if (!frameInfo.HasOrientation || !OrientationNeedsTransform(frameInfo.Orientation))
        return ImageError::Ok();

    const uint32_t srcWidth = surface.Width;
    const uint32_t srcHeight = surface.Height;
    const uint32_t dstWidth = OrientationSwapsDimensions(frameInfo.Orientation) ? srcHeight : srcWidth;
    const uint32_t dstHeight = OrientationSwapsDimensions(frameInfo.Orientation) ? srcWidth : srcHeight;
    const uint32_t dstStride = dstWidth * 4u;
    const uint64_t dstBytes = static_cast<uint64_t>(dstStride) * dstHeight;

    std::vector<uint8_t> transformed;
    try
    {
        transformed.resize(static_cast<size_t>(dstBytes));
    }
    catch (const std::bad_alloc&)
    {
        return MakeError(ImageErrorCode::OutOfMemory, E_OUTOFMEMORY, L"Unable to allocate oriented image buffer.");
    }

    for (uint32_t y = 0; y < dstHeight; ++y)
    {
        for (uint32_t x = 0; x < dstWidth; ++x)
        {
            uint32_t srcX = 0;
            uint32_t srcY = 0;
            SourcePointForOrientation(frameInfo.Orientation, x, y, srcWidth, srcHeight, srcX, srcY);

            const uint8_t* src = surface.Pixels.data() + static_cast<size_t>(srcY) * surface.Stride + static_cast<size_t>(srcX) * 4u;
            uint8_t* dst = transformed.data() + static_cast<size_t>(y) * dstStride + static_cast<size_t>(x) * 4u;
            dst[0] = src[0];
            dst[1] = src[1];
            dst[2] = src[2];
            dst[3] = src[3];
        }
    }

    surface.Width = dstWidth;
    surface.Height = dstHeight;
    surface.Stride = dstStride;
    surface.Pixels = std::move(transformed);
    return ImageError::Ok();
}

ImageError CheckDecodeLimits(uint32_t width, uint32_t height, const DecodeLimits& limits)
{
    if (width == 0 || height == 0)
        return MakeError(ImageErrorCode::DecodeFailed, BadImageResult, L"Image dimensions are invalid.");

    if (width > limits.MaxWidth || height > limits.MaxHeight)
        return MakeError(ImageErrorCode::SizeLimitExceeded, HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE), L"Image dimensions exceed the configured decode limit.");

    uint64_t pixels = static_cast<uint64_t>(width) * static_cast<uint64_t>(height);
    if (pixels > limits.MaxPixels)
        return MakeError(ImageErrorCode::SizeLimitExceeded, HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE), L"Image pixel count exceeds the configured decode limit.");

    uint64_t stride = static_cast<uint64_t>(width) * 4ull;
    uint64_t bytes = stride * static_cast<uint64_t>(height);
    if (stride > (std::numeric_limits<uint32_t>::max)() || bytes > limits.MaxBytes || bytes > (std::numeric_limits<uint32_t>::max)())
        return MakeError(ImageErrorCode::SizeLimitExceeded, HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE), L"Decoded image buffer exceeds the configured byte limit.");

    return ImageError::Ok();
}

void FitWithinBounds(uint32_t sourceWidth,
                     uint32_t sourceHeight,
                     uint32_t maxWidth,
                     uint32_t maxHeight,
                     uint32_t& targetWidth,
                     uint32_t& targetHeight)
{
    targetWidth = sourceWidth;
    targetHeight = sourceHeight;

    if (targetWidth == 0 || targetHeight == 0 || maxWidth == 0 || maxHeight == 0)
        return;

    if (targetWidth > maxWidth)
    {
        targetHeight = static_cast<uint32_t>((static_cast<uint64_t>(targetHeight) * maxWidth + targetWidth / 2u) / targetWidth);
        targetWidth = maxWidth;
        if (targetHeight == 0)
            targetHeight = 1;
    }

    if (targetHeight > maxHeight)
    {
        targetWidth = static_cast<uint32_t>((static_cast<uint64_t>(targetWidth) * maxHeight + targetHeight / 2u) / targetHeight);
        targetHeight = maxHeight;
        if (targetWidth == 0)
            targetWidth = 1;
    }
}

ImageError ValidateSaveSurface(const ImageSurface& surface)
{
    if (surface.Format != ImageSurfaceFormat::Bgra32 || surface.Width == 0 || surface.Height == 0)
        return MakeError(ImageErrorCode::InvalidArgument, E_INVALIDARG, L"Image surface is invalid.");

    if (surface.Stride < surface.Width * 4u)
        return MakeError(ImageErrorCode::InvalidArgument, E_INVALIDARG, L"Image surface stride is invalid.");

    const uint64_t bytes = static_cast<uint64_t>(surface.Stride) * surface.Height;
    if (bytes > surface.Pixels.size())
        return MakeError(ImageErrorCode::InvalidArgument, E_INVALIDARG, L"Image surface buffer is incomplete.");

    if (surface.Stride > (std::numeric_limits<uint32_t>::max)() ||
        bytes > (std::numeric_limits<uint32_t>::max)())
    {
        return MakeError(ImageErrorCode::SizeLimitExceeded, HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE), L"Image surface is too large to encode.");
    }

    return ImageError::Ok();
}

}

using namespace engine;

namespace
{

ImageError ValidateTransformSurface(const ImageSurface& surface)
{
    if (surface.Format != ImageSurfaceFormat::Bgra32 || surface.Width == 0 || surface.Height == 0)
        return MakeError(ImageErrorCode::InvalidArgument, E_INVALIDARG, L"Image surface is invalid.");

    const uint64_t sourceStride = static_cast<uint64_t>(surface.Width) * 4ull;
    if (sourceStride > (std::numeric_limits<uint32_t>::max)() || surface.Stride < sourceStride)
        return MakeError(ImageErrorCode::InvalidArgument, E_INVALIDARG, L"Image surface stride is invalid.");

    const uint64_t bytes = static_cast<uint64_t>(surface.Stride) * surface.Height;
    if (bytes > surface.Pixels.size())
        return MakeError(ImageErrorCode::InvalidArgument, E_INVALIDARG, L"Image surface buffer is incomplete.");

    const uint64_t sameStride = static_cast<uint64_t>(surface.Width) * 4ull;
    const uint64_t sameBytes = sameStride * surface.Height;
    const uint64_t dstStride = static_cast<uint64_t>(surface.Height) * 4ull;
    const uint64_t rotateBytes = dstStride * surface.Width;
    if (sameStride > (std::numeric_limits<uint32_t>::max)() ||
        sameBytes > (std::numeric_limits<size_t>::max)() ||
        dstStride > (std::numeric_limits<uint32_t>::max)() ||
        rotateBytes > (std::numeric_limits<size_t>::max)())
    {
        return MakeError(ImageErrorCode::SizeLimitExceeded, HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE), L"Transformed image surface is too large.");
    }

    return ImageError::Ok();
}

void SourcePointForTransform(ImageSurfaceTransform transform,
                             uint32_t dstX,
                             uint32_t dstY,
                             uint32_t srcWidth,
                             uint32_t srcHeight,
                             uint32_t& srcX,
                             uint32_t& srcY)
{
    switch (transform)
    {
    case ImageSurfaceTransform::Rotate90Clockwise:
        srcX = dstY;
        srcY = srcHeight - 1 - dstX;
        break;
    case ImageSurfaceTransform::Rotate90CounterClockwise:
        srcX = srcWidth - 1 - dstY;
        srcY = dstX;
        break;
    case ImageSurfaceTransform::Rotate180:
        srcX = srcWidth - 1 - dstX;
        srcY = srcHeight - 1 - dstY;
        break;
    case ImageSurfaceTransform::FlipHorizontal:
        srcX = srcWidth - 1 - dstX;
        srcY = dstY;
        break;
    case ImageSurfaceTransform::FlipVertical:
        srcX = dstX;
        srcY = srcHeight - 1 - dstY;
        break;
    default:
        srcX = dstX;
        srcY = dstY;
        break;
    }
}

}

ImageDocument::ImageDocument(std::unique_ptr<ImageFrameSource> source, ImageMetadata metadata)
    : m_source(std::move(source)), m_metadata(std::move(metadata))
{
}

ImageDocument::ImageDocument(ImageDocument&&) noexcept = default;
ImageDocument& ImageDocument::operator=(ImageDocument&&) noexcept = default;
ImageDocument::~ImageDocument() = default;

OpenDocumentResult ImageEngine::MakeDocument(std::unique_ptr<ImageFrameSource> source, ImageMetadata metadata)
{
    OpenDocumentResult result;
    result.Document.reset(new ImageDocument(std::move(source), std::move(metadata)));
    return result;
}

DecodeFrameResult ImageDocument::DecodeFrame(uint32_t frameIndex,
                                             const DecodeOptions& options,
                                             const CancellationToken& cancellation) const
{
    DecodeFrameResult result;
    if (cancellation.IsCancellationRequested())
    {
        result.Error = CanceledError(L"Image decode was canceled.");
        return result;
    }

    if (frameIndex >= m_metadata.Frames.size())
    {
        result.Error = MakeError(ImageErrorCode::FrameOutOfRange, E_INVALIDARG, L"Requested image frame does not exist.");
        return result;
    }

    const ImageFrameInfo& frameInfo = m_metadata.Frames[frameIndex];
    result.Error = CheckDecodeLimits(frameInfo.Width, frameInfo.Height, options.Limits);
    if (!result.Error.Succeeded())
        return result;
    return m_source->Decode(frameIndex, frameInfo, options, cancellation);
}

DecodeFrameResult ImageDocument::DecodeFrameThumbnail(uint32_t frameIndex,
                                                      uint32_t maxWidth,
                                                      uint32_t maxHeight,
                                                      const DecodeOptions& options,
                                                      const CancellationToken& cancellation) const
{
    return DecodeFrameThumbnail(frameIndex, maxWidth, maxHeight, ThumbnailDecodeOptions(), options, cancellation);
}

DecodeFrameResult ImageDocument::DecodeFrameThumbnail(uint32_t frameIndex,
                                                      uint32_t maxWidth,
                                                      uint32_t maxHeight,
                                                      const ThumbnailDecodeOptions& thumbnailOptions,
                                                      const DecodeOptions& options,
                                                      const CancellationToken& cancellation) const
{
    DecodeFrameResult result;
    if (cancellation.IsCancellationRequested())
    {
        result.Error = CanceledError(L"Image decode was canceled.");
        return result;
    }

    if (maxWidth == 0 || maxHeight == 0)
    {
        result.Error = MakeError(ImageErrorCode::InvalidArgument, E_INVALIDARG, L"Thumbnail bounds are invalid.");
        return result;
    }

    if (frameIndex >= m_metadata.Frames.size())
    {
        result.Error = MakeError(ImageErrorCode::FrameOutOfRange, E_INVALIDARG, L"Requested image frame does not exist.");
        return result;
    }
    return m_source->DecodeThumbnail(frameIndex, m_metadata.Frames[frameIndex], maxWidth, maxHeight, thumbnailOptions, options,
                                     cancellation);
}

TransformSurfaceResult TransformSurface(const ImageSurface& surface, ImageSurfaceTransform transform)
{
    TransformSurfaceResult result;
    result.Error = ValidateTransformSurface(surface);
    if (!result.Error.Succeeded())
        return result;

    const bool swapsDimensions = transform == ImageSurfaceTransform::Rotate90Clockwise ||
                                 transform == ImageSurfaceTransform::Rotate90CounterClockwise;
    result.Surface.Width = swapsDimensions ? surface.Height : surface.Width;
    result.Surface.Height = swapsDimensions ? surface.Width : surface.Height;
    result.Surface.Stride = result.Surface.Width * 4u;
    result.Surface.Format = ImageSurfaceFormat::Bgra32;

    const uint64_t byteCount = static_cast<uint64_t>(result.Surface.Stride) * result.Surface.Height;
    try
    {
        result.Surface.Pixels.resize(static_cast<size_t>(byteCount));
    }
    catch (const std::bad_alloc&)
    {
        result.Error = MakeError(ImageErrorCode::OutOfMemory, E_OUTOFMEMORY, L"Unable to allocate transformed image buffer.");
        return result;
    }

    for (uint32_t y = 0; y < result.Surface.Height; ++y)
    {
        for (uint32_t x = 0; x < result.Surface.Width; ++x)
        {
            uint32_t srcX = 0;
            uint32_t srcY = 0;
            SourcePointForTransform(transform, x, y, surface.Width, surface.Height, srcX, srcY);

            const uint8_t* src = surface.Pixels.data() + static_cast<size_t>(srcY) * surface.Stride + static_cast<size_t>(srcX) * 4u;
            uint8_t* dst = result.Surface.Pixels.data() + static_cast<size_t>(y) * result.Surface.Stride + static_cast<size_t>(x) * 4u;
            dst[0] = src[0];
            dst[1] = src[1];
            dst[2] = src[2];
            dst[3] = src[3];
        }
    }

    result.Error = ImageError::Ok();
    return result;
}

CropSurfaceResult CropSurface(const ImageSurface& surface,
                              uint32_t left,
                              uint32_t top,
                              uint32_t width,
                              uint32_t height)
{
    CropSurfaceResult result;
    result.Error = ValidateTransformSurface(surface);
    if (!result.Error.Succeeded())
        return result;

    if (width == 0 || height == 0 ||
        left >= surface.Width || top >= surface.Height ||
        width > surface.Width - left || height > surface.Height - top)
    {
        result.Error = MakeError(ImageErrorCode::InvalidArgument, E_INVALIDARG, L"Crop rectangle is outside the image surface.");
        return result;
    }

    const uint64_t stride = static_cast<uint64_t>(width) * 4ull;
    const uint64_t byteCount = stride * height;
    if (stride > (std::numeric_limits<uint32_t>::max)() ||
        byteCount > (std::numeric_limits<size_t>::max)())
    {
        result.Error = MakeError(ImageErrorCode::SizeLimitExceeded, HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE), L"Cropped image surface is too large.");
        return result;
    }

    result.Surface.Width = width;
    result.Surface.Height = height;
    result.Surface.Stride = static_cast<uint32_t>(stride);
    result.Surface.Format = ImageSurfaceFormat::Bgra32;

    try
    {
        result.Surface.Pixels.resize(static_cast<size_t>(byteCount));
    }
    catch (const std::bad_alloc&)
    {
        result.Error = MakeError(ImageErrorCode::OutOfMemory, E_OUTOFMEMORY, L"Unable to allocate cropped image buffer.");
        return result;
    }

    const size_t rowBytes = static_cast<size_t>(width) * 4u;
    for (uint32_t y = 0; y < height; ++y)
    {
        const uint8_t* src = surface.Pixels.data() +
                             static_cast<size_t>(top + y) * surface.Stride +
                             static_cast<size_t>(left) * 4u;
        uint8_t* dst = result.Surface.Pixels.data() +
                       static_cast<size_t>(y) * result.Surface.Stride;
        std::copy_n(src, rowBytes, dst);
    }

    result.Error = ImageError::Ok();
    return result;
}

ImageHistogramResult ComputeSurfaceHistogram(const ImageSurface& surface)
{
    ImageHistogramResult result;
    result.Error = ValidateTransformSurface(surface);
    if (!result.Error.Succeeded())
        return result;

    result.Histogram.PixelCount = static_cast<uint64_t>(surface.Width) * surface.Height;

    for (uint32_t y = 0; y < surface.Height; ++y)
    {
        const uint8_t* row = surface.Pixels.data() + static_cast<size_t>(y) * surface.Stride;
        for (uint32_t x = 0; x < surface.Width; ++x)
        {
            const uint8_t* pixel = row + static_cast<size_t>(x) * 4u;
            const uint32_t blue = pixel[0];
            const uint32_t green = pixel[1];
            const uint32_t red = pixel[2];
            const uint32_t luminosity = (299u * red + 587u * green + 114u * blue) / 1000u;

            ++result.Histogram.Blue[blue];
            ++result.Histogram.Green[green];
            ++result.Histogram.Red[red];
            ++result.Histogram.Luminosity[luminosity];
            ++result.Histogram.Rgb[red];
            ++result.Histogram.Rgb[green];
            ++result.Histogram.Rgb[blue];
        }
    }

    for (uint64_t& bucket : result.Histogram.Rgb)
        bucket /= 3u;

    for (size_t i = 0; i < result.Histogram.Luminosity.size(); ++i)
    {
        result.Histogram.MaxBucketCount = std::max(result.Histogram.MaxBucketCount, result.Histogram.Luminosity[i]);
        result.Histogram.MaxBucketCount = std::max(result.Histogram.MaxBucketCount, result.Histogram.Red[i]);
        result.Histogram.MaxBucketCount = std::max(result.Histogram.MaxBucketCount, result.Histogram.Green[i]);
        result.Histogram.MaxBucketCount = std::max(result.Histogram.MaxBucketCount, result.Histogram.Blue[i]);
        result.Histogram.MaxBucketCount = std::max(result.Histogram.MaxBucketCount, result.Histogram.Rgb[i]);
    }

    result.Error = ImageError::Ok();
    return result;
}

bool UnpackPaletteIndices(const uint8_t* packed, uint32_t stride, uint32_t width, uint32_t height, uint32_t bitsPerPixel,
                          std::vector<uint8_t>& indices)
{
    indices.clear();
    if (packed == nullptr || (bitsPerPixel != 1 && bitsPerPixel != 2 && bitsPerPixel != 4 && bitsPerPixel != 8) ||
        static_cast<uint64_t>(stride) * 8 < static_cast<uint64_t>(width) * bitsPerPixel)
        return false;
    indices.resize(static_cast<size_t>(width) * height);
    const unsigned mask = (1u << bitsPerPixel) - 1u;
    for (uint32_t y = 0; y < height; ++y)
    {
        const uint8_t* row = packed + static_cast<size_t>(stride) * y;
        uint8_t* out = indices.data() + static_cast<size_t>(width) * y;
        for (uint32_t x = 0; x < width; ++x)
        {
            const uint64_t bit = static_cast<uint64_t>(x) * bitsPerPixel;
            const unsigned shift = 8u - bitsPerPixel - static_cast<unsigned>(bit % 8);
            out[x] = static_cast<uint8_t>((row[bit / 8] >> shift) & mask);
        }
    }
    return true;
}

uint32_t DecodeBandRows(uint32_t stride, uint32_t height)
{
    constexpr uint64_t BandBytes = 8ull * 1024ull * 1024ull;
    if (stride == 0)
        return std::max(1u, height);
    const uint64_t rows = std::max<uint64_t>(1, BandBytes / stride);
    return static_cast<uint32_t>(std::min<uint64_t>(rows, std::max(1u, height)));
}

std::wstring DecodeCommentBytes(const char* bytes)
{
    std::wstring text;
    if (bytes == nullptr)
        return text;
    const unsigned char* const begin = reinterpret_cast<const unsigned char*>(bytes);
    const size_t length = strnlen(bytes, 1u << 20);

    bool utf8 = true;
    for (size_t i = 0; i < length && utf8;)
    {
        const unsigned lead = begin[i];
        size_t count = 0;
        uint32_t code = 0;
        uint32_t minimum = 0;
        if (lead < 0x80)
            count = 0, code = lead;
        else if (lead >= 0xC2 && lead <= 0xDF)
            count = 1, code = lead & 0x1F, minimum = 0x80;
        else if (lead >= 0xE0 && lead <= 0xEF)
            count = 2, code = lead & 0x0F, minimum = 0x800;
        else if (lead >= 0xF0 && lead <= 0xF4)
            count = 3, code = lead & 0x07, minimum = 0x10000;
        else
        {
            utf8 = false;
            break;
        }
        for (size_t k = 1; k <= count; ++k)
        {
            if (i + k >= length || (begin[i + k] & 0xC0) != 0x80)
            {
                utf8 = false;
                break;
            }
            code = (code << 6) | (begin[i + k] & 0x3F);
        }
        if (!utf8 || code < minimum || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF))
        {
            utf8 = false;
            break;
        }
        if (sizeof(wchar_t) == 2 && code >= 0x10000)
        {
            code -= 0x10000;
            text.push_back(static_cast<wchar_t>(0xD800 + (code >> 10)));
            text.push_back(static_cast<wchar_t>(0xDC00 + (code & 0x3FF)));
        }
        else
        {
            text.push_back(static_cast<wchar_t>(code));
        }
        i += count + 1;
    }
    if (utf8)
        return text;

    text.assign(begin, begin + length);
    return text;
}

bool ResetAnimationCanvas(AnimationCanvas& canvas, uint32_t width, uint32_t height)
{
    canvas = AnimationCanvas();
    if (width == 0 || height == 0)
        return false;
    try
    {
        canvas.Surface.Width = width;
        canvas.Surface.Height = height;
        canvas.Surface.Stride = width * 4u;
        canvas.Surface.Pixels.assign(static_cast<size_t>(canvas.Surface.Stride) * height, 0);
    }
    catch (const std::bad_alloc&)
    {
        canvas = AnimationCanvas();
        return false;
    }
    return true;
}

namespace
{

RECT ClipToCanvas(const ImageSurface& canvas, int left, int top, uint32_t width, uint32_t height)
{
    RECT rect = {};
    rect.left = (std::max)(0, left);
    rect.top = (std::max)(0, top);
    rect.right = static_cast<LONG>((std::min)(static_cast<long long>(canvas.Width), static_cast<long long>(left) + width));
    rect.bottom = static_cast<LONG>((std::min)(static_cast<long long>(canvas.Height), static_cast<long long>(top) + height));
    if (rect.right < rect.left)
        rect.right = rect.left;
    if (rect.bottom < rect.top)
        rect.bottom = rect.top;
    return rect;
}

}

void ComposeAnimationFrame(AnimationCanvas& canvas, const ImageSurface& frame, int left, int top, uint8_t disposal)
{
    ImageSurface& target = canvas.Surface;
    if (target.Pixels.empty())
        return;

    if (canvas.HasFrame && (canvas.LastDisposal == 2 || canvas.LastDisposal == 3))
    {
        const RECT& r = canvas.LastFrameRect;
        const bool restore = canvas.LastDisposal == 3 && canvas.BeforeLastFrame.Pixels.size() == target.Pixels.size();
        for (LONG y = r.top; y < r.bottom; ++y)
        {
            uint8_t* row = target.Pixels.data() + static_cast<size_t>(y) * target.Stride + static_cast<size_t>(r.left) * 4u;
            const size_t bytes = static_cast<size_t>(r.right - r.left) * 4u;
            if (restore)
                memcpy(row, canvas.BeforeLastFrame.Pixels.data() + (row - target.Pixels.data()), bytes);
            else
                memset(row, 0, bytes);
        }
    }

    canvas.BeforeLastFrame = disposal == 3 ? target : ImageSurface();

    const RECT r = ClipToCanvas(target, left, top, frame.Width, frame.Height);
    for (LONG y = r.top; y < r.bottom; ++y)
    {
        const uint8_t* source = frame.Pixels.data() + static_cast<size_t>(y - top) * frame.Stride + static_cast<size_t>(r.left - left) * 4u;
        uint8_t* destination = target.Pixels.data() + static_cast<size_t>(y) * target.Stride + static_cast<size_t>(r.left) * 4u;
        for (LONG x = r.left; x < r.right; ++x, source += 4, destination += 4)
        {
            const uint8_t alpha = source[3];
            if (alpha == 255)
            {
                memcpy(destination, source, 4);
            }
            else if (alpha != 0)
            {
                for (int c = 0; c < 3; ++c)
                    destination[c] = static_cast<uint8_t>((source[c] * alpha + destination[c] * (255 - alpha)) / 255);
                destination[3] = static_cast<uint8_t>(alpha + destination[3] * (255 - alpha) / 255);
            }
        }
    }

    canvas.LastFrameRect = r;
    canvas.LastDisposal = disposal;
    canvas.HasFrame = true;
}

ImageError ComposeDocumentFrame(const ImageDocument& document, uint32_t index, AnimationCanvas& canvas)
{
    const ImageMetadata& metadata = document.Metadata();
    if (index >= metadata.Frames.size())
        return MakeError(ImageErrorCode::FrameOutOfRange, E_INVALIDARG, L"Requested image frame does not exist.");

    if (index == 0 || canvas.Surface.Pixels.empty())
    {
        const uint32_t width = metadata.CanvasWidth != 0 ? metadata.CanvasWidth : metadata.Frames[0].Width;
        const uint32_t height = metadata.CanvasHeight != 0 ? metadata.CanvasHeight : metadata.Frames[0].Height;
        if (ImageError limited = CheckDecodeLimits(width, height, DecodeLimits()); !limited.Succeeded())
            return limited;
        if (!ResetAnimationCanvas(canvas, width, height))
            return MakeError(ImageErrorCode::OutOfMemory, E_OUTOFMEMORY, L"Unable to allocate the animation canvas.");
    }

    DecodeOptions options;
    options.ApplyOrientation = false;
    DecodeFrameResult decoded = document.DecodeFrame(index, options);
    if (!decoded.Succeeded())
        return decoded.Error;
    const ImageFrameInfo& info = metadata.Frames[index];
    ComposeAnimationFrame(canvas, decoded.Surface, static_cast<int>(info.OffsetLeft), static_cast<int>(info.OffsetTop),
                          info.HasGifDisposal ? info.GifDisposal : 0);
    return ImageError::Ok();
}

}
