// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "picture_codec.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <utility>

namespace pictview
{
namespace portable
{
namespace
{

struct Dib
{
    uint32_t Width = 0;
    uint32_t Height = 0;
    bool TopDown = false;
    uint32_t Bits = 0;
    uint32_t Compression = 0;
    uint32_t Masks[4] = {};
    size_t PaletteAt = 0;
    uint32_t PaletteEntry = 4;
    uint32_t PaletteCount = 0;
    size_t End = 0;
    double DpiX = 96.0;
    double DpiY = 96.0;

    size_t Stride() const { return (static_cast<size_t>(Width) * Bits + 31) / 32 * 4; }
};

constexpr uint32_t kRgb = 0;
constexpr uint32_t kRle8 = 1;
constexpr uint32_t kRle4 = 2;
constexpr uint32_t kBitfields = 3;
constexpr uint32_t kAlphaBitfields = 6;

Status ReadDibHeader(const uint8_t* data, size_t size, size_t at, bool icon, Dib& dib)
{
    if (at > size || size - at < 12)
        return Status::Damaged;
    const uint8_t* p = data + at;
    const uint32_t length = Le32(p);
    if (length == 12)
    {
        dib.Width = Le16(p + 4);
        dib.Height = Le16(p + 6);
        dib.Bits = Le16(p + 10);
        dib.PaletteEntry = 3;
    }
    else
    {
        if (length < 40 || length > size - at)
            return Status::Damaged;
        const int32_t width = static_cast<int32_t>(Le32(p + 4));
        const int32_t height = static_cast<int32_t>(Le32(p + 8));
        if (width <= 0 || height == 0 || height == INT32_MIN)
            return Status::Damaged;
        dib.Width = static_cast<uint32_t>(width);
        dib.Height = static_cast<uint32_t>(std::abs(height));
        dib.TopDown = height < 0;
        dib.Bits = Le16(p + 14);
        dib.Compression = Le32(p + 16);
        const int32_t x = static_cast<int32_t>(Le32(p + 24));
        const int32_t y = static_cast<int32_t>(Le32(p + 28));
        if (x > 0 && y > 0)
        {
            dib.DpiX = x * 0.0254;
            dib.DpiY = y * 0.0254;
        }
        dib.PaletteCount = Le32(p + 32);
    }
    if (icon)
        dib.Height /= 2;
    if (dib.Width == 0 || dib.Height == 0)
        return Status::Damaged;
    if (dib.Bits != 1 && dib.Bits != 4 && dib.Bits != 8 && dib.Bits != 16 && dib.Bits != 24 && dib.Bits != 32)
        return Status::Unsupported;

    size_t next = at + length;
    const bool fields = dib.Compression == kBitfields || dib.Compression == kAlphaBitfields;
    if (fields && (dib.Bits == 16 || dib.Bits == 32))
    {
        const size_t masks = at + 40;
        const size_t count = length >= 56 || dib.Compression == kAlphaBitfields ? 4 : 3;
        if (masks + count * 4 > size)
            return Status::Damaged;
        for (size_t i = 0; i < count; ++i)
            dib.Masks[i] = Le32(data + masks + i * 4);
        if (length == 40)
            next += count * 4;
    }
    else if (dib.Bits == 16 && dib.Compression == kRgb)
    {
        dib.Masks[0] = 0x7C00;
        dib.Masks[1] = 0x03E0;
        dib.Masks[2] = 0x001F;
    }
    else if (dib.Bits == 32 && dib.Compression == kRgb)
    {
        dib.Masks[0] = 0x00FF0000;
        dib.Masks[1] = 0x0000FF00;
        dib.Masks[2] = 0x000000FF;
    }
    else if (dib.Compression != kRgb && !(dib.Compression == kRle8 && dib.Bits == 8) && !(dib.Compression == kRle4 && dib.Bits == 4))
    {
        return Status::Unsupported;
    }

    if (dib.Bits <= 8)
    {
        const uint32_t most = 1u << dib.Bits;
        if (dib.PaletteCount == 0 || dib.PaletteCount > most)
            dib.PaletteCount = most;
        dib.PaletteAt = next;
    }
    else if (dib.PaletteCount > 256)
    {
        dib.PaletteCount = 0;
    }
    dib.End = next + static_cast<size_t>(dib.PaletteCount) * dib.PaletteEntry;
    if (next > size || (dib.Bits <= 8 && dib.End > size && icon))
        return Status::Damaged;
    return Status::Ok;
}

struct Channel
{
    uint32_t Mask = 0;
    int Shift = 0;
    int Bits = 0;

    explicit Channel(uint32_t mask) : Mask(mask)
    {
        if (mask == 0)
            return;
        while (((mask >> Shift) & 1) == 0)
            ++Shift;
        while (Shift + Bits < 32 && ((mask >> (Shift + Bits)) & 1) != 0)
            ++Bits;
    }
    uint8_t Get(uint32_t pixel) const
    {
        if (Bits == 0)
            return 0;
        uint32_t value = (pixel & Mask) >> Shift;
        if (Bits >= 8)
            return static_cast<uint8_t>(value >> (Bits - 8));
        uint32_t wide = value << (8 - Bits);
        for (int have = Bits; have < 8; have *= 2)
            wide |= wide >> have;
        return static_cast<uint8_t>(wide);
    }
};

bool UnpackRle(const uint8_t* data, size_t size, const Dib& dib, std::vector<uint8_t>& indices)
{
    const bool four = dib.Compression == kRle4;
    uint32_t x = 0;
    uint32_t y = 0;
    size_t at = 0;
    auto put = [&](uint8_t index) {
        if (x < dib.Width && y < dib.Height)
            indices[static_cast<size_t>(dib.Height - 1 - y) * dib.Width + x] = index;
        ++x;
    };
    while (at + 2 <= size && y < dib.Height)
    {
        const uint32_t count = data[at];
        const uint8_t value = data[at + 1];
        at += 2;
        if (count != 0)
        {
            for (uint32_t i = 0; i < count; ++i)
                put(four ? ((i & 1) != 0 ? value & 15 : value >> 4) : value);
        }
        else if (value == 0)
        {
            x = 0;
            ++y;
        }
        else if (value == 1)
        {
            return true;
        }
        else if (value == 2)
        {
            if (at + 2 > size)
                return false;
            x += data[at];
            y += data[at + 1];
            at += 2;
        }
        else
        {
            const size_t bytes = four ? (value + 1u) / 2 : value;
            if (bytes > size - at)
                return false;
            for (uint32_t i = 0; i < value; ++i)
                put(four ? ((i & 1) != 0 ? data[at + i / 2] & 15 : data[at + i / 2] >> 4) : data[at + i]);
            at += (bytes + 1) & ~static_cast<size_t>(1);
        }
    }
    return y >= dib.Height;
}

Status DecodeDib(const uint8_t* data, size_t size, size_t bitsAt, const Dib& dib, bool alphaByte, const DecodeRequest& request,
                 Pixels& pixels)
{
    if (!request.Limit.Allow(dib.Width, dib.Height))
        return Status::TooLarge;
    const size_t stride = dib.Stride();
    const bool packed = dib.Compression == kRle8 || dib.Compression == kRle4;
    if (bitsAt > size || (!packed && stride > (size - bitsAt) / dib.Height))
        return Status::Damaged;
    if (Status allocated = pixels.Allocate(dib.Width, dib.Height); allocated != Status::Ok)
        return allocated;

    uint8_t palette[256][4] = {};
    for (auto& color : palette)
        color[3] = 255;
    if (dib.Bits <= 8)
    {
        for (uint32_t i = 0; i < dib.PaletteCount; ++i)
        {
            const size_t at = dib.PaletteAt + static_cast<size_t>(i) * dib.PaletteEntry;
            if (at + 3 > size)
                break;
            memcpy(palette[i], data + at, 3);
        }
    }
    std::vector<uint8_t> indices;
    if (dib.Bits <= 8 && (packed || request.KeepIndices))
        indices.assign(static_cast<size_t>(dib.Width) * dib.Height, 0);
    if (packed && !UnpackRle(data + bitsAt, size - bitsAt, dib, indices))
        return Status::Damaged;

    const Channel red(dib.Masks[0]);
    const Channel green(dib.Masks[1]);
    const Channel blue(dib.Masks[2]);
    const Channel alpha(dib.Masks[3]);
    for (uint32_t y = 0; y < dib.Height; ++y)
    {
        const uint8_t* in = packed ? nullptr : data + bitsAt + stride * (dib.TopDown ? y : dib.Height - 1 - y);
        uint8_t* out = pixels.Bgra.data() + static_cast<size_t>(dib.Width) * 4 * y;
        for (uint32_t x = 0; x < dib.Width; ++x, out += 4)
        {
            if (dib.Bits <= 8)
            {
                const size_t place = static_cast<size_t>(y) * dib.Width + x;
                uint8_t index;
                if (packed)
                    index = indices[place];
                else
                    index = static_cast<uint8_t>((in[static_cast<size_t>(x) * dib.Bits / 8] >>
                                                  (8 - dib.Bits - (x * dib.Bits) % 8)) &
                                                 ((1u << dib.Bits) - 1));
                if (!indices.empty())
                    indices[place] = index;
                memcpy(out, palette[index], 4);
            }
            else if (dib.Bits == 24)
            {
                memcpy(out, in + static_cast<size_t>(x) * 3, 3);
                out[3] = 255;
            }
            else
            {
                const uint32_t pixel = dib.Bits == 16 ? Le16(in + static_cast<size_t>(x) * 2) : Le32(in + static_cast<size_t>(x) * 4);
                out[0] = blue.Get(pixel);
                out[1] = green.Get(pixel);
                out[2] = red.Get(pixel);
                out[3] = alphaByte ? static_cast<uint8_t>(pixel >> 24) : alpha.Mask != 0 ? alpha.Get(pixel) : 255;
            }
        }
        if (request.Progress && !request.Progress(y + 1, dib.Height))
            return Status::Canceled;
    }
    if (request.KeepIndices)
        pixels.Indices = std::move(indices);
    return Status::Ok;
}

void DescribeDib(const Dib& dib, Frame& frame)
{
    frame.Width = dib.Width;
    frame.Height = dib.Height;
    frame.DpiX = dib.DpiX;
    frame.DpiY = dib.DpiY;
    frame.BitsPerPixel = dib.Bits;
    frame.Channels = dib.Bits <= 8 ? 1 : dib.Masks[3] != 0 ? 4 : 3;
    frame.Kind = dib.Bits <= 8 ? Colors::Indexed
                 : dib.Bits == 16 && dib.Masks[1] == 0x03E0 ? Colors::Bgr555
                                                           : Colors::Other;
}

class BmpPicture final : public Picture
{
public:
    explicit BmpPicture(Bytes bytes) : m_bytes(std::move(bytes)) { Format = Container::Bmp; }

    Status ReadHeader()
    {
        const Status read = ReadDibHeader(m_bytes->data(), m_bytes->size(), 14, false, m_dib);
        if (read != Status::Ok)
            return read;
        m_bits = Le32(m_bytes->data() + 10);
        if (m_bits < 14 + 12)
            m_bits = m_dib.End;
        Frame frame;
        DescribeDib(m_dib, frame);
        Frames.push_back(frame);
        return Status::Ok;
    }

    Status Decode(uint32_t, const DecodeRequest& request, Pixels& pixels) override
    {
        return DecodeDib(m_bytes->data(), m_bytes->size(), m_bits, m_dib, false, request, pixels);
    }

private:
    Bytes m_bytes;
    Dib m_dib;
    size_t m_bits = 0;
};

class IcoPicture final : public Picture
{
public:
    explicit IcoPicture(Bytes bytes) : m_bytes(std::move(bytes)) { Format = Container::Ico; }

    Status ReadDirectory()
    {
        const std::vector<uint8_t>& data = *m_bytes;
        const uint32_t count = Le16(data.data() + 4);
        std::map<std::pair<size_t, size_t>, std::shared_ptr<Picture>> pngs;
        size_t copied = 0;
        for (uint32_t i = 0; i < count; ++i)
        {
            const size_t entry = 6 + static_cast<size_t>(i) * 16;
            if (entry + 16 > data.size())
                return Status::Damaged;
            Image image;
            image.Size = Le32(data.data() + entry + 8);
            image.At = Le32(data.data() + entry + 12);
            if (image.At > data.size() || image.Size > data.size() - image.At || image.Size < 12)
                return Status::Damaged;
            Frame frame;
            auto part = [&] {
                return std::make_shared<const std::vector<uint8_t>>(data.begin() + static_cast<std::ptrdiff_t>(image.At),
                                                                    data.begin() + static_cast<std::ptrdiff_t>(image.At + image.Size));
            };
            if (memcmp(data.data() + image.At, "\x89PNG", 4) == 0)
            {
                std::shared_ptr<Picture>& known = pngs[{image.At, image.Size}];
                if (!known)
                {
                    copied += image.Size;
                    if (copied > data.size())
                        return Status::Damaged;
                    OpenResult png = OpenPng(part());
                    if (png.Result != Status::Ok)
                        return png.Result;
                    known = std::move(png.File);
                }
                image.Png = known;
                frame = image.Png->Frames[0];
            }
            else
            {
                const Status read = ReadDibHeader(data.data() + image.At, image.Size, 0, true, image.Bitmap);
                if (read != Status::Ok)
                    return read;
                DescribeDib(image.Bitmap, frame);
            }
            frame.Kind = Colors::Other;
            frame.BitsPerPixel = 32;
            frame.Channels = 4;
            m_images.push_back(std::move(image));
            Frames.push_back(std::move(frame));
        }
        return Frames.empty() ? Status::Damaged : Status::Ok;
    }

    Status Decode(uint32_t index, const DecodeRequest& request, Pixels& pixels) override
    {
        const Image& image = m_images[index];
        DecodeRequest colors = request;
        colors.KeepIndices = false;
        if (image.Png)
            return image.Png->Decode(0, colors, pixels);
        const uint8_t* data = m_bytes->data() + image.At;
        const Dib& dib = image.Bitmap;
        const bool deep = dib.Bits == 32;
        const Status decoded = DecodeDib(data, image.Size, dib.End, dib, deep, colors, pixels);
        if (decoded != Status::Ok)
            return decoded;
        if (deep)
        {
            for (size_t i = 3; i < pixels.Bgra.size(); i += 4)
            {
                if (pixels.Bgra[i] != 0)
                    return Status::Ok;
            }
            for (size_t i = 3; i < pixels.Bgra.size(); i += 4)
                pixels.Bgra[i] = 255;
        }
        const size_t mask = dib.End + dib.Stride() * dib.Height;
        const size_t stride = (static_cast<size_t>(dib.Width) + 31) / 32 * 4;
        if (mask > image.Size || stride > (image.Size - mask) / dib.Height)
            return Status::Ok;
        for (uint32_t y = 0; y < dib.Height; ++y)
        {
            const uint8_t* bits = data + mask + stride * (dib.TopDown ? y : dib.Height - 1 - y);
            uint8_t* out = pixels.Bgra.data() + static_cast<size_t>(dib.Width) * 4 * y;
            for (uint32_t x = 0; x < dib.Width; ++x)
            {
                if ((bits[x / 8] & (0x80 >> (x % 8))) != 0)
                    out[static_cast<size_t>(x) * 4 + 3] = 0;
            }
        }
        return Status::Ok;
    }

private:
    struct Image
    {
        size_t At = 0;
        size_t Size = 0;
        Dib Bitmap;
        std::shared_ptr<Picture> Png;
    };

    Bytes m_bytes;
    std::vector<Image> m_images;
};

void Put16(std::vector<uint8_t>& out, uint32_t value)
{
    out.push_back(static_cast<uint8_t>(value));
    out.push_back(static_cast<uint8_t>(value >> 8));
}

void Put32(std::vector<uint8_t>& out, uint32_t value)
{
    Put16(out, value & 0xFFFF);
    Put16(out, value >> 16);
}

}

OpenResult OpenBmp(const Bytes& bytes)
{
    if (bytes->size() < 26 || (*bytes)[0] != 'B' || (*bytes)[1] != 'M')
        return Status::NotThisFormat;
    auto picture = std::make_unique<BmpPicture>(bytes);
    if (Status read = picture->ReadHeader(); read != Status::Ok)
        return read;
    return OpenResult(std::move(picture));
}

OpenResult OpenIco(const Bytes& bytes)
{
    const std::vector<uint8_t>& data = *bytes;
    if (data.size() < 22 || Le16(data.data()) != 0 || Le16(data.data() + 2) != 1 || Le16(data.data() + 4) == 0)
        return Status::NotThisFormat;
    auto picture = std::make_unique<IcoPicture>(bytes);
    if (Status read = picture->ReadDirectory(); read != Status::Ok)
        return read;
    return OpenResult(std::move(picture));
}

Status EncodeBmp(const Encoding& picture, std::vector<uint8_t>& out)
{
    const uint64_t stride = (static_cast<uint64_t>(picture.Width) * 3 + 3) / 4 * 4;
    const uint64_t bits = stride * picture.Height;
    if (bits + 54 > 0xFFFFFFFFull || picture.Width > INT32_MAX || picture.Height > INT32_MAX)
        return Status::TooLarge;
    out.clear();
    out.reserve(static_cast<size_t>(bits) + 54);
    out.push_back('B');
    out.push_back('M');
    Put32(out, static_cast<uint32_t>(bits + 54));
    Put32(out, 0);
    Put32(out, 54);
    Put32(out, 40);
    Put32(out, picture.Width);
    Put32(out, picture.Height);
    Put16(out, 1);
    Put16(out, 24);
    Put32(out, kRgb);
    Put32(out, static_cast<uint32_t>(bits));
    Put32(out, static_cast<uint32_t>(std::lround(picture.DpiX / 0.0254)));
    Put32(out, static_cast<uint32_t>(std::lround(picture.DpiY / 0.0254)));
    Put32(out, 0);
    Put32(out, 0);
    out.resize(static_cast<size_t>(bits) + 54);
    for (uint32_t y = 0; y < picture.Height; ++y)
    {
        const uint8_t* in = picture.Bgra + static_cast<size_t>(picture.Stride) * y;
        uint8_t* row = out.data() + 54 + static_cast<size_t>(stride) * (picture.Height - 1 - y);
        for (uint32_t x = 0; x < picture.Width; ++x)
            memcpy(row + static_cast<size_t>(x) * 3, in + static_cast<size_t>(x) * 4, 3);
    }
    return Status::Ok;
}

}
}
