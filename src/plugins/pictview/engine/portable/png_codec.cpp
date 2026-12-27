// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "picture_codec.h"

#include <cmath>
#include <csetjmp>
#include <cstring>

#include <png.h>

namespace pictview
{
namespace portable
{
namespace
{

struct Input
{
    const uint8_t* Data;
    size_t Size;
    size_t At;
};

void ReadBytes(png_structp png, png_bytep out, size_t count)
{
    Input* input = static_cast<Input*>(png_get_io_ptr(png));
    if (count > input->Size - input->At)
        png_error(png, "end of data");
    memcpy(out, input->Data + input->At, count);
    input->At += count;
}

[[noreturn]] void FailPng(png_structp png, png_const_charp) { png_longjmp(png, 1); }
void KeepQuiet(png_structp, png_const_charp) {}

struct Reader
{
    png_structp Read = nullptr;
    png_infop Info = nullptr;
    Input Source = {};

    explicit Reader(const std::vector<uint8_t>& bytes)
    {
        Source = {bytes.data(), bytes.size(), 0};
        Read = png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr, FailPng, KeepQuiet);
        if (Read == nullptr)
            return;
        Info = png_create_info_struct(Read);
        png_set_read_fn(Read, &Source, ReadBytes);
        png_set_user_limits(Read, 0x7FFFFFFF, 0x7FFFFFFF);
        png_set_crc_action(Read, PNG_CRC_DEFAULT, PNG_CRC_WARN_USE);
    }
    ~Reader() { png_destroy_read_struct(&Read, &Info, nullptr); }
    Reader(const Reader&) = delete;
    Reader& operator=(const Reader&) = delete;
};

class PngPicture final : public Picture
{
public:
    explicit PngPicture(Bytes bytes) : m_bytes(std::move(bytes)) { Format = Container::Png; }

    Status ReadHeader();
    Status Decode(uint32_t, const DecodeRequest& request, Pixels& pixels) override;

private:
    static bool Head(Reader& reader, Frame& frame);
    static Status Rows(Reader& reader, const DecodeRequest& request, Pixels& pixels, std::vector<png_bytep>& rows,
                       std::vector<uint8_t>& packed, bool indices);

    Bytes m_bytes;
};

bool PngPicture::Head(Reader& reader, Frame& frame)
{
    if (setjmp(png_jmpbuf(reader.Read)))
        return false;
    png_read_info(reader.Read, reader.Info);
    frame.Width = png_get_image_width(reader.Read, reader.Info);
    frame.Height = png_get_image_height(reader.Read, reader.Info);
    const uint32_t depth = png_get_bit_depth(reader.Read, reader.Info);
    const int type = png_get_color_type(reader.Read, reader.Info);
    const bool transparent = png_get_valid(reader.Read, reader.Info, PNG_INFO_tRNS) != 0;
    switch (type)
    {
    case PNG_COLOR_TYPE_PALETTE:
        frame.Kind = Colors::Indexed;
        frame.BitsPerPixel = depth;
        frame.Channels = 1;
        break;
    case PNG_COLOR_TYPE_GRAY:
        frame.Channels = transparent ? 4 : 1;
        frame.BitsPerPixel = transparent ? (depth == 16 ? 64 : 32) : depth;
        break;
    case PNG_COLOR_TYPE_RGB:
        frame.Channels = transparent ? 4 : 3;
        frame.BitsPerPixel = frame.Channels * depth;
        break;
    default:
        frame.Channels = 4;
        frame.BitsPerPixel = 4 * depth;
        break;
    }
    png_uint_32 x = 0;
    png_uint_32 y = 0;
    int unit = 0;
    if (png_get_pHYs(reader.Read, reader.Info, &x, &y, &unit) != 0 && unit == PNG_RESOLUTION_METER && x > 0 && y > 0)
    {
        frame.DpiX = x * 0.0254;
        frame.DpiY = y * 0.0254;
    }
    return true;
}

Status PngPicture::ReadHeader()
{
    Reader reader(*m_bytes);
    if (reader.Info == nullptr)
        return Status::OutOfMemory;
    Frame frame;
    if (!Head(reader, frame))
        return Status::Damaged;
    png_textp texts = nullptr;
    const int count = png_get_text(reader.Read, reader.Info, &texts, nullptr);
    for (const char* key : {"Comment", "Description"})
    {
        for (int i = 0; i < count; ++i)
        {
            if (strcmp(texts[i].key, key) == 0 && texts[i].text != nullptr && frame.Comment.find(texts[i].text) == std::string::npos)
                frame.Comment += (frame.Comment.empty() ? "" : "\n") + std::string(texts[i].text);
        }
    }
    Frames.push_back(std::move(frame));
    return Status::Ok;
}

Status PngPicture::Rows(Reader& reader, const DecodeRequest& request, Pixels& pixels, std::vector<png_bytep>& rows,
                        std::vector<uint8_t>& packed, bool indices)
{
    if (setjmp(png_jmpbuf(reader.Read)))
        return Status::Damaged;
    png_read_info(reader.Read, reader.Info);
    const uint32_t height = png_get_image_height(reader.Read, reader.Info);
    if (indices)
    {
        png_set_packing(reader.Read);
        png_read_update_info(reader.Read, reader.Info);
    }
    else
    {
        png_set_expand(reader.Read);
        png_set_scale_16(reader.Read);
        png_set_gray_to_rgb(reader.Read);
        png_set_bgr(reader.Read);
        png_set_filler(reader.Read, 0xFF, PNG_FILLER_AFTER);
        png_set_interlace_handling(reader.Read);
        png_read_update_info(reader.Read, reader.Info);
        if (png_get_rowbytes(reader.Read, reader.Info) != static_cast<size_t>(pixels.Width) * 4)
            return Status::Unsupported;
    }
    uint8_t* const base = indices ? packed.data() : pixels.Bgra.data();
    const size_t stride = indices ? pixels.Width : static_cast<size_t>(pixels.Width) * 4;
    for (uint32_t y = 0; y < height; ++y)
        rows[y] = base + stride * y;
    if (png_get_interlace_type(reader.Read, reader.Info) != PNG_INTERLACE_NONE)
    {
        png_read_image(reader.Read, rows.data());
        return Status::Ok;
    }
    for (uint32_t y = 0; y < height; ++y)
    {
        png_read_row(reader.Read, rows[y], nullptr);
        if (!indices && request.Progress && !request.Progress(y + 1, height))
            return Status::Canceled;
    }
    return Status::Ok;
}

Status PngPicture::Decode(uint32_t, const DecodeRequest& request, Pixels& pixels)
{
    const Frame& frame = Frames[0];
    if (!request.Limit.Allow(frame.Width, frame.Height))
        return Status::TooLarge;
    if (Status allocated = pixels.Allocate(frame.Width, frame.Height); allocated != Status::Ok)
        return allocated;
    std::vector<png_bytep> rows(frame.Height);
    std::vector<uint8_t> packed;
    {
        Reader reader(*m_bytes);
        if (reader.Info == nullptr)
            return Status::OutOfMemory;
        if (Status read = Rows(reader, request, pixels, rows, packed, false); read != Status::Ok)
            return read;
    }
    if (request.KeepIndices && frame.Kind == Colors::Indexed)
    {
        packed.resize(static_cast<size_t>(frame.Width) * frame.Height);
        Reader reader(*m_bytes);
        if (reader.Info != nullptr && Rows(reader, request, pixels, rows, packed, true) == Status::Ok)
            pixels.Indices = std::move(packed);
    }
    return Status::Ok;
}

void WriteBytes(png_structp png, png_bytep data, size_t count)
{
    std::vector<uint8_t>* out = static_cast<std::vector<uint8_t>*>(png_get_io_ptr(png));
    out->insert(out->end(), data, data + count);
}

}

OpenResult OpenPng(const Bytes& bytes)
{
    if (bytes->size() < 8 || png_sig_cmp(bytes->data(), 0, 8) != 0)
        return Status::NotThisFormat;
    auto picture = std::make_unique<PngPicture>(bytes);
    if (Status read = picture->ReadHeader(); read != Status::Ok)
        return read;
    return OpenResult(std::move(picture));
}

Status EncodePng(const Encoding& picture, std::vector<uint8_t>& out)
{
    out.clear();
    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, FailPng, KeepQuiet);
    png_infop info = png != nullptr ? png_create_info_struct(png) : nullptr;
    if (info == nullptr)
    {
        png_destroy_write_struct(&png, nullptr);
        return Status::OutOfMemory;
    }
    if (setjmp(png_jmpbuf(png)))
    {
        png_destroy_write_struct(&png, &info);
        return Status::OutOfMemory;
    }
    png_set_user_limits(png, 0x7FFFFFFF, 0x7FFFFFFF);
    png_set_write_fn(png, &out, WriteBytes, nullptr);
    png_set_IHDR(png, info, picture.Width, picture.Height, 8, PNG_COLOR_TYPE_RGB_ALPHA, PNG_INTERLACE_NONE,
                 PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    png_set_pHYs(png, info, static_cast<png_uint_32>(std::lround(picture.DpiX / 0.0254)),
                 static_cast<png_uint_32>(std::lround(picture.DpiY / 0.0254)), PNG_RESOLUTION_METER);
    png_write_info(png, info);
    png_set_bgr(png);
    for (uint32_t y = 0; y < picture.Height; ++y)
        png_write_row(png, picture.Bgra + static_cast<size_t>(picture.Stride) * y);
    png_write_end(png, info);
    png_destroy_write_struct(&png, &info);
    return Status::Ok;
}

}
}
