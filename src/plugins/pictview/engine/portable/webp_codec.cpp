// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "picture_codec.h"

#include <cstring>
#include <mutex>

#include <webp/decode.h>
#include <webp/demux.h>

namespace pictview
{
namespace portable
{
namespace
{

class WebpPicture final : public Picture
{
public:
    explicit WebpPicture(Bytes bytes) : m_bytes(std::move(bytes)) { Format = Container::Webp; }

    Status ReadHeader();
    Status Decode(uint32_t index, const DecodeRequest& request, Pixels& pixels) override;

private:
    struct FreeAnimation
    {
        void operator()(WebPAnimDecoder* decoder) const { WebPAnimDecoderDelete(decoder); }
    };

    Bytes m_bytes;
    bool m_animated = false;
    std::mutex m_lock;
    std::unique_ptr<WebPAnimDecoder, FreeAnimation> m_animation;
    uint32_t m_next = 0;
};

Status WebpPicture::ReadHeader()
{
    const WebPData data = {m_bytes->data(), m_bytes->size()};
    std::unique_ptr<WebPDemuxer, void (*)(WebPDemuxer*)> demuxer(WebPDemux(&data), WebPDemuxDelete);
    if (!demuxer)
        return Status::Damaged;
    Frame frame;
    frame.Width = WebPDemuxGetI(demuxer.get(), WEBP_FF_CANVAS_WIDTH);
    frame.Height = WebPDemuxGetI(demuxer.get(), WEBP_FF_CANVAS_HEIGHT);
    const uint32_t flags = WebPDemuxGetI(demuxer.get(), WEBP_FF_FORMAT_FLAGS);
    const uint32_t count = WebPDemuxGetI(demuxer.get(), WEBP_FF_FRAME_COUNT);
    if (count == 0 || frame.Width == 0 || frame.Height == 0)
        return Status::Damaged;
    frame.BitsPerPixel = 32;
    frame.Channels = 4;
    if ((flags & EXIF_FLAG) != 0)
    {
        WebPChunkIterator chunk = {};
        if (WebPDemuxGetChunk(demuxer.get(), "EXIF", 1, &chunk) != 0)
        {
            const uint8_t* block = chunk.chunk.bytes;
            size_t size = chunk.chunk.size;
            if (size > 6 && memcmp(block, "Exif\0", 6) == 0)
            {
                block += 6;
                size -= 6;
            }
            frame.HasExif = true;
            frame.ExifStart = static_cast<size_t>(block - m_bytes->data());
            frame.ExifSize = size;
            TiffFacts facts;
            if (ReadTiffFacts(block, size, 0, facts))
                frame.Orientation = facts.Orientation;
            WebPDemuxReleaseChunkIterator(&chunk);
        }
    }
    m_animated = (flags & ANIMATION_FLAG) != 0;
    Frames.assign(m_animated ? count : 1, frame);
    return Status::Ok;
}

Status WebpPicture::Decode(uint32_t index, const DecodeRequest& request, Pixels& pixels)
{
    const Frame& frame = Frames[index];
    if (!request.Limit.Allow(frame.Width, frame.Height))
        return Status::TooLarge;
    if (Status allocated = pixels.Allocate(frame.Width, frame.Height); allocated != Status::Ok)
        return allocated;
    if (!m_animated)
    {
        if (WebPDecodeBGRAInto(m_bytes->data(), m_bytes->size(), pixels.Bgra.data(), pixels.Bgra.size(),
                               static_cast<int>(frame.Width) * 4) == nullptr)
            return Status::Damaged;
    }
    else
    {
        std::lock_guard<std::mutex> lock(m_lock);
        if (!m_animation)
        {
            WebPAnimDecoderOptions options;
            if (WebPAnimDecoderOptionsInit(&options) == 0)
                return Status::Unsupported;
            options.color_mode = MODE_BGRA;
            const WebPData data = {m_bytes->data(), m_bytes->size()};
            m_animation.reset(WebPAnimDecoderNew(&data, &options));
            m_next = 0;
            if (!m_animation)
                return Status::Damaged;
        }
        if (m_next > index)
        {
            WebPAnimDecoderReset(m_animation.get());
            m_next = 0;
        }
        uint8_t* canvas = nullptr;
        while (m_next <= index)
        {
            int when = 0;
            if (WebPAnimDecoderGetNext(m_animation.get(), &canvas, &when) == 0)
            {
                m_animation.reset();
                return Status::Damaged;
            }
            ++m_next;
            if (request.Progress && !request.Progress(1, frame.Height))
                return Status::Canceled;
        }
        memcpy(pixels.Bgra.data(), canvas, pixels.Bgra.size());
    }
    if (request.Progress && !request.Progress(frame.Height, frame.Height))
        return Status::Canceled;
    return Status::Ok;
}

}

OpenResult OpenWebp(const Bytes& bytes)
{
    if (bytes->size() < 16 || memcmp(bytes->data(), "RIFF", 4) != 0 || memcmp(bytes->data() + 8, "WEBP", 4) != 0)
        return Status::NotThisFormat;
    auto picture = std::make_unique<WebpPicture>(bytes);
    if (Status read = picture->ReadHeader(); read != Status::Ok)
        return read;
    return OpenResult(std::move(picture));
}

}
}
