// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "picture_codec.h"

#include <algorithm>
#include <cstring>
#include <map>

#include <gif_lib.h>

namespace pictview
{
namespace portable
{
namespace
{

struct Source
{
    const uint8_t* Data;
    size_t Size;
    size_t Head;
    size_t Jump;
    size_t At;
};

int ReadBytes(GifFileType* gif, GifByteType* out, int count)
{
    Source* source = static_cast<Source*>(gif->UserData);
    int done = 0;
    while (done < count)
    {
        if (source->At == source->Head && source->Jump > source->Head)
        {
            source->At = source->Jump;
            source->Jump = 0;
            source->Head = source->Size;
        }
        if (source->At >= source->Head)
            break;
        const size_t part = std::min(static_cast<size_t>(count - done), source->Head - source->At);
        memcpy(out + done, source->Data + source->At, part);
        source->At += part;
        done += static_cast<int>(part);
    }
    return done;
}

class GifPicture final : public Picture
{
public:
    explicit GifPicture(Bytes bytes) : m_bytes(std::move(bytes)) { Format = Container::Gif; }

    Status ReadBlocks();
    Status Decode(uint32_t index, const DecodeRequest& request, Pixels& pixels) override;

private:
    struct Place
    {
        size_t At = 0;
        int Transparent = -1;
    };

    Bytes m_bytes;
    size_t m_head = 0;
    std::vector<Place> m_places;
};

Status GifPicture::ReadBlocks()
{
    const std::vector<uint8_t>& data = *m_bytes;
    CanvasWidth = Le16(data.data() + 6);
    CanvasHeight = Le16(data.data() + 8);
    auto table = [](uint8_t flags) { return (flags & 0x80) != 0 ? size_t(3) << ((flags & 7) + 1) : size_t(0); };
    size_t at = 13 + table(data[10]);
    m_head = at;
    Frame next;
    Place place;
    std::string comment;
    auto skipBlocks = [&](std::string* text) {
        while (at < data.size() && data[at] != 0)
        {
            const size_t length = data[at];
            if (text != nullptr && at + 1 + length <= data.size())
                text->append(reinterpret_cast<const char*>(data.data() + at + 1), length);
            at += 1 + length;
        }
        ++at;
    };
    while (at < data.size() && data[at] != 0x3B)
    {
        if (data[at] == 0x21)
        {
            if (at + 2 > data.size())
                break;
            const uint8_t label = data[at + 1];
            at += 2;
            if (label == 0xF9 && at + 6 <= data.size() && data[at] == 4)
            {
                next.Disposal = (data[at + 1] >> 2) & 7;
                next.DelayMilliseconds = static_cast<int>(Le16(data.data() + at + 2)) * 10;
                place.Transparent = (data[at + 1] & 1) != 0 ? data[at + 4] : -1;
            }
            skipBlocks(label == 0xFE ? &comment : nullptr);
        }
        else if (data[at] == 0x2C)
        {
            if (at + 11 > data.size())
                break;
            place.At = at;
            next.Left = Le16(data.data() + at + 1);
            next.Top = Le16(data.data() + at + 3);
            next.Width = Le16(data.data() + at + 5);
            next.Height = Le16(data.data() + at + 7);
            next.Kind = Colors::Indexed;
            next.BitsPerPixel = 8;
            next.Channels = 1;
            at += 10 + table(data[at + 9]) + 1;
            skipBlocks(nullptr);
            if (next.Width == 0 || next.Height == 0)
                return Status::Damaged;
            Frames.push_back(next);
            m_places.push_back(place);
            next = Frame();
            place = Place();
        }
        else
        {
            break;
        }
    }
    if (Frames.empty())
        return Status::Damaged;
    Frames[0].Comment = comment.c_str();
    return Status::Ok;
}

Status GifPicture::Decode(uint32_t index, const DecodeRequest& request, Pixels& pixels)
{
    const Frame& frame = Frames[index];
    if (!request.Limit.Allow(frame.Width, frame.Height))
        return Status::TooLarge;
    Source source = {m_bytes->data(), m_bytes->size(), m_head, m_places[index].At, 0};
    if (source.Jump == source.Head)
        source.Head = source.Size;
    int error = 0;
    std::unique_ptr<GifFileType, void (*)(GifFileType*)> gif(DGifOpen(&source, ReadBytes, &error), [](GifFileType* file) {
        if (file != nullptr)
            DGifCloseFile(file, nullptr);
    });
    if (!gif)
        return error == D_GIF_ERR_NOT_ENOUGH_MEM ? Status::OutOfMemory : Status::Damaged;
    GifRecordType record = UNDEFINED_RECORD_TYPE;
    if (DGifGetRecordType(gif.get(), &record) == GIF_ERROR || record != IMAGE_DESC_RECORD_TYPE ||
        DGifGetImageDesc(gif.get()) == GIF_ERROR)
        return Status::Damaged;
    const ColorMapObject* colors = gif->Image.ColorMap != nullptr ? gif->Image.ColorMap : gif->SColorMap;
    uint8_t palette[256][4] = {};
    for (int i = 0; i < 256; ++i)
    {
        if (colors != nullptr && i < colors->ColorCount)
        {
            palette[i][0] = colors->Colors[i].Blue;
            palette[i][1] = colors->Colors[i].Green;
            palette[i][2] = colors->Colors[i].Red;
        }
        palette[i][3] = i == m_places[index].Transparent ? 0 : 255;
    }
    if (Status allocated = pixels.Allocate(frame.Width, frame.Height); allocated != Status::Ok)
        return allocated;
    if (request.KeepIndices)
        pixels.Indices.assign(static_cast<size_t>(frame.Width) * frame.Height, 0);
    std::vector<uint8_t> line(frame.Width);
    static constexpr uint32_t kStart[] = {0, 4, 2, 1};
    static constexpr uint32_t kStep[] = {8, 8, 4, 2};
    const bool interlaced = gif->Image.Interlace;
    uint32_t done = 0;
    for (int pass = 0; pass < (interlaced ? 4 : 1); ++pass)
    {
        for (uint32_t y = interlaced ? kStart[pass] : 0; y < frame.Height; y += interlaced ? kStep[pass] : 1)
        {
            if (DGifGetLine(gif.get(), line.data(), static_cast<int>(frame.Width)) == GIF_ERROR)
                return done != 0 ? Status::Ok : Status::Damaged;
            uint8_t* out = pixels.Bgra.data() + static_cast<size_t>(frame.Width) * 4 * y;
            for (uint32_t x = 0; x < frame.Width; ++x)
                memcpy(out + static_cast<size_t>(x) * 4, palette[line[x]], 4);
            if (request.KeepIndices)
                memcpy(pixels.Indices.data() + static_cast<size_t>(frame.Width) * y, line.data(), line.size());
            ++done;
            if (request.Progress && !request.Progress(done, frame.Height))
                return Status::Canceled;
        }
    }
    return Status::Ok;
}

class Palette
{
public:
    explicit Palette(const Encoding& picture)
    {
        std::map<uint32_t, uint8_t> exact;
        bool few = true;
        for (uint32_t y = 0; y < picture.Height && few; ++y)
        {
            const uint8_t* row = picture.Bgra + static_cast<size_t>(picture.Stride) * y;
            for (uint32_t x = 0; x < picture.Width; ++x)
            {
                const uint32_t color = Le32(row + static_cast<size_t>(x) * 4) & 0xFFFFFF;
                if (exact.count(color) != 0)
                    continue;
                if (exact.size() == 256)
                {
                    few = false;
                    break;
                }
                const uint8_t index = static_cast<uint8_t>(exact.size());
                exact.emplace(color, index);
            }
        }
        if (few)
        {
            m_exact = std::move(exact);
            Colors.resize(m_exact.size());
            for (const auto& [color, index] : m_exact)
                Colors[index] = color;
            return;
        }
        Cut(picture);
    }

    uint8_t Find(uint32_t color) const
    {
        if (!m_exact.empty())
            return m_exact.find(color)->second;
        return m_nearest[Cell(color)];
    }

    std::vector<uint32_t> Colors;

private:
    struct Entry
    {
        uint8_t Part[3];
        uint32_t Count;
    };
    struct Box
    {
        size_t First;
        size_t Last;
        uint64_t Count;
        int Widest;
        int Range;
    };

    static uint32_t Cell(uint32_t color) { return ((color >> 3) & 31) | ((color >> 6) & 0x3E0) | ((color >> 9) & 0x7C00); }

    static Box Measure(const std::vector<Entry>& entries, size_t first, size_t last)
    {
        Box box = {first, last, 0, 0, 0};
        uint8_t low[3] = {31, 31, 31};
        uint8_t high[3] = {};
        for (size_t i = first; i < last; ++i)
        {
            box.Count += entries[i].Count;
            for (int c = 0; c < 3; ++c)
            {
                low[c] = std::min(low[c], entries[i].Part[c]);
                high[c] = std::max(high[c], entries[i].Part[c]);
            }
        }
        for (int c = 0; c < 3; ++c)
        {
            if (high[c] - low[c] > box.Range)
            {
                box.Range = high[c] - low[c];
                box.Widest = c;
            }
        }
        return box;
    }

    void Cut(const Encoding& picture)
    {
        std::vector<uint32_t> counts(32768);
        std::vector<uint64_t> sums(32768 * 3);
        for (uint32_t y = 0; y < picture.Height; ++y)
        {
            const uint8_t* row = picture.Bgra + static_cast<size_t>(picture.Stride) * y;
            for (uint32_t x = 0; x < picture.Width; ++x)
            {
                const uint8_t* pixel = row + static_cast<size_t>(x) * 4;
                const size_t cell = Cell(Le32(pixel));
                ++counts[cell];
                for (size_t c = 0; c < 3; ++c)
                    sums[cell * 3 + c] += pixel[c];
            }
        }
        std::vector<Entry> entries;
        for (uint32_t cell = 0; cell < 32768; ++cell)
        {
            if (counts[cell] != 0)
                entries.push_back({{static_cast<uint8_t>(cell & 31), static_cast<uint8_t>((cell >> 5) & 31),
                                    static_cast<uint8_t>(cell >> 10)},
                                   counts[cell]});
        }
        std::vector<Box> boxes = {Measure(entries, 0, entries.size())};
        while (boxes.size() < 256)
        {
            auto split = boxes.end();
            uint64_t weight = 0;
            for (auto box = boxes.begin(); box != boxes.end(); ++box)
            {
                if (box->Range != 0 && box->Count * static_cast<uint64_t>(box->Range) > weight)
                {
                    weight = box->Count * static_cast<uint64_t>(box->Range);
                    split = box;
                }
            }
            if (split == boxes.end())
                break;
            const Box box = *split;
            const int part = box.Widest;
            std::sort(entries.begin() + static_cast<std::ptrdiff_t>(box.First), entries.begin() + static_cast<std::ptrdiff_t>(box.Last),
                      [part](const Entry& a, const Entry& b) { return a.Part[part] < b.Part[part]; });
            uint64_t half = 0;
            size_t middle = box.First;
            while (middle + 1 < box.Last && (half + entries[middle].Count) * 2 <= box.Count)
                half += entries[middle++].Count;
            middle = std::max(middle, box.First + 1);
            *split = Measure(entries, box.First, middle);
            boxes.push_back(Measure(entries, middle, box.Last));
        }
        for (const Box& box : boxes)
        {
            uint64_t sum[3] = {};
            for (size_t i = box.First; i < box.Last; ++i)
            {
                const size_t cell = entries[i].Part[0] | (size_t(entries[i].Part[1]) << 5) | (size_t(entries[i].Part[2]) << 10);
                for (size_t c = 0; c < 3; ++c)
                    sum[c] += sums[cell * 3 + c];
            }
            uint32_t color = 0;
            for (int c = 0; c < 3; ++c)
                color |= static_cast<uint32_t>((sum[c] + box.Count / 2) / box.Count) << (8 * c);
            Colors.push_back(color);
        }
        m_nearest.resize(32768);
        for (const Entry& entry : entries)
        {
            const uint32_t cell = entry.Part[0] | (uint32_t(entry.Part[1]) << 5) | (uint32_t(entry.Part[2]) << 10);
            int best = INT32_MAX;
            for (size_t i = 0; i < Colors.size(); ++i)
            {
                int distance = 0;
                for (int c = 0; c < 3; ++c)
                {
                    const int mean = static_cast<int>(sums[cell * 3 + static_cast<size_t>(c)] / counts[cell]);
                    const int apart = mean - static_cast<int>((Colors[i] >> (8 * c)) & 255);
                    distance += apart * apart;
                }
                if (distance < best)
                {
                    best = distance;
                    m_nearest[cell] = static_cast<uint8_t>(i);
                }
            }
        }
    }

    std::map<uint32_t, uint8_t> m_exact;
    std::vector<uint8_t> m_nearest;
};

int WriteBytes(GifFileType* gif, const GifByteType* data, int count)
{
    std::vector<uint8_t>* out = static_cast<std::vector<uint8_t>*>(gif->UserData);
    out->insert(out->end(), data, data + count);
    return count;
}

}

OpenResult OpenGif(const Bytes& bytes)
{
    if (bytes->size() < 14 || (memcmp(bytes->data(), "GIF87a", 6) != 0 && memcmp(bytes->data(), "GIF89a", 6) != 0))
        return Status::NotThisFormat;
    auto picture = std::make_unique<GifPicture>(bytes);
    if (Status read = picture->ReadBlocks(); read != Status::Ok)
        return read;
    return OpenResult(std::move(picture));
}

Status EncodeGif(const Encoding& picture, std::vector<uint8_t>& out)
{
    if (picture.Width > 65535 || picture.Height > 65535)
        return Status::TooLarge;
    out.clear();
    const Palette palette(picture);
    int bits = 1;
    while ((size_t(1) << bits) < palette.Colors.size())
        ++bits;
    std::unique_ptr<ColorMapObject, void (*)(ColorMapObject*)> map(GifMakeMapObject(1 << bits, nullptr), GifFreeMapObject);
    int error = 0;
    GifFileType* gif = map ? EGifOpen(&out, WriteBytes, &error) : nullptr;
    if (gif == nullptr)
        return Status::OutOfMemory;
    for (size_t i = 0; i < palette.Colors.size(); ++i)
    {
        map->Colors[i].Blue = static_cast<GifByteType>(palette.Colors[i]);
        map->Colors[i].Green = static_cast<GifByteType>(palette.Colors[i] >> 8);
        map->Colors[i].Red = static_cast<GifByteType>(palette.Colors[i] >> 16);
    }
    EGifSetGifVersion(gif, true);
    const int width = static_cast<int>(picture.Width);
    const int height = static_cast<int>(picture.Height);
    bool written = EGifPutScreenDesc(gif, width, height, 8, 0, map.get()) != GIF_ERROR &&
                   EGifPutImageDesc(gif, 0, 0, width, height, false, nullptr) != GIF_ERROR;
    std::vector<uint8_t> line(picture.Width);
    for (uint32_t y = 0; y < picture.Height && written; ++y)
    {
        const uint8_t* row = picture.Bgra + static_cast<size_t>(picture.Stride) * y;
        for (uint32_t x = 0; x < picture.Width; ++x)
            line[x] = palette.Find(Le32(row + static_cast<size_t>(x) * 4) & 0xFFFFFF);
        written = EGifPutLine(gif, line.data(), width) != GIF_ERROR;
    }
    written = EGifCloseFile(gif, &error) != GIF_ERROR && written;
    return written ? Status::Ok : Status::OutOfMemory;
}

}
}
