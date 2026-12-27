// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace pictview
{
namespace portable
{

using Bytes = std::shared_ptr<const std::vector<uint8_t>>;

enum class Status
{
    Ok,
    NotThisFormat,
    Unsupported,
    Damaged,
    TooLarge,
    OutOfMemory,
    Canceled,
};

enum class Colors
{
    Other,
    Indexed,
    Bgr555,
    Cmyk,
};

enum class Container
{
    Bmp,
    Gif,
    Ico,
    Jpeg,
    Png,
    Tiff,
    JpegXr,
    Dds,
    Webp,
    System,
};

struct Frame
{
    uint32_t Width = 0;
    uint32_t Height = 0;
    double DpiX = 96.0;
    double DpiY = 96.0;
    Colors Kind = Colors::Other;
    uint32_t BitsPerPixel = 0;
    uint32_t Channels = 0;
    int Orientation = 0;
    int DelayMilliseconds = -1;
    int Disposal = -1;
    uint32_t Left = 0;
    uint32_t Top = 0;
    std::string Comment;
    bool HasExif = false;
    size_t ExifStart = 0;
    size_t ExifSize = 0;
    uint32_t ExifDirectory = 0;
};

struct Pixels
{
    uint32_t Width = 0;
    uint32_t Height = 0;
    std::vector<uint8_t> Bgra;
    std::vector<uint8_t> Indices;

    Status Allocate(uint32_t width, uint32_t height);
};

struct Limits
{
    uint32_t MaxWidth = 100000;
    uint32_t MaxHeight = 100000;
    uint64_t MaxPixels = 200000000;

    bool Allow(uint32_t width, uint32_t height) const;
};

struct DecodeRequest
{
    bool KeepIndices = false;
    uint32_t MinWidth = 0;
    uint32_t MinHeight = 0;
    Limits Limit;
    std::function<bool(uint32_t row, uint32_t rows)> Progress;
};

class Picture
{
public:
    virtual ~Picture() = default;
    Container Format = Container::Bmp;
    std::vector<Frame> Frames;
    uint32_t CanvasWidth = 0;
    uint32_t CanvasHeight = 0;

    virtual Status Decode(uint32_t frame, const DecodeRequest& request, Pixels& pixels) = 0;
    virtual bool Thumbnail(uint32_t frame, Pixels& pixels)
    {
        (void)frame;
        (void)pixels;
        return false;
    }
};

struct OpenResult
{
    Status Result = Status::NotThisFormat;
    std::unique_ptr<Picture> File;

    OpenResult() = default;
    OpenResult(Status status) : Result(status) {}
    OpenResult(std::unique_ptr<Picture> file) : Result(Status::Ok), File(std::move(file)) {}
};

OpenResult OpenBmp(const Bytes& bytes);
OpenResult OpenGif(const Bytes& bytes);
OpenResult OpenIco(const Bytes& bytes);
OpenResult OpenJpeg(const Bytes& bytes);
OpenResult OpenPng(const Bytes& bytes);
OpenResult OpenTiff(const Bytes& bytes);
OpenResult OpenJpegXr(const Bytes& bytes);
OpenResult OpenDds(const Bytes& bytes);
OpenResult OpenWebp(const Bytes& bytes);
#ifdef __APPLE__
OpenResult OpenSystem(const Bytes& bytes);
bool SystemKnowsAsRaw(const Bytes& bytes);
std::vector<std::wstring> SystemExtensions();
#endif

enum class TiffPacking
{
    None,
    Lzw,
    Zip,
};

struct Encoding
{
    uint32_t Width = 0;
    uint32_t Height = 0;
    uint32_t Stride = 0;
    const uint8_t* Bgra = nullptr;
    double DpiX = 96.0;
    double DpiY = 96.0;
    int JpegQuality = 90;
    int JpegHorizontal = 2;
    int JpegVertical = 2;
    TiffPacking Packing = TiffPacking::Lzw;
};

Status EncodePng(const Encoding& picture, std::vector<uint8_t>& out);
Status EncodeJpeg(const Encoding& picture, std::vector<uint8_t>& out);
Status EncodeBmp(const Encoding& picture, std::vector<uint8_t>& out);
Status EncodeTiff(const Encoding& picture, std::vector<uint8_t>& out);
Status EncodeGif(const Encoding& picture, std::vector<uint8_t>& out);

struct TiffFacts
{
    int Orientation = 0;
    double DpiX = 0.0;
    double DpiY = 0.0;
};
bool ReadTiffFacts(const uint8_t* block, size_t size, uint32_t directory, TiffFacts& facts);

void Unpremultiply(std::vector<uint8_t>& bgra);
uint8_t LinearToByte(float value);

inline uint32_t Le16(const uint8_t* p) { return p[0] | (uint32_t(p[1]) << 8); }
inline uint32_t Le32(const uint8_t* p) { return p[0] | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24); }

}
}
