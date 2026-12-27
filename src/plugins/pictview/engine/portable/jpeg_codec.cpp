// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "picture_codec.h"

#include <algorithm>
#include <csetjmp>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <new>

#include <jpeglib.h>
#include <jerror.h>

namespace pictview
{
namespace portable
{
namespace
{

struct JpegErrors
{
    jpeg_error_mgr Manager;
    jmp_buf Escape;
};

[[noreturn]] void FailJpeg(j_common_ptr info)
{
    longjmp(reinterpret_cast<JpegErrors*>(info->err)->Escape, 1);
}

void KeepQuiet(j_common_ptr) {}

uint8_t MultiplyByte(unsigned a, unsigned b) { return static_cast<uint8_t>((a * b + 127) / 255); }

Status ReadJpeg(const uint8_t* data, size_t size, const DecodeRequest& request, Pixels& pixels)
{
    jpeg_decompress_struct info = {};
    JpegErrors errors = {};
    info.err = jpeg_std_error(&errors.Manager);
    errors.Manager.error_exit = FailJpeg;
    errors.Manager.output_message = KeepQuiet;
    if (setjmp(errors.Escape))
    {
        const bool memory = errors.Manager.msg_code == JERR_OUT_OF_MEMORY;
        jpeg_destroy_decompress(&info);
        return memory ? Status::OutOfMemory : Status::Damaged;
    }
    jpeg_create_decompress(&info);
    jpeg_mem_src(&info, data, static_cast<unsigned long>(size));
    jpeg_read_header(&info, TRUE);
    if (!request.Limit.Allow(info.image_width, info.image_height))
    {
        jpeg_destroy_decompress(&info);
        return Status::TooLarge;
    }
    if (request.MinWidth != 0 && request.MinHeight != 0)
    {
        for (unsigned part = 1; part < 8; part *= 2)
        {
            if (static_cast<uint64_t>(info.image_width) * part / 8 >= request.MinWidth &&
                static_cast<uint64_t>(info.image_height) * part / 8 >= request.MinHeight)
            {
                info.scale_num = part;
                info.scale_denom = 8;
                break;
            }
        }
    }
    const bool cmyk = info.num_components == 4;
    info.out_color_space = cmyk ? JCS_CMYK : JCS_EXT_BGRA;
    if (info.jpeg_color_space == JCS_GRAYSCALE)
        info.out_color_space = JCS_GRAYSCALE;
    jpeg_start_decompress(&info);
    if (Status allocated = pixels.Allocate(info.output_width, info.output_height); allocated != Status::Ok)
    {
        jpeg_destroy_decompress(&info);
        return allocated;
    }
    JSAMPARRAY line = (*info.mem->alloc_sarray)(reinterpret_cast<j_common_ptr>(&info), JPOOL_IMAGE,
                                                 info.output_width * static_cast<JDIMENSION>(info.output_components), 1);
    const size_t stride = static_cast<size_t>(info.output_width) * 4;
    while (info.output_scanline < info.output_height)
    {
        const uint32_t row = info.output_scanline;
        uint8_t* out = pixels.Bgra.data() + stride * row;
        jpeg_read_scanlines(&info, line, 1);
        const uint8_t* in = line[0];
        if (info.out_color_space == JCS_GRAYSCALE)
        {
            for (uint32_t x = 0; x < info.output_width; ++x, out += 4)
            {
                out[0] = out[1] = out[2] = in[x];
                out[3] = 255;
            }
        }
        else if (cmyk)
        {
            const bool inverted = info.saw_Adobe_marker != FALSE;
            for (uint32_t x = 0; x < info.output_width; ++x, out += 4, in += 4)
            {
                const unsigned c = inverted ? in[0] : 255u - in[0];
                const unsigned m = inverted ? in[1] : 255u - in[1];
                const unsigned y = inverted ? in[2] : 255u - in[2];
                const unsigned k = inverted ? in[3] : 255u - in[3];
                out[0] = MultiplyByte(y, k);
                out[1] = MultiplyByte(m, k);
                out[2] = MultiplyByte(c, k);
                out[3] = 255;
            }
        }
        else
        {
            memcpy(out, in, stride);
        }
        if (request.Progress && !request.Progress(row + 1, info.output_height))
        {
            jpeg_destroy_decompress(&info);
            return Status::Canceled;
        }
    }
    jpeg_abort_decompress(&info);
    jpeg_destroy_decompress(&info);
    return Status::Ok;
}

class JpegPicture final : public Picture
{
public:
    explicit JpegPicture(Bytes bytes) : m_bytes(std::move(bytes)) { Format = Container::Jpeg; }

    Status Decode(uint32_t, const DecodeRequest& request, Pixels& pixels) override
    {
        return ReadJpeg(m_bytes->data(), m_bytes->size(), request, pixels);
    }

    bool Thumbnail(uint32_t, Pixels& pixels) override
    {
        if (m_thumbnailSize == 0)
            return false;
        return ReadJpeg(m_bytes->data() + m_thumbnailStart, m_thumbnailSize, DecodeRequest(), pixels) == Status::Ok;
    }

    bool ReadSegments();

private:
    void ReadExifThumbnail(size_t start, size_t size);

    Bytes m_bytes;
    size_t m_thumbnailStart = 0;
    size_t m_thumbnailSize = 0;
};

void JpegPicture::ReadExifThumbnail(size_t start, size_t size)
{
    const uint8_t* block = m_bytes->data() + start;
    if (size < 8)
        return;
    const bool big = block[0] == 'M';
    auto u16 = [&](size_t at) { return big ? (uint32_t(block[at]) << 8) | block[at + 1] : Le16(block + at); };
    auto u32 = [&](size_t at) {
        return big ? (uint32_t(block[at]) << 24) | (uint32_t(block[at + 1]) << 16) | (uint32_t(block[at + 2]) << 8) | block[at + 3]
                   : Le32(block + at);
    };
    const size_t first = u32(4);
    if (first > size - 2)
        return;
    const size_t next = first + 2 + static_cast<size_t>(u16(first)) * 12;
    if (next > size - 4)
        return;
    const size_t second = u32(next);
    if (second == 0 || second > size - 2)
        return;
    const uint32_t count = u16(second);
    size_t offset = 0;
    size_t length = 0;
    for (uint32_t i = 0; i < count; ++i)
    {
        const size_t entry = second + 2 + static_cast<size_t>(i) * 12;
        if (entry > size - 12)
            return;
        if (u16(entry) == 0x0201)
            offset = u32(entry + 8);
        else if (u16(entry) == 0x0202)
            length = u32(entry + 8);
    }
    if (offset != 0 && length > 4 && offset < size && length <= size - offset)
    {
        m_thumbnailStart = start + offset;
        m_thumbnailSize = length;
    }
}

bool ReadJpegHeader(const std::vector<uint8_t>& data, Frame& frame)
{
    jpeg_decompress_struct info = {};
    JpegErrors errors = {};
    info.err = jpeg_std_error(&errors.Manager);
    errors.Manager.error_exit = FailJpeg;
    errors.Manager.output_message = KeepQuiet;
    if (setjmp(errors.Escape))
    {
        jpeg_destroy_decompress(&info);
        return false;
    }
    jpeg_create_decompress(&info);
    jpeg_mem_src(&info, data.data(), static_cast<unsigned long>(data.size()));
    jpeg_read_header(&info, TRUE);
    frame.Width = info.image_width;
    frame.Height = info.image_height;
    frame.Channels = static_cast<uint32_t>(info.num_components);
    frame.BitsPerPixel = frame.Channels * 8;
    frame.Kind = info.num_components == 4 ? Colors::Cmyk : Colors::Other;
    jpeg_destroy_decompress(&info);
    return true;
}

bool JpegPicture::ReadSegments()
{
    const std::vector<uint8_t>& data = *m_bytes;
    Frame frame;
    bool jfif = false;
    size_t at = 2;
    while (at + 4 <= data.size())
    {
        if (data[at] != 0xFF)
        {
            ++at;
            continue;
        }
        const uint8_t marker = data[at + 1];
        if (marker == 0xFF)
        {
            ++at;
            continue;
        }
        if (marker == 0x00 || marker == 0x01 || (marker >= 0xD0 && marker <= 0xD8))
        {
            at += 2;
            continue;
        }
        if (marker == 0xD9 || marker == 0xDA)
            break;
        const size_t length = (size_t(data[at + 2]) << 8) | data[at + 3];
        const size_t body = at + 4;
        if (length < 2 || length - 2 > data.size() - body)
            break;
        const size_t size = length - 2;
        const uint8_t* p = data.data() + body;
        if (marker == 0xE0 && size >= 12 && memcmp(p, "JFIF\0", 5) == 0)
        {
            const double x = (p[8] << 8) | p[9];
            const double y = (p[10] << 8) | p[11];
            if (x > 0 && y > 0 && (p[7] == 1 || p[7] == 2))
            {
                frame.DpiX = p[7] == 2 ? x * 2.54 : x;
                frame.DpiY = p[7] == 2 ? y * 2.54 : y;
                jfif = true;
            }
        }
        else if (marker == 0xE0 && size > 6 && memcmp(p, "JFXX\0", 5) == 0 && p[5] == 0x10)
        {
            if (m_thumbnailSize == 0)
            {
                m_thumbnailStart = body + 6;
                m_thumbnailSize = size - 6;
            }
        }
        else if (marker == 0xE1 && size > 14 && memcmp(p, "Exif\0", 5) == 0 && !frame.HasExif)
        {
            frame.HasExif = true;
            frame.ExifStart = body + 6;
            frame.ExifSize = size - 6;
            ReadExifThumbnail(frame.ExifStart, frame.ExifSize);
        }
        else if (marker == 0xFE)
        {
            if (!frame.Comment.empty())
                frame.Comment += '\n';
            frame.Comment.append(reinterpret_cast<const char*>(p), strnlen(reinterpret_cast<const char*>(p), size));
        }
        at = body + size;
    }

    if (!ReadJpegHeader(data, frame))
        return false;

    TiffFacts facts;
    if (frame.HasExif && ReadTiffFacts(data.data() + frame.ExifStart, frame.ExifSize, 0, facts))
    {
        frame.Orientation = facts.Orientation;
        if (!jfif && facts.DpiX > 0 && facts.DpiY > 0)
        {
            frame.DpiX = facts.DpiX;
            frame.DpiY = facts.DpiY;
        }
    }
    Frames.push_back(std::move(frame));
    return true;
}

}

OpenResult OpenJpeg(const Bytes& bytes)
{
    if (bytes->size() < 4 || (*bytes)[0] != 0xFF || (*bytes)[1] != 0xD8 || (*bytes)[2] != 0xFF)
        return Status::NotThisFormat;
    auto picture = std::make_unique<JpegPicture>(bytes);
    if (!picture->ReadSegments())
        return Status::Damaged;
    return OpenResult(std::move(picture));
}

Status EncodeJpeg(const Encoding& picture, std::vector<uint8_t>& out)
{
    if (picture.Width > 65500 || picture.Height > 65500)
        return Status::TooLarge;
    jpeg_compress_struct info = {};
    JpegErrors errors = {};
    unsigned char* volatile written = nullptr;
    unsigned char* buffer = nullptr;
    unsigned long size = 0;
    info.err = jpeg_std_error(&errors.Manager);
    errors.Manager.error_exit = FailJpeg;
    errors.Manager.output_message = KeepQuiet;
    if (setjmp(errors.Escape))
    {
        jpeg_destroy_compress(&info);
        free(written);
        return Status::OutOfMemory;
    }
    jpeg_create_compress(&info);
    jpeg_mem_dest(&info, &buffer, &size);
    info.image_width = picture.Width;
    info.image_height = picture.Height;
    info.input_components = 4;
    info.in_color_space = JCS_EXT_BGRX;
    jpeg_set_defaults(&info);
    jpeg_set_quality(&info, std::max(1, std::min(100, picture.JpegQuality)), TRUE);
    info.comp_info[0].h_samp_factor = picture.JpegHorizontal;
    info.comp_info[0].v_samp_factor = picture.JpegVertical;
    info.density_unit = 1;
    info.X_density = static_cast<UINT16>(std::max(1.0, std::min(65535.0, picture.DpiX + 0.5)));
    info.Y_density = static_cast<UINT16>(std::max(1.0, std::min(65535.0, picture.DpiY + 0.5)));
    jpeg_start_compress(&info, TRUE);
    while (info.next_scanline < info.image_height)
    {
        JSAMPROW row = const_cast<uint8_t*>(picture.Bgra) + static_cast<size_t>(picture.Stride) * info.next_scanline;
        jpeg_write_scanlines(&info, &row, 1);
    }
    jpeg_finish_compress(&info);
    written = buffer;
    jpeg_destroy_compress(&info);
    out.assign(buffer, buffer + size);
    free(buffer);
    return Status::Ok;
}

}
}
