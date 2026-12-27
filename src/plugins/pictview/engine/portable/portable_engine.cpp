// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "../engine_support.h"
#include "picture_codec.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace pictview
{
using namespace engine;

namespace
{

constexpr HRESULT kUnknownFormat = static_cast<HRESULT>(0x88982F07L);

HRESULT LastErrorResult()
{
    const DWORD error = GetLastError();
    return error == ERROR_SUCCESS ? E_FAIL : HRESULT_FROM_WIN32(error);
}

ImageError StatusError(portable::Status status, ImageErrorCode general, const wchar_t* message)
{
    switch (status)
    {
    case portable::Status::Ok:
        return ImageError::Ok();
    case portable::Status::NotThisFormat:
    case portable::Status::Unsupported:
        return MakeError(ImageErrorCode::UnsupportedFormat, kUnknownFormat, message);
    case portable::Status::TooLarge:
        return MakeError(ImageErrorCode::SizeLimitExceeded, HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE),
                         L"Image exceeds configured decode limits.");
    case portable::Status::OutOfMemory:
        return MakeError(ImageErrorCode::OutOfMemory, E_OUTOFMEMORY, L"Unable to allocate decoded image buffer.");
    case portable::Status::Canceled:
        return CanceledError(L"Image decode was canceled.");
    case portable::Status::Damaged:
        break;
    }
    return MakeError(general, BadImageResult, message);
}

class ExifReader
{
public:
    ExifReader(const uint8_t* block, size_t size) : m_block(block), m_size(size) { m_big = size != 0 && block[0] == 'M'; }

    void Collect(uint32_t directory, std::vector<ImageExifEntry>& entries)
    {
        if (m_size < 8)
            return;
        Directory(directory != 0 ? directory : U32(4), L"IFD0", entries, 0);
    }

private:
    uint32_t U16(size_t at) const
    {
        return m_big ? (uint32_t(m_block[at]) << 8) | m_block[at + 1] : portable::Le16(m_block + at);
    }
    uint32_t U32(size_t at) const { return m_big ? (U16(at) << 16) | U16(at + 2) : portable::Le32(m_block + at); }
    uint64_t Rational(size_t at) const { return U32(at) | (static_cast<uint64_t>(U32(at + 4)) << 32); }

    static size_t TypeSize(uint32_t type)
    {
        static constexpr uint8_t kSizes[] = {0, 1, 1, 2, 4, 8, 1, 1, 2, 4, 8, 4, 8, 4};
        return type < sizeof(kSizes) ? kSizes[type] : 0;
    }

    void Directory(size_t at, const wchar_t* group, std::vector<ImageExifEntry>& entries, int depth)
    {
        constexpr size_t maximumEntries = 2048;
        if (depth > 3 || at < 8 || at > m_size - 2)
            return;
        const uint32_t count = U16(at);
        for (uint32_t i = 0; i < count && entries.size() < maximumEntries && m_visits != 0; ++i)
        {
            --m_visits;
            const size_t entry = at + 2 + static_cast<size_t>(i) * 12;
            if (entry + 12 > m_size)
                return;
            const uint16_t tag = static_cast<uint16_t>(U16(entry));
            const uint32_t type = U16(entry + 2);
            const uint64_t values = U32(entry + 4);
            const uint64_t bytes = values * TypeSize(type);
            const uint64_t place = bytes <= 4 ? entry + 8 : U32(entry + 8);
            if (bytes == 0 || place > m_size || bytes > m_size - place)
                continue;
            if ((tag == 0x8769 || tag == 0x8825 || tag == 0xA005) && type == 4 && values == 1)
            {
                Directory(U32(entry + 8), tag == 0x8769 ? L"Exif" : tag == 0x8825 ? L"GPS" : L"Interoperability", entries, depth + 1);
                continue;
            }
            if (tag == 700 || tag == 33723 || tag == 34377)
                continue;
            ImageExifEntry item;
            item.Tag = tag;
            item.Group = group;
            item.Name = ExifTagDisplayName(item.Group, tag);
            Value(item, type, static_cast<size_t>(values), static_cast<size_t>(place));
            TrimMetadataValue(item.Value);
            entries.push_back(std::move(item));
        }
    }

    template <typename Format>
    std::wstring List(size_t count, Format format) const
    {
        std::vector<size_t> places(std::min<size_t>(count, 33));
        for (size_t i = 0; i < places.size(); ++i)
            places[i] = i;
        return JoinVector(places.data(), places.size(), format);
    }

    void Value(ImageExifEntry& item, uint32_t type, size_t count, size_t at)
    {
        const bool one = count == 1;
        switch (type)
        {
        case 1:
            if (one)
                SetNumber(item, m_block[at]);
            else
                item.Value = FormatExifBytes(item.Tag, m_block + at, count);
            break;
        case 2:
            for (size_t i = 0; i < count && m_block[at + i] != 0 && m_letters != 0; ++i)
            {
                --m_letters;
                if (m_block[at + i] >= 0x80)
                {
                    item.Value.clear();
                    break;
                }
                item.Value.push_back(static_cast<wchar_t>(m_block[at + i]));
            }
            break;
        case 3:
            if (one)
                SetNumber(item, U16(at));
            else
                item.Value = List(count, [&](size_t i) { return std::to_wstring(U16(at + i * 2)); });
            break;
        case 4:
        case 13:
            if (one)
                SetNumber(item, U32(at));
            else
                item.Value = List(count, [&](size_t i) { return std::to_wstring(U32(at + i * 4)); });
            break;
        case 5:
        case 10:
            if (one)
                item.Value = FormatRational(Rational(at), type == 10);
            else
                item.Value = List(count, [&](size_t i) { return FormatRational(Rational(at + i * 8), type == 10); });
            break;
        case 7:
            item.Value = FormatExifBytes(item.Tag, m_block + at, count);
            break;
        case 8:
            if (one)
                SetNumber(item, static_cast<int16_t>(U16(at)));
            break;
        case 9:
            if (one)
                SetNumber(item, static_cast<int32_t>(U32(at)));
            break;
        case 11:
            if (one)
            {
                const uint32_t bits = U32(at);
                float value;
                memcpy(&value, &bits, sizeof(value));
                std::wostringstream text;
                text << value;
                item.Value = text.str();
            }
            break;
        case 12:
            if (one)
            {
                const uint64_t bits = m_big ? (static_cast<uint64_t>(U32(at)) << 32) | U32(at + 4) : Rational(at);
                double value;
                memcpy(&value, &bits, sizeof(value));
                std::wostringstream text;
                text << value;
                item.Value = text.str();
            }
            break;
        default:
            break;
        }
    }

    static void SetNumber(ImageExifEntry& item, int64_t value)
    {
        item.HasNumber = true;
        item.Number = value;
        item.Value = std::to_wstring(value);
    }

    const uint8_t* m_block;
    size_t m_size;
    bool m_big = false;
    uint32_t m_visits = 8192;
    size_t m_letters = size_t(1) << 20;
};

void CollectDetails(const std::vector<ImageExifEntry>& exif, std::vector<ImageMetadataEntry>& details)
{
    static const struct
    {
        const wchar_t* Name;
        const wchar_t* Group;
        uint16_t Tag;
    } kDetails[] = {
        {L"Image description", L"IFD0", 270}, {L"Camera make", L"IFD0", 271},    {L"Camera model", L"IFD0", 272},
        {L"Image date", L"IFD0", 306},        {L"Artist", L"IFD0", 315},         {L"Copyright", L"IFD0", 33432},
        {L"ISO speed", L"Exif", 34855},       {L"Date taken", L"Exif", 36867},   {L"Date digitized", L"Exif", 36868},
        {L"Lens model", L"Exif", 42036},
    };
    for (const auto& detail : kDetails)
    {
        for (const ImageExifEntry& entry : exif)
        {
            if (entry.Tag == detail.Tag && entry.Group == detail.Group && !entry.Value.empty())
            {
                details.push_back({detail.Name, entry.Value});
                break;
            }
        }
    }
}

struct Span
{
    uint32_t First = 0;
    std::vector<uint32_t> Weights;
};

std::vector<Span> MakeSpans(uint32_t source, uint32_t target)
{
    std::vector<Span> spans(target);
    const double ratio = static_cast<double>(source) / target;
    for (uint32_t i = 0; i < target; ++i)
    {
        const double from = i * ratio;
        const double to = std::min<double>(source, (i + 1) * ratio);
        spans[i].First = std::min(source - 1, static_cast<uint32_t>(from));
        for (uint32_t at = spans[i].First; at < source && at < to; ++at)
        {
            const double covered = std::min<double>(to, at + 1.0) - std::max<double>(from, at);
            spans[i].Weights.push_back(static_cast<uint32_t>(covered / ratio * 65536.0 + 0.5));
        }
        if (spans[i].Weights.empty())
            spans[i].Weights.push_back(65536);
    }
    return spans;
}

void ShrinkPixels(portable::Pixels& pixels, uint32_t width, uint32_t height)
{
    const std::vector<Span> columns = MakeSpans(pixels.Width, width);
    const std::vector<Span> rows = MakeSpans(pixels.Height, height);
    std::vector<uint8_t> out(static_cast<size_t>(width) * height * 4);
    std::vector<uint64_t> sums(static_cast<size_t>(width) * 4);
    for (uint32_t y = 0; y < height; ++y)
    {
        std::fill(sums.begin(), sums.end(), 0);
        uint64_t rowWeight = 0;
        for (size_t r = 0; r < rows[y].Weights.size(); ++r)
        {
            const uint8_t* line = pixels.Bgra.data() + (static_cast<size_t>(rows[y].First) + r) * pixels.Width * 4;
            const uint64_t down = rows[y].Weights[r];
            rowWeight += down;
            for (uint32_t x = 0; x < width; ++x)
            {
                const uint8_t* in = line + static_cast<size_t>(columns[x].First) * 4;
                uint64_t part[4] = {};
                for (const uint32_t across : columns[x].Weights)
                {
                    const uint64_t alpha = static_cast<uint64_t>(across) * in[3];
                    part[0] += alpha * in[0];
                    part[1] += alpha * in[1];
                    part[2] += alpha * in[2];
                    part[3] += alpha;
                    in += 4;
                }
                for (size_t c = 0; c < 4; ++c)
                    sums[static_cast<size_t>(x) * 4 + c] += part[c] * down;
            }
        }
        uint8_t* to = out.data() + static_cast<size_t>(width) * 4 * y;
        for (uint32_t x = 0; x < width; ++x, to += 4)
        {
            const uint64_t* sum = &sums[static_cast<size_t>(x) * 4];
            if (sum[3] == 0)
                continue;
            for (size_t c = 0; c < 3; ++c)
                to[c] = static_cast<uint8_t>(std::min<uint64_t>(255, (sum[c] + sum[3] / 2) / sum[3]));
            uint64_t across = 0;
            for (const uint32_t weight : columns[x].Weights)
                across += weight;
            const uint64_t whole = across * rowWeight;
            to[3] = static_cast<uint8_t>(std::min<uint64_t>(255, (sum[3] + whole / 2) / whole));
        }
    }
    pixels.Bgra = std::move(out);
    pixels.Indices.clear();
    pixels.Width = width;
    pixels.Height = height;
}

portable::OpenResult OpenPicture(const portable::Bytes& bytes)
{
    using Opener = portable::OpenResult (*)(const portable::Bytes&);
    static constexpr Opener kOpeners[] = {portable::OpenJpeg, portable::OpenPng,    portable::OpenGif,
                                          portable::OpenBmp,  portable::OpenWebp,   portable::OpenDds,
                                          portable::OpenTiff, portable::OpenJpegXr, portable::OpenIco};
#ifdef __APPLE__
    const std::vector<uint8_t>& data = *bytes;
    if (data.size() > 4 && (memcmp(data.data(), "II*\0", 4) == 0 || memcmp(data.data(), "MM\0*", 4) == 0) &&
        portable::SystemKnowsAsRaw(bytes))
    {
        portable::OpenResult raw = portable::OpenSystem(bytes);
        if (raw.Result == portable::Status::Ok)
            return raw;
    }
#endif
    portable::OpenResult result;
    for (const Opener open : kOpeners)
    {
        result = open(bytes);
        if (result.Result != portable::Status::NotThisFormat)
            break;
    }
#ifdef __APPLE__
    if (result.Result == portable::Status::NotThisFormat || result.Result == portable::Status::Unsupported)
    {
        portable::OpenResult system = portable::OpenSystem(bytes);
        if (system.Result == portable::Status::Ok)
            return system;
    }
#endif
    return result;
}

const struct
{
    portable::Container Format;
    ImageContainer Container;
    const wchar_t* Name;
    const wchar_t* Extensions;
} kContainers[] = {
    {portable::Container::Bmp, ImageContainer::Bmp, L"BMP Decoder", L".bmp,.dib,.rle"},
    {portable::Container::Gif, ImageContainer::Gif, L"GIF Decoder", L".gif"},
    {portable::Container::Ico, ImageContainer::Ico, L"ICO Decoder", L".ico,.icon"},
    {portable::Container::Jpeg, ImageContainer::Jpeg, L"JPEG Decoder", L".jpeg,.jpe,.jpg,.jfif,.exif"},
    {portable::Container::Png, ImageContainer::Png, L"PNG Decoder", L".png"},
    {portable::Container::Tiff, ImageContainer::Tiff, L"TIFF Decoder", L".tiff,.tif"},
    {portable::Container::JpegXr, ImageContainer::JpegXr, L"WMPhoto Decoder", L".wdp,.jxr"},
    {portable::Container::Dds, ImageContainer::Dds, L"DDS Decoder", L".dds"},
    {portable::Container::Webp, ImageContainer::Webp, L"WebP Decoder", L".webp"},
    {portable::Container::System, ImageContainer::Other, L"System Decoder", nullptr},
};

void DescribeFrame(const portable::Frame& frame, const std::vector<uint8_t>& bytes, ImageFrameInfo& info)
{
    info.Width = frame.Width;
    info.Height = frame.Height;
    info.DpiX = frame.DpiX;
    info.DpiY = frame.DpiY;
    info.PixelFormat = frame.Kind == portable::Colors::Indexed  ? ImagePixelFormat::Indexed
                       : frame.Kind == portable::Colors::Bgr555 ? ImagePixelFormat::Bgr555
                       : frame.Kind == portable::Colors::Cmyk   ? ImagePixelFormat::Cmyk
                                                                : ImagePixelFormat::Other;
    info.BitsPerPixel = frame.BitsPerPixel;
    info.ChannelCount = frame.Channels;
    if (frame.Orientation != 0)
    {
        info.HasOrientation = true;
        info.Orientation = static_cast<uint16_t>(frame.Orientation);
    }
    if (frame.DelayMilliseconds >= 0)
    {
        info.HasAnimationDelay = true;
        info.AnimationDelayMilliseconds = static_cast<uint32_t>(frame.DelayMilliseconds);
    }
    if (frame.Disposal >= 0)
    {
        info.HasGifDisposal = true;
        info.GifDisposal = static_cast<uint8_t>(frame.Disposal);
    }
    info.OffsetLeft = frame.Left;
    info.OffsetTop = frame.Top;
    info.Comment = DecodeCommentBytes(frame.Comment.c_str());
    while (!info.Comment.empty() && (info.Comment.back() == L'\r' || info.Comment.back() == L'\n' || info.Comment.back() == L' '))
        info.Comment.pop_back();
    if (frame.HasExif)
        ExifReader(bytes.data() + frame.ExifStart, frame.ExifSize).Collect(frame.ExifDirectory, info.Exif);
}

class PortableFrameSource final : public ImageFrameSource
{
public:
    explicit PortableFrameSource(std::unique_ptr<portable::Picture> picture) : m_picture(std::move(picture)) {}

    DecodeFrameResult Decode(uint32_t frameIndex, const ImageFrameInfo& frameInfo, const DecodeOptions& options,
                             const CancellationToken& cancellation) override
    {
        DecodeFrameResult result;
        if (cancellation.IsCancellationRequested())
        {
            result.Error = CanceledError(L"Image decode was canceled.");
            return result;
        }
        result.Error = CheckDecodeLimits(frameInfo.Width, frameInfo.Height, options.Limits);
        if (!result.Error.Succeeded())
            return result;

        const uint32_t band = DecodeBandRows(frameInfo.Width * 4u, frameInfo.Height);
        uint32_t next = band;
        portable::DecodeRequest request = MakeRequest(cancellation);
        request.KeepIndices = options.KeepPaletteIndices && !(options.ApplyOrientation && OrientationNeedsTransform(frameInfo.Orientation));
        const std::function<bool(uint32_t, uint32_t)> canceled = request.Progress;
        request.Progress = [&](uint32_t row, uint32_t rows) {
            if (!canceled(row, rows))
                return false;
            if (options.Progress && band < rows && (row >= next || row == rows))
            {
                next = row + band;
                options.Progress(static_cast<uint32_t>(static_cast<uint64_t>(row) * 100u / rows));
            }
            return true;
        };
        portable::Pixels pixels;
        const portable::Status status = DecodePicture(frameIndex, request, pixels);
        if (status != portable::Status::Ok)
        {
            result.Error = StatusError(status, ImageErrorCode::DecodeFailed, L"Unable to copy decoded image pixels.");
            return result;
        }
        Finish(std::move(pixels), frameInfo, options, cancellation, result);
        return result;
    }

    DecodeFrameResult DecodeThumbnail(uint32_t frameIndex, const ImageFrameInfo& frameInfo, uint32_t maxWidth, uint32_t maxHeight,
                                      const ThumbnailDecodeOptions& thumbnailOptions, const DecodeOptions& options,
                                      const CancellationToken& cancellation) override
    {
        DecodeFrameResult result;
        if (cancellation.IsCancellationRequested())
        {
            result.Error = CanceledError(L"Image decode was canceled.");
            return result;
        }
        if (OrientationSwapsDimensions(frameInfo.Orientation))
            std::swap(maxWidth, maxHeight);

        portable::Pixels pixels;
        uint32_t width = 0;
        uint32_t height = 0;
        const bool embedded = thumbnailOptions.UseEmbeddedThumbnailSources && EmbeddedThumbnail(frameIndex, pixels) &&
                              pixels.Width != 0 &&
                              static_cast<uint64_t>(pixels.Width) * pixels.Height <
                                  static_cast<uint64_t>(frameInfo.Width) * frameInfo.Height;
        if (embedded)
        {
            result.Source = DecodeFrameResult::SourceKind::EmbeddedThumbnail;
            FitWithinBounds(pixels.Width, pixels.Height, maxWidth, maxHeight, width, height);
        }
        else
        {
            FitWithinBounds(frameInfo.Width, frameInfo.Height, maxWidth, maxHeight, width, height);
        }
        result.Error = CheckDecodeLimits(width, height, options.Limits);
        if (!result.Error.Succeeded())
            return result;
        if (!embedded)
        {
            portable::DecodeRequest request = MakeRequest(cancellation);
            request.MinWidth = width > UINT32_MAX / 2 ? width : width * 2;
            request.MinHeight = height > UINT32_MAX / 2 ? height : height * 2;
            const portable::Status status = DecodePicture(frameIndex, request, pixels);
            if (status != portable::Status::Ok)
            {
                result.Error = StatusError(status, ImageErrorCode::DecodeFailed, L"Unable to copy decoded image pixels.");
                return result;
            }
        }
        if (width < pixels.Width || height < pixels.Height)
        {
            try
            {
                ShrinkPixels(pixels, width, height);
            }
            catch (const std::bad_alloc&)
            {
                result.Error = StatusError(portable::Status::OutOfMemory, ImageErrorCode::DecodeFailed, L"");
                return result;
            }
        }
        const DecodeFrameResult::SourceKind kind = result.Source;
        Finish(std::move(pixels), frameInfo, options, cancellation, result);
        result.Source = kind;
        return result;
    }

private:
    portable::Status DecodePicture(uint32_t frameIndex, const portable::DecodeRequest& request, portable::Pixels& pixels) const
    {
        try
        {
            return m_picture->Decode(frameIndex, request, pixels);
        }
        catch (const std::bad_alloc&)
        {
            return portable::Status::OutOfMemory;
        }
        catch (const std::length_error&)
        {
            return portable::Status::OutOfMemory;
        }
    }

    bool EmbeddedThumbnail(uint32_t frameIndex, portable::Pixels& pixels) const
    {
        try
        {
            return m_picture->Thumbnail(frameIndex, pixels);
        }
        catch (const std::bad_alloc&)
        {
            return false;
        }
        catch (const std::length_error&)
        {
            return false;
        }
    }

    static portable::DecodeRequest MakeRequest(const CancellationToken& cancellation)
    {
        portable::DecodeRequest request;
        const DecodeLimits limits;
        request.Limit.MaxWidth = limits.MaxWidth;
        request.Limit.MaxHeight = limits.MaxHeight;
        request.Limit.MaxPixels = std::min<uint64_t>(limits.MaxPixels, limits.MaxBytes / 4);
        request.Progress = [&cancellation](uint32_t, uint32_t) { return !cancellation.IsCancellationRequested(); };
        return request;
    }

    static void Finish(portable::Pixels pixels, const ImageFrameInfo& frameInfo, const DecodeOptions& options,
                       const CancellationToken& cancellation, DecodeFrameResult& result)
    {
        if (cancellation.IsCancellationRequested())
        {
            result.Error = CanceledError(L"Image decode was canceled.");
            return;
        }
        result.Surface.Width = pixels.Width;
        result.Surface.Height = pixels.Height;
        result.Surface.Stride = pixels.Width * 4u;
        result.Surface.Pixels = std::move(pixels.Bgra);
        result.Surface.PaletteIndices = std::move(pixels.Indices);
        result.Error = ImageError::Ok();
        if (options.ApplyOrientation)
        {
            result.Error = ApplyOrientation(result.Surface, frameInfo);
            if (!result.Error.Succeeded())
                result.Surface.Pixels.clear();
        }
    }

    std::unique_ptr<portable::Picture> m_picture;
};

class FileHandle
{
public:
    explicit FileHandle(HANDLE handle) : m_handle(handle) {}
    ~FileHandle() { Close(); }
    FileHandle(const FileHandle&) = delete;
    FileHandle& operator=(const FileHandle&) = delete;
    HANDLE Get() const { return m_handle; }
    explicit operator bool() const { return m_handle != INVALID_HANDLE_VALUE; }
    bool Close()
    {
        const HANDLE handle = std::exchange(m_handle, INVALID_HANDLE_VALUE);
        return handle == INVALID_HANDLE_VALUE || CloseHandle(handle);
    }

private:
    HANDLE m_handle;
};

constexpr DWORD kFilePart = 1u << 20;

ImageError ReadWholeFile(const wchar_t* path, std::vector<uint8_t>& bytes, const CancellationToken& cancellation)
{
    const wchar_t* const message = L"Unable to open image file.";
    FileHandle file(CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                FILE_ATTRIBUTE_NORMAL, nullptr));
    if (!file)
        return MakeError(ImageErrorCode::OpenFailed, LastErrorResult(), message);
    LARGE_INTEGER size = {};
    if (!GetFileSizeEx(file.Get(), &size))
        return MakeError(ImageErrorCode::OpenFailed, LastErrorResult(), message);
    if (size.QuadPart > static_cast<LONGLONG>((std::numeric_limits<DWORD>::max)()))
        return MakeError(ImageErrorCode::SizeLimitExceeded, HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE), L"Image data is too large.");
    try
    {
        bytes.resize(static_cast<size_t>(size.QuadPart));
    }
    catch (const std::bad_alloc&)
    {
        return MakeError(ImageErrorCode::OutOfMemory, E_OUTOFMEMORY, message);
    }
    size_t done = 0;
    while (done < bytes.size())
    {
        if (cancellation.IsCancellationRequested())
            return CanceledError(L"Image open was canceled.");
        DWORD read = 0;
        const DWORD part = static_cast<DWORD>(std::min<size_t>(kFilePart, bytes.size() - done));
        if (!ReadFile(file.Get(), bytes.data() + done, part, &read, nullptr))
            return MakeError(ImageErrorCode::OpenFailed, LastErrorResult(), message);
        if (read == 0)
            break;
        done += read;
    }
    bytes.resize(done);
    return ImageError::Ok();
}

ImageError WriteBytes(HANDLE handle, const std::vector<uint8_t>& bytes)
{
    const wchar_t* const message = L"Unable to write encoded image pixels.";
    FileHandle file(handle);
    for (size_t done = 0; done < bytes.size();)
    {
        DWORD written = 0;
        const DWORD part = static_cast<DWORD>(std::min<size_t>(kFilePart, bytes.size() - done));
        if (!WriteFile(file.Get(), bytes.data() + done, part, &written, nullptr) || written == 0)
            return MakeError(ImageErrorCode::SaveFailed, LastErrorResult(), message);
        done += written;
    }
    return file.Close() ? ImageError::Ok() : MakeError(ImageErrorCode::SaveFailed, LastErrorResult(), message);
}

ImageError WriteWholeFile(const wchar_t* path, const std::vector<uint8_t>& bytes)
{
    const wchar_t* const message = L"Unable to open output image file.";
    const DWORD attributes = GetFileAttributesW(path);
    if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
    {
        FileHandle old(CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                   FILE_ATTRIBUTE_NORMAL, nullptr));
        if (!old)
            return MakeError(ImageErrorCode::SaveFailed, LastErrorResult(), message);
        old.Close();
        std::wstring beside;
        HANDLE file = INVALID_HANDLE_VALUE;
        for (unsigned attempt = 0; attempt < 16 && file == INVALID_HANDLE_VALUE; ++attempt)
        {
            beside = std::wstring(path) + L".pv" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(attempt) + L".tmp";
            file = CreateFileW(beside.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        }
        if (file != INVALID_HANDLE_VALUE)
        {
            ImageError written = WriteBytes(file, bytes);
            if (written.Succeeded() && !ReplaceFileW(path, beside.c_str(), nullptr, 0, nullptr, nullptr))
                written = MakeError(ImageErrorCode::SaveFailed, LastErrorResult(), L"Unable to write encoded image pixels.");
            if (!written.Succeeded())
                DeleteFileW(beside.c_str());
            return written;
        }
    }
    const HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return MakeError(ImageErrorCode::SaveFailed, LastErrorResult(), message);
    return WriteBytes(file, bytes);
}

ImageError EncodeSurface(const ImageSurface& surface, const SaveOptions& options, std::vector<uint8_t>& bytes)
{
    portable::Encoding picture;
    picture.Width = surface.Width;
    picture.Height = surface.Height;
    picture.Stride = surface.Stride;
    picture.Bgra = surface.Pixels.data();
    if (options.DpiX > 0.0 && options.DpiY > 0.0)
    {
        picture.DpiX = options.DpiX;
        picture.DpiY = options.DpiY;
    }
    portable::Status status = portable::Status::Unsupported;
    try
    {
        switch (options.Format)
        {
        case ImageSaveFormat::Png:
            status = portable::EncodePng(picture, bytes);
            break;
        case ImageSaveFormat::Jpeg:
            picture.JpegQuality = static_cast<int>(std::max(0.0f, std::min(1.0f, options.JpegQuality)) * 100.0f + 0.5f);
            picture.JpegHorizontal = options.JpegSubsampling == ImageJpegSubsampling::OneToOneOne ? 1 : 2;
            picture.JpegVertical = options.JpegSubsampling == ImageJpegSubsampling::Default ? 2 : 1;
            status = portable::EncodeJpeg(picture, bytes);
            break;
        case ImageSaveFormat::Bmp:
            status = portable::EncodeBmp(picture, bytes);
            break;
        case ImageSaveFormat::Tiff:
            picture.Packing = options.TiffCompression == ImageTiffCompression::None  ? portable::TiffPacking::None
                              : options.TiffCompression == ImageTiffCompression::Zip ? portable::TiffPacking::Zip
                                                                                     : portable::TiffPacking::Lzw;
            status = portable::EncodeTiff(picture, bytes);
            break;
        case ImageSaveFormat::Gif:
            status = portable::EncodeGif(picture, bytes);
            break;
        default:
            return MakeError(ImageErrorCode::UnsupportedFormat, E_INVALIDARG, L"Requested image save format is unsupported.");
        }
    }
    catch (const std::bad_alloc&)
    {
        status = portable::Status::OutOfMemory;
    }
    if (status == portable::Status::TooLarge)
        return MakeError(ImageErrorCode::SaveFailed, E_INVALIDARG, L"Unable to set output image dimensions.");
    return StatusError(status, ImageErrorCode::SaveFailed, L"Unable to write encoded image pixels.");
}

}

struct ImageEngine::Backend
{
};

ImageEngine::ImageEngine() = default;
ImageEngine::~ImageEngine() = default;

bool ImageEngine::IsAvailable() const { return true; }

std::vector<std::wstring> ImageEngine::DecoderFileExtensions() const
{
    std::vector<std::wstring> lists;
    for (const auto& container : kContainers)
    {
        if (container.Extensions != nullptr)
            lists.emplace_back(container.Extensions);
    }
#ifdef __APPLE__
    for (std::wstring& list : portable::SystemExtensions())
        lists.push_back(std::move(list));
#endif
    return lists;
}

OpenDocumentResult ImageEngine::OpenPath(const wchar_t* path, const CancellationToken& cancellation) const
{
    OpenDocumentResult result;
    if (path == nullptr || path[0] == L'\0')
    {
        result.Error = MakeError(ImageErrorCode::InvalidArgument, E_INVALIDARG, L"Image path is empty.");
        return result;
    }
    if (cancellation.IsCancellationRequested())
    {
        result.Error = CanceledError(L"Image open was canceled.");
        return result;
    }
    std::vector<uint8_t> bytes;
    result.Error = ReadWholeFile(path, bytes, cancellation);
    if (!result.Error.Succeeded())
        return result;
    return OpenBytes(std::move(bytes), cancellation);
}

OpenDocumentResult ImageEngine::OpenBytes(std::vector<uint8_t> bytes, const CancellationToken& cancellation) const
{
    const wchar_t* const message = L"The image format is not recognized.";
    OpenDocumentResult result;
    if (cancellation.IsCancellationRequested())
    {
        result.Error = CanceledError(L"Image open was canceled.");
        return result;
    }
    if (bytes.empty())
    {
        result.Error = MakeError(ImageErrorCode::UnsupportedFormat, kUnknownFormat, message);
        return result;
    }
    try
    {
        const auto held = std::make_shared<const std::vector<uint8_t>>(std::move(bytes));
        portable::OpenResult opened = OpenPicture(held);
        if (opened.Result != portable::Status::Ok)
        {
            result.Error = StatusError(opened.Result, ImageErrorCode::OpenFailed,
                                       opened.Result == portable::Status::Damaged ? L"The image file is damaged." : message);
            return result;
        }
        ImageMetadata metadata;
        for (const auto& container : kContainers)
        {
            if (container.Format == opened.File->Format)
            {
                metadata.ContainerFormat = container.Container;
                metadata.ContainerName = container.Name;
            }
        }
        metadata.CanvasWidth = opened.File->CanvasWidth;
        metadata.CanvasHeight = opened.File->CanvasHeight;
        metadata.Frames.resize(opened.File->Frames.size());
        for (size_t i = 0; i < metadata.Frames.size(); ++i)
        {
            if (cancellation.IsCancellationRequested())
            {
                result.Error = CanceledError(L"Image open was canceled.");
                return result;
            }
            DescribeFrame(opened.File->Frames[i], *held, metadata.Frames[i]);
        }
        metadata.Exif = metadata.Frames[0].Exif;
        CollectDetails(metadata.Exif, metadata.Details);
        return MakeDocument(std::make_unique<PortableFrameSource>(std::move(opened.File)), std::move(metadata));
    }
    catch (const std::bad_alloc&)
    {
        result.Error = MakeError(ImageErrorCode::OutOfMemory, E_OUTOFMEMORY, L"Unable to allocate image metadata.");
        return result;
    }
}

SaveImageResult ImageEngine::SaveSurfaceToPath(const ImageSurface& surface, const wchar_t* path, const SaveOptions& options,
                                               const CancellationToken& cancellation) const
{
    SaveImageResult result;
    if (path == nullptr || path[0] == L'\0')
    {
        result.Error = MakeError(ImageErrorCode::InvalidArgument, E_INVALIDARG, L"Output image path is empty.");
        return result;
    }
    if (cancellation.IsCancellationRequested())
    {
        result.Error = CanceledError(L"Image save was canceled.");
        return result;
    }
    std::vector<uint8_t> bytes;
    result = SaveSurfaceToBytes(surface, bytes, options);
    if (!result.Succeeded())
        return result;
    if (cancellation.IsCancellationRequested())
    {
        result.Error = CanceledError(L"Image save was canceled.");
        return result;
    }
    result.Error = WriteWholeFile(path, bytes);
    return result;
}

SaveImageResult ImageEngine::SaveSurfaceToBytes(const ImageSurface& surface, std::vector<uint8_t>& bytes,
                                                const SaveOptions& options) const
{
    bytes.clear();
    SaveImageResult result;
    result.Error = ValidateSaveSurface(surface);
    if (result.Error.Succeeded())
        result.Error = EncodeSurface(surface, options, bytes);
    return result;
}

}
