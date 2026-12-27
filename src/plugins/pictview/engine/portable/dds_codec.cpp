// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "picture_codec.h"

#include <algorithm>
#include <cstring>

namespace pictview
{
namespace portable
{
namespace
{

enum class Layout
{
    Masks,
    Bc1,
    Bc2,
    Bc3,
};

struct Place
{
    size_t At = 0;
    size_t Size = 0;
};

uint8_t Scale(uint32_t pixel, uint32_t mask, uint8_t missing)
{
    if (mask == 0)
        return missing;
    int shift = 0;
    while (((mask >> shift) & 1) == 0)
        ++shift;
    const uint64_t most = mask >> shift;
    return static_cast<uint8_t>((static_cast<uint64_t>((pixel & mask) >> shift) * 255 + most / 2) / most);
}

void ColorBlock(const uint8_t* block, bool cutout, uint8_t out[16][4])
{
    const uint32_t first = Le16(block);
    const uint32_t second = Le16(block + 2);
    uint8_t color[4][4];
    auto widen = [](uint32_t value, uint8_t* to) {
        const uint32_t r = value >> 11;
        const uint32_t g = (value >> 5) & 63;
        const uint32_t b = value & 31;
        to[0] = static_cast<uint8_t>((b << 3) | (b >> 2));
        to[1] = static_cast<uint8_t>((g << 2) | (g >> 4));
        to[2] = static_cast<uint8_t>((r << 3) | (r >> 2));
        to[3] = 255;
    };
    widen(first, color[0]);
    widen(second, color[1]);
    const bool four = !cutout || first > second;
    for (int c = 0; c < 3; ++c)
    {
        const int a = color[0][c];
        const int b = color[1][c];
        color[2][c] = static_cast<uint8_t>(four ? (2 * a + b + 1) / 3 : (a + b + 1) / 2);
        color[3][c] = static_cast<uint8_t>(four ? (a + 2 * b + 1) / 3 : 0);
    }
    color[2][3] = 255;
    color[3][3] = four ? 255 : 0;
    const uint32_t bits = Le32(block + 4);
    for (int i = 0; i < 16; ++i)
        memcpy(out[i], color[(bits >> (i * 2)) & 3], 4);
}

void AlphaBlock(const uint8_t* block, uint8_t out[16][4])
{
    const int a = block[0];
    const int b = block[1];
    uint8_t alpha[8] = {block[0], block[1]};
    if (a > b)
    {
        for (int i = 1; i < 7; ++i)
            alpha[i + 1] = static_cast<uint8_t>(((7 - i) * a + i * b + 3) / 7);
    }
    else
    {
        for (int i = 1; i < 5; ++i)
            alpha[i + 1] = static_cast<uint8_t>(((5 - i) * a + i * b + 2) / 5);
        alpha[6] = 0;
        alpha[7] = 255;
    }
    uint64_t bits = 0;
    for (int i = 0; i < 6; ++i)
        bits |= static_cast<uint64_t>(block[2 + i]) << (8 * i);
    for (int i = 0; i < 16; ++i)
        out[i][3] = alpha[(bits >> (i * 3)) & 7];
}

class DdsPicture final : public Picture
{
public:
    explicit DdsPicture(Bytes bytes) : m_bytes(std::move(bytes)) { Format = Container::Dds; }

    Status ReadHeader();
    Status Decode(uint32_t index, const DecodeRequest& request, Pixels& pixels) override;

private:
    Bytes m_bytes;
    Layout m_layout = Layout::Masks;
    bool m_premultiplied = false;
    bool m_gray = false;
    uint32_t m_bits = 32;
    uint32_t m_masks[4] = {};
    std::vector<Place> m_places;
};

Status DdsPicture::ReadHeader()
{
    const uint8_t* data = m_bytes->data();
    const size_t size = m_bytes->size();
    if (Le32(data + 4) != 124)
        return Status::Damaged;
    const uint32_t height = Le32(data + 12);
    const uint32_t width = Le32(data + 16);
    const uint32_t flags = Le32(data + 80);
    const uint32_t code = Le32(data + 84);
    const uint32_t cube = Le32(data + 112);
    uint32_t depth = (cube & 0x200000) != 0 ? std::max<uint32_t>(1, Le32(data + 24)) : 1;
    uint32_t levels = std::max<uint32_t>(1, Le32(data + 28));
    uint32_t textures = 1;
    if ((cube & 0x200) != 0)
    {
        textures = 0;
        for (uint32_t face = 0x400; face <= 0x8000; face <<= 1)
            textures += (cube & face) != 0;
        textures = std::max<uint32_t>(1, textures);
    }
    size_t at = 128;
    uint32_t channels = 4;
    auto masks = [&](uint32_t bits, uint32_t red, uint32_t green, uint32_t blue, uint32_t alpha) {
        m_layout = Layout::Masks;
        m_bits = bits;
        m_masks[0] = red;
        m_masks[1] = green;
        m_masks[2] = blue;
        m_masks[3] = alpha;
        channels = alpha != 0 ? 4 : 3;
    };
    auto fourcc = [](const char* name) { return Le32(reinterpret_cast<const uint8_t*>(name)); };
    if ((flags & 4) != 0 && code == fourcc("DX10"))
    {
        if (size < 148)
            return Status::Damaged;
        const uint32_t format = Le32(data + 128);
        if ((Le32(data + 136) & 4) != 0)
            textures = 6;
        textures *= std::max<uint32_t>(1, std::min<uint32_t>(2048, Le32(data + 140)));
        m_premultiplied = (Le32(data + 144) & 7) == 2;
        at = 148;
        switch (format)
        {
        case 27:
        case 28:
        case 29:
            masks(32, 0xFF, 0xFF00, 0xFF0000, 0xFF000000);
            break;
        case 85:
            masks(16, 0xF800, 0x7E0, 0x1F, 0);
            break;
        case 86:
            masks(16, 0x7C00, 0x3E0, 0x1F, 0x8000);
            break;
        case 87:
        case 90:
        case 91:
            masks(32, 0xFF0000, 0xFF00, 0xFF, 0xFF000000);
            break;
        case 88:
        case 92:
        case 93:
            masks(32, 0xFF0000, 0xFF00, 0xFF, 0);
            break;
        case 70:
        case 71:
        case 72:
            m_layout = Layout::Bc1;
            break;
        case 73:
        case 74:
        case 75:
            m_layout = Layout::Bc2;
            break;
        case 76:
        case 77:
        case 78:
            m_layout = Layout::Bc3;
            break;
        default:
            return Status::Unsupported;
        }
    }
    else if ((flags & 4) != 0)
    {
        if (code == fourcc("DXT1"))
            m_layout = Layout::Bc1;
        else if (code == fourcc("DXT2") || code == fourcc("DXT3"))
            m_layout = Layout::Bc2;
        else if (code == fourcc("DXT4") || code == fourcc("DXT5"))
            m_layout = Layout::Bc3;
        else
            return Status::Unsupported;
        m_premultiplied = code == fourcc("DXT2") || code == fourcc("DXT4");
    }
    else
    {
        const uint32_t bits = Le32(data + 88);
        if (bits != 8 && bits != 16 && bits != 24 && bits != 32)
            return Status::Unsupported;
        const uint32_t alpha = (flags & 3) != 0 ? Le32(data + 104) : 0;
        if ((flags & 0x20000) != 0)
        {
            masks(bits, Le32(data + 92), 0, 0, alpha);
            m_gray = true;
            channels = alpha != 0 ? 4 : 1;
        }
        else if ((flags & 0x42) != 0)
        {
            masks(bits, Le32(data + 92), Le32(data + 96), Le32(data + 100), alpha);
        }
        else
        {
            return Status::Unsupported;
        }
    }
    if (width == 0 || height == 0)
        return Status::Damaged;
    levels = std::min<uint32_t>(levels, 32);

    const bool blocks = m_layout != Layout::Masks;
    for (uint32_t texture = 0; texture < textures; ++texture)
    {
        uint32_t slices = depth;
        for (uint32_t level = 0; level < levels; ++level)
        {
            const uint32_t w = std::max<uint32_t>(1, width >> level);
            const uint32_t h = std::max<uint32_t>(1, height >> level);
            const uint64_t rowBytes = blocks ? ((static_cast<uint64_t>(w) + 3) / 4) * (m_layout == Layout::Bc1 ? 8 : 16)
                                             : (static_cast<uint64_t>(w) * m_bits + 7) / 8;
            const uint64_t rows = blocks ? (static_cast<uint64_t>(h) + 3) / 4 : h;
            for (uint32_t slice = 0; slice < slices; ++slice)
            {
                if (Frames.size() == 65535)
                    return Status::Ok;
                if (at > size || rowBytes > (size - at) / rows)
                    return Frames.empty() ? Status::Damaged : Status::Ok;
                const size_t bytes = static_cast<size_t>(rowBytes * rows);
                Frame frame;
                frame.Width = w;
                frame.Height = h;
                frame.BitsPerPixel = blocks ? (m_layout == Layout::Bc1 ? 4 : 8) : m_bits;
                frame.Channels = channels;
                Frames.push_back(frame);
                m_places.push_back({at, bytes});
                at += bytes;
            }
            slices = std::max<uint32_t>(1, slices / 2);
        }
    }
    return Status::Ok;
}

Status DdsPicture::Decode(uint32_t index, const DecodeRequest& request, Pixels& pixels)
{
    const Frame& frame = Frames[index];
    if (!request.Limit.Allow(frame.Width, frame.Height))
        return Status::TooLarge;
    if (Status allocated = pixels.Allocate(frame.Width, frame.Height); allocated != Status::Ok)
        return allocated;
    const uint8_t* in = m_bytes->data() + m_places[index].At;
    const size_t stride = static_cast<size_t>(frame.Width) * 4;
    if (m_layout == Layout::Masks)
    {
        const uint32_t bytes = m_bits / 8;
        for (uint32_t y = 0; y < frame.Height; ++y)
        {
            uint8_t* out = pixels.Bgra.data() + stride * y;
            for (uint32_t x = 0; x < frame.Width; ++x, out += 4, in += bytes)
            {
                uint32_t pixel = 0;
                for (uint32_t i = 0; i < bytes; ++i)
                    pixel |= static_cast<uint32_t>(in[i]) << (8 * i);
                out[2] = Scale(pixel, m_masks[0], 0);
                out[1] = m_gray ? out[2] : Scale(pixel, m_masks[1], 0);
                out[0] = m_gray ? out[2] : Scale(pixel, m_masks[2], 0);
                out[3] = Scale(pixel, m_masks[3], 255);
            }
            if (request.Progress && !request.Progress(y + 1, frame.Height))
                return Status::Canceled;
        }
    }
    else
    {
        for (uint32_t y = 0; y < frame.Height; y += 4)
        {
            for (uint32_t x = 0; x < frame.Width; x += 4)
            {
                uint8_t block[16][4];
                if (m_layout == Layout::Bc1)
                {
                    ColorBlock(in, true, block);
                    in += 8;
                }
                else
                {
                    ColorBlock(in + 8, false, block);
                    if (m_layout == Layout::Bc2)
                    {
                        for (int i = 0; i < 16; ++i)
                            block[i][3] = static_cast<uint8_t>(((in[i / 2] >> ((i & 1) * 4)) & 15) * 17);
                    }
                    else
                    {
                        AlphaBlock(in, block);
                    }
                    in += 16;
                }
                const uint32_t columns = std::min<uint32_t>(4, frame.Width - x);
                for (uint32_t row = 0; row < 4 && y + row < frame.Height; ++row)
                    memcpy(pixels.Bgra.data() + stride * (y + row) + static_cast<size_t>(x) * 4, block[row * 4], columns * 4);
            }
            if (request.Progress && !request.Progress(std::min(y + 4, frame.Height), frame.Height))
                return Status::Canceled;
        }
    }
    if (m_premultiplied)
        Unpremultiply(pixels.Bgra);
    return Status::Ok;
}

}

OpenResult OpenDds(const Bytes& bytes)
{
    if (bytes->size() < 128 || memcmp(bytes->data(), "DDS ", 4) != 0)
        return Status::NotThisFormat;
    auto picture = std::make_unique<DdsPicture>(bytes);
    if (Status read = picture->ReadHeader(); read != Status::Ok)
        return read;
    return OpenResult(std::move(picture));
}

}
}
