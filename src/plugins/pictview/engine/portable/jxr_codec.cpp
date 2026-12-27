// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "picture_codec.h"

#include <cmath>
#include <cstring>

#include <JXRGlue.h>

namespace pictview
{
namespace portable
{
namespace
{

struct Decoder
{
    PKImageDecode* Codec = nullptr;
    PKPixelInfo Info = {};

    ~Decoder()
    {
        if (Codec != nullptr)
            Codec->Release(&Codec);
    }

    bool Open(const std::vector<uint8_t>& bytes)
    {
        WMPStream* stream = nullptr;
        if (Failed(CreateWS_Memory(&stream, const_cast<uint8_t*>(bytes.data()), bytes.size())))
            return false;
        if (Failed(PKImageDecode_Create_WMP(&Codec)) || Codec == nullptr)
        {
            stream->Close(&stream);
            return false;
        }
        Codec->pStream = stream;
        Codec->fStreamOwner = 1;
        if (Failed(Codec->Initialize(Codec, stream)))
            return false;
        Info.pGUIDPixFmt = &Codec->guidPixFormat;
        return !Failed(PixelFormatLookup(&Info, LOOKUP_FORWARD));
    }

    bool Agrees() const
    {
        const CWMImageInfo& picture = Codec->WMP.wmiI;
        if (picture.bdBitDepth != Info.bdBitDepth || picture.cfColorFormat != Info.cfColorFormat ||
            Codec->WMP.wmiSCP.cfColorFormat == NCOMPONENT)
            return false;
        if (!Codec->WMP.bHasAlpha || (Info.grBit & PK_pixfmtHasAlpha) == 0)
            return true;
        WMPStream* stream = Codec->pStream;
        size_t place = 0;
        if (Failed(stream->GetPos(stream, &place)) || Failed(stream->SetPos(stream, Codec->WMP.wmiDEMisc.uAlphaOffset)))
            return false;
        CWMImageInfo alpha = {};
        CWMIStrCodecParam parameters = {};
        parameters.pWStream = stream;
        const bool read = ImageStrDecGetInfo(&alpha, &parameters) == ICERR_OK;
        return !Failed(stream->SetPos(stream, place)) && read && alpha.bdBitDepth == Info.bdBitDepth &&
               alpha.cfColorFormat == Y_ONLY && parameters.cfColorFormat == Y_ONLY && alpha.cWidth == picture.cWidth &&
               alpha.cHeight == picture.cHeight;
    }
};

float HalfToFloat(uint32_t half)
{
    const uint32_t exponent = (half >> 10) & 31;
    const uint32_t mantissa = half & 1023;
    float value;
    if (exponent == 0)
        value = std::ldexp(static_cast<float>(mantissa), -24);
    else if (exponent == 31)
        value = mantissa != 0 ? 0.0f : 65536.0f;
    else
        value = std::ldexp(static_cast<float>(mantissa + 1024), static_cast<int>(exponent) - 25);
    return (half & 0x8000) != 0 ? -value : value;
}

uint8_t Sample(const uint8_t* in, BITDEPTH_BITS depth, bool alpha)
{
    float value = 0.0f;
    switch (depth)
    {
    case BD_8:
        return *in;
    case BD_16:
        return static_cast<uint8_t>((Le16(in) * 255u + 32767u) / 65535u);
    case BD_16S:
        value = static_cast<float>(static_cast<int16_t>(Le16(in))) / 8192.0f;
        break;
    case BD_16F:
        value = HalfToFloat(Le16(in));
        break;
    case BD_32S:
        value = static_cast<float>(static_cast<int32_t>(Le32(in))) / 16777216.0f;
        break;
    case BD_32F:
        memcpy(&value, in, 4);
        break;
    default:
        return 0;
    }
    if (!alpha)
        return LinearToByte(value);
    return value >= 1.0f ? 255 : value > 0.0f ? static_cast<uint8_t>(value * 255.0f + 0.5f) : 0;
}

size_t SampleBytes(BITDEPTH_BITS depth)
{
    switch (depth)
    {
    case BD_8:
        return 1;
    case BD_16:
    case BD_16S:
    case BD_16F:
        return 2;
    case BD_32S:
    case BD_32F:
        return 4;
    default:
        return 0;
    }
}

uint8_t Widen(uint32_t value, int bits)
{
    return static_cast<uint8_t>(bits >= 8 ? value >> (bits - 8) : (value << (8 - bits)) | (value >> (2 * bits - 8)));
}

bool Convert(const uint8_t* in, uint8_t* out, uint32_t width, const PKPixelInfo& info)
{
    const size_t sample = SampleBytes(info.bdBitDepth);
    const size_t step = info.cbitUnit / 8;
    const bool alpha = (info.grBit & PK_pixfmtHasAlpha) != 0;
    const bool blueFirst = (info.grBit & PK_pixfmtBGR) != 0;
    for (uint32_t x = 0; x < width; ++x, out += 4)
    {
        const uint8_t* pixel = in + step * x;
        out[3] = 255;
        if (info.bdBitDepth == BD_1)
        {
            out[0] = out[1] = out[2] = (in[x / 8] & (0x80 >> (x % 8))) != 0 ? 255 : 0;
        }
        else if (info.bdBitDepth == BD_5 || info.bdBitDepth == BD_565)
        {
            const uint32_t value = Le16(pixel);
            const int green = info.bdBitDepth == BD_5 ? 5 : 6;
            out[0] = Widen(value & 31, 5);
            out[1] = Widen((value >> 5) & ((1u << green) - 1), green);
            out[2] = Widen((value >> (5 + green)) & 31, 5);
        }
        else if (info.bdBitDepth == BD_10)
        {
            const uint32_t value = Le32(pixel);
            out[0] = Widen(value & 1023, 10);
            out[1] = Widen((value >> 10) & 1023, 10);
            out[2] = Widen((value >> 20) & 1023, 10);
        }
        else if (sample == 0)
        {
            return false;
        }
        else if (info.cfColorFormat == CF_RGBE)
        {
            const float scale = pixel[3] != 0 ? std::ldexp(1.0f, static_cast<int>(pixel[3]) - 136) : 0.0f;
            out[0] = LinearToByte(pixel[2] * scale);
            out[1] = LinearToByte(pixel[1] * scale);
            out[2] = LinearToByte(pixel[0] * scale);
        }
        else if (info.cfColorFormat == Y_ONLY)
        {
            out[0] = out[1] = out[2] = Sample(pixel, info.bdBitDepth, false);
        }
        else if (info.cfColorFormat == CMYK)
        {
            const unsigned key = 255u - Sample(pixel + sample * 3, info.bdBitDepth, false);
            for (size_t c = 0; c < 3; ++c)
                out[2 - c] = static_cast<uint8_t>(((255u - Sample(pixel + sample * c, info.bdBitDepth, false)) * key + 127) / 255);
            if (alpha)
                out[3] = Sample(pixel + sample * 4, info.bdBitDepth, true);
        }
        else if (info.cfColorFormat == CF_RGB)
        {
            out[blueFirst ? 0 : 2] = Sample(pixel, info.bdBitDepth, false);
            out[1] = Sample(pixel + sample, info.bdBitDepth, false);
            out[blueFirst ? 2 : 0] = Sample(pixel + sample * 2, info.bdBitDepth, false);
            if (alpha)
                out[3] = Sample(pixel + sample * 3, info.bdBitDepth, true);
        }
        else
        {
            return false;
        }
    }
    return true;
}

class JxrPicture final : public Picture
{
public:
    explicit JxrPicture(Bytes bytes) : m_bytes(std::move(bytes)) { Format = Container::JpegXr; }

    Status ReadHeader()
    {
        Decoder decoder;
        if (!decoder.Open(*m_bytes))
            return Status::Damaged;
        if (decoder.Codec->uWidth == 0 || decoder.Codec->uHeight == 0)
            return Status::Damaged;
        if (decoder.Info.cfColorFormat != Y_ONLY && decoder.Info.cfColorFormat != CF_RGB && decoder.Info.cfColorFormat != CMYK &&
            decoder.Info.cfColorFormat != CF_RGBE)
            return Status::Unsupported;
        Frame frame;
        frame.Width = decoder.Codec->uWidth;
        frame.Height = decoder.Codec->uHeight;
        if (decoder.Codec->fResX > 0 && decoder.Codec->fResY > 0)
        {
            frame.DpiX = decoder.Codec->fResX;
            frame.DpiY = decoder.Codec->fResY;
        }
        frame.BitsPerPixel = decoder.Info.cbitUnit;
        frame.Channels = static_cast<uint32_t>(decoder.Info.cChannel);
        frame.Kind = decoder.Info.cfColorFormat == CMYK ? Colors::Cmyk : decoder.Info.bdBitDepth == BD_5 ? Colors::Bgr555 : Colors::Other;
        frame.HasExif = true;
        frame.ExifStart = 0;
        frame.ExifSize = m_bytes->size();
        TiffFacts facts;
        if (ReadTiffFacts(m_bytes->data(), m_bytes->size(), 0, facts))
            frame.Orientation = facts.Orientation;
        Frames.push_back(frame);
        return Status::Ok;
    }

    Status Decode(uint32_t, const DecodeRequest& request, Pixels& pixels) override
    {
        const Frame& frame = Frames[0];
        if (!request.Limit.Allow(frame.Width, frame.Height))
            return Status::TooLarge;
        Decoder decoder;
        if (!decoder.Open(*m_bytes))
            return Status::Damaged;
        if (!decoder.Agrees())
            return Status::Damaged;
        PKImageDecode& codec = *decoder.Codec;
        const PKPixelInfo& info = decoder.Info;
        codec.WMP.wmiSCP.uAlphaMode = (info.grBit & PK_pixfmtHasAlpha) != 0 ? 2 : 0;
        codec.WMP.wmiI.cfColorFormat = info.cfColorFormat;
        codec.WMP.wmiI.bdBitDepth = info.bdBitDepth;
        codec.WMP.wmiI.cBitsPerUnit = info.cbitUnit;
        codec.WMP.wmiI.bRGB = (info.grBit & PK_pixfmtBGR) == 0;
        codec.WMP.wmiI.cThumbnailWidth = codec.WMP.wmiI.cWidth;
        codec.WMP.wmiI.cThumbnailHeight = codec.WMP.wmiI.cHeight;
        codec.WMP.wmiI.cROILeftX = 0;
        codec.WMP.wmiI.cROITopY = 0;
        codec.WMP.wmiI.cROIWidth = codec.WMP.wmiI.cWidth;
        codec.WMP.wmiI.cROIHeight = codec.WMP.wmiI.cHeight;
        codec.WMP.wmiI.oOrientation = O_NONE;

        const uint64_t line = (static_cast<uint64_t>(frame.Width) * info.cbitUnit + 7) / 8;
        const uint64_t stride = (line + 127) / 128 * 128;
        if (stride > 0x7FFFFFFF || frame.Height > 0x7FFFFFFF)
            return Status::TooLarge;
        struct Buffer
        {
            void* Data = nullptr;
            ~Buffer()
            {
                if (Data != nullptr)
                    PKFreeAligned(&Data);
            }
        } raw;
        const size_t size = static_cast<size_t>(stride * frame.Height) + 128;
        if (Failed(PKAllocAligned(&raw.Data, size, 128)))
            return Status::OutOfMemory;
        memset(raw.Data, 0, size);
        const PKRect all = {0, 0, static_cast<I32>(frame.Width), static_cast<I32>(frame.Height)};
        if (Failed(codec.Copy(&codec, &all, static_cast<U8*>(raw.Data), static_cast<U32>(stride))))
            return Status::Damaged;
        if (Status allocated = pixels.Allocate(frame.Width, frame.Height); allocated != Status::Ok)
            return allocated;
        for (uint32_t y = 0; y < frame.Height; ++y)
        {
            if (!Convert(static_cast<const uint8_t*>(raw.Data) + stride * y, pixels.Bgra.data() + static_cast<size_t>(frame.Width) * 4 * y,
                         frame.Width, info))
                return Status::Unsupported;
            if (request.Progress && !request.Progress(y + 1, frame.Height))
                return Status::Canceled;
        }
        if ((info.grBit & PK_pixfmtPreMul) != 0)
            Unpremultiply(pixels.Bgra);
        return Status::Ok;
    }

private:
    Bytes m_bytes;
};

}

OpenResult OpenJpegXr(const Bytes& bytes)
{
    if (bytes->size() < 16 || memcmp(bytes->data(), "II\xBC", 3) != 0)
        return Status::NotThisFormat;
    auto picture = std::make_unique<JxrPicture>(bytes);
    if (Status read = picture->ReadHeader(); read != Status::Ok)
        return read;
    return OpenResult(std::move(picture));
}

}
}
