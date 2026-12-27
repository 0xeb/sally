// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <atomic>
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace pictview
{

enum class ImageErrorCode
{
    Ok,
    InvalidArgument,
    ComInitializationFailed,
    WicFactoryFailed,
    OpenFailed,
    UnsupportedFormat,
    MetadataFailed,
    FrameOutOfRange,
    SizeLimitExceeded,
    Canceled,
    OutOfMemory,
    DecodeFailed,
    SaveFailed,
};

struct ImageError
{
    ImageErrorCode Code = ImageErrorCode::Ok;
    HRESULT Hr = S_OK;
    DWORD Win32Error = ERROR_SUCCESS;
    std::wstring Message;

    bool Succeeded() const { return Code == ImageErrorCode::Ok; }
    static ImageError Ok();
    static ImageError Failure(ImageErrorCode code, HRESULT hr, const wchar_t* message);
};

class CancellationToken
{
public:
    CancellationToken();
    bool IsCancellationRequested() const;

private:
    friend class CancellationSource;
    explicit CancellationToken(std::shared_ptr<std::atomic_bool> state);
    std::shared_ptr<std::atomic_bool> m_state;
};

class CancellationSource
{
public:
    CancellationSource();
    CancellationToken Token() const;
    void Cancel();

private:
    std::shared_ptr<std::atomic_bool> m_state;
};

struct DecodeLimits
{
    uint32_t MaxWidth = 100000;
    uint32_t MaxHeight = 100000;
    uint64_t MaxPixels = 200000000;
    uint64_t MaxBytes = 768ull * 1024ull * 1024ull;
};

struct DecodeOptions
{
    DecodeLimits Limits;
    bool ApplyOrientation = true;
    std::function<void(uint32_t percent)> Progress;
    bool KeepPaletteIndices = false;
};

uint32_t DecodeBandRows(uint32_t stride, uint32_t height);

enum class ImageSurfaceFormat
{
    Bgra32,
};

struct ImageSurface
{
    uint32_t Width = 0;
    uint32_t Height = 0;
    uint32_t Stride = 0;
    ImageSurfaceFormat Format = ImageSurfaceFormat::Bgra32;
    std::vector<uint8_t> Pixels;
    std::vector<uint8_t> PaletteIndices;
};

bool UnpackPaletteIndices(const uint8_t* packed, uint32_t stride, uint32_t width, uint32_t height, uint32_t bitsPerPixel,
                          std::vector<uint8_t>& indices);

enum class ImageSurfaceTransform
{
    Rotate90Clockwise,
    Rotate90CounterClockwise,
    Rotate180,
    FlipHorizontal,
    FlipVertical,
};

struct TransformSurfaceResult
{
    ImageSurface Surface;
    ImageError Error;

    bool Succeeded() const { return Error.Succeeded(); }
};

TransformSurfaceResult TransformSurface(const ImageSurface& surface, ImageSurfaceTransform transform);

struct CropSurfaceResult
{
    ImageSurface Surface;
    ImageError Error;

    bool Succeeded() const { return Error.Succeeded(); }
};

CropSurfaceResult CropSurface(const ImageSurface& surface,
                              uint32_t left,
                              uint32_t top,
                              uint32_t width,
                              uint32_t height);

struct ImageHistogram
{
    std::array<uint64_t, 256> Luminosity = {};
    std::array<uint64_t, 256> Red = {};
    std::array<uint64_t, 256> Green = {};
    std::array<uint64_t, 256> Blue = {};
    std::array<uint64_t, 256> Rgb = {};
    uint64_t PixelCount = 0;
    uint64_t MaxBucketCount = 0;
};

struct ImageHistogramResult
{
    ImageHistogram Histogram;
    ImageError Error;

    bool Succeeded() const { return Error.Succeeded(); }
};

ImageHistogramResult ComputeSurfaceHistogram(const ImageSurface& surface);

struct ImageExifEntry
{
    uint16_t Tag = 0;
    std::wstring Group;
    std::wstring Name;
    std::wstring Value;
    bool HasNumber = false;
    int64_t Number = 0;
};

enum class ImagePixelFormat
{
    Unknown,
    Indexed,
    Bgr555,
    Cmyk,
    Other,
};

enum class ImageContainer
{
    Unknown,
    Bmp,
    Gif,
    Ico,
    Jpeg,
    Png,
    Tiff,
    JpegXr,
    Dds,
    Webp,
    Other,
};

struct ImageFrameInfo
{
    uint32_t Width = 0;
    uint32_t Height = 0;
    double DpiX = 0.0;
    double DpiY = 0.0;
    ImagePixelFormat PixelFormat = ImagePixelFormat::Unknown;
    uint32_t BitsPerPixel = 0;
    uint32_t ChannelCount = 0;
    bool HasOrientation = false;
    uint16_t Orientation = 1;
    bool HasAnimationDelay = false;
    uint32_t AnimationDelayMilliseconds = 0;
    bool HasGifDisposal = false;
    uint8_t GifDisposal = 0;
    uint32_t OffsetLeft = 0;
    uint32_t OffsetTop = 0;
    std::vector<ImageExifEntry> Exif;
    std::wstring Comment;
};

std::wstring DecodeCommentBytes(const char* bytes);

struct ImageMetadataEntry
{
    std::wstring Name;
    std::wstring Value;
};

struct ImageMetadata
{
    ImageContainer ContainerFormat = ImageContainer::Unknown;
    std::wstring ContainerName;
    std::vector<ImageFrameInfo> Frames;
    std::vector<ImageMetadataEntry> Details;
    std::vector<ImageExifEntry> Exif;
    uint32_t CanvasWidth = 0;
    uint32_t CanvasHeight = 0;

    uint32_t FrameCount() const { return static_cast<uint32_t>(Frames.size()); }
};

class ImageDocument;

struct OpenDocumentResult
{
    std::unique_ptr<ImageDocument> Document;
    ImageError Error;

    bool Succeeded() const { return Error.Succeeded() && Document != nullptr; }
};

struct DecodeFrameResult
{
    ImageSurface Surface;
    ImageError Error;
    enum class SourceKind
    {
        FullFrame,
        EmbeddedThumbnail,
        DecoderPreview,
    };
    SourceKind Source = SourceKind::FullFrame;

    bool Succeeded() const { return Error.Succeeded(); }
};

struct ThumbnailDecodeOptions
{
    bool UseEmbeddedThumbnailSources = true;
};

enum class ImageSaveFormat
{
    Png,
    Jpeg,
    Bmp,
    Tiff,
    Gif,
};

enum class ImageJpegSubsampling
{
    Default,
    OneToOneOne,
    TwoToOneOne,
};

enum class ImageTiffCompression
{
    Default,
    None,
    Lzw,
    Zip,
};

struct SaveOptions
{
    ImageSaveFormat Format = ImageSaveFormat::Png;
    float JpegQuality = 0.90f;
    ImageJpegSubsampling JpegSubsampling = ImageJpegSubsampling::Default;
    ImageTiffCompression TiffCompression = ImageTiffCompression::Default;
    double DpiX = 96.0;
    double DpiY = 96.0;
};

struct SaveImageResult
{
    ImageError Error;

    bool Succeeded() const { return Error.Succeeded(); }
};

class ImageFrameSource
{
public:
    virtual ~ImageFrameSource() = default;
    virtual DecodeFrameResult Decode(uint32_t frameIndex, const ImageFrameInfo& frameInfo, const DecodeOptions& options,
                                     const CancellationToken& cancellation) = 0;
    virtual DecodeFrameResult DecodeThumbnail(uint32_t frameIndex, const ImageFrameInfo& frameInfo, uint32_t maxWidth,
                                              uint32_t maxHeight, const ThumbnailDecodeOptions& thumbnailOptions,
                                              const DecodeOptions& options, const CancellationToken& cancellation) = 0;
};

class ImageDocument
{
public:
    ImageDocument(ImageDocument&&) noexcept;
    ImageDocument& operator=(ImageDocument&&) noexcept;
    ~ImageDocument();

    const ImageMetadata& Metadata() const { return m_metadata; }
    DecodeFrameResult DecodeFrame(uint32_t frameIndex,
                                  const DecodeOptions& options = DecodeOptions(),
                                  const CancellationToken& cancellation = CancellationToken()) const;
    DecodeFrameResult DecodeFrameThumbnail(uint32_t frameIndex,
                                           uint32_t maxWidth,
                                           uint32_t maxHeight,
                                           const DecodeOptions& options = DecodeOptions(),
                                           const CancellationToken& cancellation = CancellationToken()) const;
    DecodeFrameResult DecodeFrameThumbnail(uint32_t frameIndex,
                                           uint32_t maxWidth,
                                           uint32_t maxHeight,
                                           const ThumbnailDecodeOptions& thumbnailOptions,
                                           const DecodeOptions& options = DecodeOptions(),
                                           const CancellationToken& cancellation = CancellationToken()) const;

private:
    friend class ImageEngine;

    ImageDocument(std::unique_ptr<ImageFrameSource> source, ImageMetadata metadata);

    std::unique_ptr<ImageFrameSource> m_source;
    ImageMetadata m_metadata;
};

struct AnimationCanvas
{
    ImageSurface Surface;
    RECT LastFrameRect = {};
    uint8_t LastDisposal = 0;
    ImageSurface BeforeLastFrame;
    bool HasFrame = false;
};

bool ResetAnimationCanvas(AnimationCanvas& canvas, uint32_t width, uint32_t height);
void ComposeAnimationFrame(AnimationCanvas& canvas, const ImageSurface& frame, int left, int top, uint8_t disposal);
ImageError ComposeDocumentFrame(const ImageDocument& document, uint32_t index, AnimationCanvas& canvas);

class ImageEngine
{
public:
    ImageEngine();
    ~ImageEngine();

    bool IsAvailable() const;
    const ImageError& InitializationError() const { return m_initializationError; }

    OpenDocumentResult OpenPath(const wchar_t* path,
                                const CancellationToken& cancellation = CancellationToken()) const;
    OpenDocumentResult OpenBytes(std::vector<uint8_t> bytes,
                                 const CancellationToken& cancellation = CancellationToken()) const;
    SaveImageResult SaveSurfaceToPath(const ImageSurface& surface,
                                      const wchar_t* path,
                                      const SaveOptions& options = SaveOptions(),
                                      const CancellationToken& cancellation = CancellationToken()) const;
    SaveImageResult SaveSurfaceToBytes(const ImageSurface& surface, std::vector<uint8_t>& bytes,
                                       const SaveOptions& options = SaveOptions()) const;

    std::vector<std::wstring> DecoderFileExtensions() const;

private:
    struct Backend;

    static OpenDocumentResult MakeDocument(std::unique_ptr<ImageFrameSource> source, ImageMetadata metadata);

    std::unique_ptr<Backend> m_backend;
    ImageError m_initializationError;
};

}
