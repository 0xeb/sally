// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "picture_codec.h"

#include <algorithm>
#include <cstring>

#include <tiffio.h>

namespace pictview
{
namespace portable
{
namespace
{

struct Memory
{
    const uint8_t* Data = nullptr;
    size_t Size = 0;
    std::vector<uint8_t>* Out = nullptr;
    uint64_t At = 0;
};

tmsize_t ReadBytes(thandle_t handle, void* out, tmsize_t count)
{
    Memory* file = static_cast<Memory*>(handle);
    const uint8_t* data = file->Out != nullptr ? file->Out->data() : file->Data;
    const uint64_t size = file->Out != nullptr ? file->Out->size() : file->Size;
    if (count <= 0 || file->At >= size)
        return 0;
    const size_t part = static_cast<size_t>(std::min<uint64_t>(static_cast<uint64_t>(count), size - file->At));
    memcpy(out, data + file->At, part);
    file->At += part;
    return static_cast<tmsize_t>(part);
}

tmsize_t WriteBytes(thandle_t handle, void* data, tmsize_t count)
{
    Memory* file = static_cast<Memory*>(handle);
    if (file->Out == nullptr || count < 0)
        return -1;
    const size_t end = static_cast<size_t>(file->At) + static_cast<size_t>(count);
    if (end > file->Out->size())
        file->Out->resize(end);
    memcpy(file->Out->data() + file->At, data, static_cast<size_t>(count));
    file->At = end;
    return count;
}

toff_t Seek(thandle_t handle, toff_t offset, int from)
{
    Memory* file = static_cast<Memory*>(handle);
    const uint64_t size = file->Out != nullptr ? file->Out->size() : file->Size;
    file->At = from == SEEK_SET ? offset : from == SEEK_CUR ? file->At + offset : size + offset;
    return file->At;
}

int CloseNothing(thandle_t) { return 0; }

toff_t FileSize(thandle_t handle)
{
    Memory* file = static_cast<Memory*>(handle);
    return file->Out != nullptr ? file->Out->size() : file->Size;
}

int Map(thandle_t handle, void** base, toff_t* size)
{
    Memory* file = static_cast<Memory*>(handle);
    if (file->Out != nullptr)
        return 0;
    *base = const_cast<uint8_t*>(file->Data);
    *size = file->Size;
    return 1;
}

void Unmap(thandle_t, void*, toff_t) {}
int KeepQuiet(TIFF*, void*, const char*, const char*, va_list) { return 1; }

struct CloseTiff
{
    void operator()(TIFF* tiff) const { TIFFClose(tiff); }
};
using Tiff = std::unique_ptr<TIFF, CloseTiff>;

Tiff OpenMemory(Memory& memory, const char* mode)
{
    TIFFOpenOptions* options = TIFFOpenOptionsAlloc();
    if (options == nullptr)
        return nullptr;
    TIFFOpenOptionsSetErrorHandlerExtR(options, KeepQuiet, nullptr);
    TIFFOpenOptionsSetWarningHandlerExtR(options, KeepQuiet, nullptr);
    TIFFOpenOptionsSetMaxSingleMemAlloc(options, tmsize_t(1) << 30);
    Tiff tiff(TIFFClientOpenExt("picture", mode, &memory, ReadBytes, WriteBytes, Seek, CloseNothing, FileSize, Map, Unmap, options));
    TIFFOpenOptionsFree(options);
    return tiff;
}

struct Layout
{
    uint16_t Samples = 1;
    uint16_t Bits = 1;
    uint16_t Photometric = PHOTOMETRIC_MINISWHITE;
    uint16_t Planes = PLANARCONFIG_CONTIG;
    uint16_t Format = SAMPLEFORMAT_UINT;
    uint16_t Extra = 0;
    bool HasExtra = false;
    bool Tiled = false;

    explicit Layout(TIFF* tiff)
    {
        TIFFGetFieldDefaulted(tiff, TIFFTAG_SAMPLESPERPIXEL, &Samples);
        TIFFGetFieldDefaulted(tiff, TIFFTAG_BITSPERSAMPLE, &Bits);
        TIFFGetField(tiff, TIFFTAG_PHOTOMETRIC, &Photometric);
        TIFFGetFieldDefaulted(tiff, TIFFTAG_PLANARCONFIG, &Planes);
        TIFFGetFieldDefaulted(tiff, TIFFTAG_SAMPLEFORMAT, &Format);
        uint16_t count = 0;
        uint16_t* kinds = nullptr;
        if (TIFFGetFieldDefaulted(tiff, TIFFTAG_EXTRASAMPLES, &count, &kinds) != 0 && count != 0 && kinds != nullptr)
        {
            HasExtra = true;
            Extra = kinds[0];
        }
        Tiled = TIFFIsTiled(tiff) != 0;
    }

    bool Direct() const
    {
        if (Tiled || Planes != PLANARCONFIG_CONTIG)
            return false;
        const bool wide = (Bits == 32 && Format == SAMPLEFORMAT_IEEEFP) || (Bits == 8 && Format == SAMPLEFORMAT_UINT);
        if (Photometric == PHOTOMETRIC_RGB)
            return Samples >= 3 && wide;
        return Photometric == PHOTOMETRIC_MINISBLACK && Bits == 32 && Format == SAMPLEFORMAT_IEEEFP;
    }
};

class TiffPicture final : public Picture
{
public:
    explicit TiffPicture(Bytes bytes) : m_bytes(std::move(bytes)) { Format = Container::Tiff; }

    Status ReadPages();
    Status Decode(uint32_t index, const DecodeRequest& request, Pixels& pixels) override;

private:
    static Status DecodeDirect(TIFF* tiff, const Layout& layout, const DecodeRequest& request, Pixels& pixels);
    static void ReadIndices(TIFF* tiff, const Layout& layout, Pixels& pixels);

    Bytes m_bytes;
    std::vector<uint64_t> m_directories;
};

Status TiffPicture::ReadPages()
{
    Memory memory;
    memory.Data = m_bytes->data();
    memory.Size = m_bytes->size();
    Tiff tiff = OpenMemory(memory, "r");
    if (!tiff)
        return Status::Damaged;
    const bool classic = (*m_bytes)[2] == 42 || (*m_bytes)[3] == 42;
    do
    {
        Frame frame;
        if (TIFFGetField(tiff.get(), TIFFTAG_IMAGEWIDTH, &frame.Width) == 0 ||
            TIFFGetField(tiff.get(), TIFFTAG_IMAGELENGTH, &frame.Height) == 0 || frame.Width == 0 || frame.Height == 0)
            continue;
        const Layout layout(tiff.get());
        frame.Channels = layout.Samples;
        frame.BitsPerPixel = static_cast<uint32_t>(layout.Samples) * layout.Bits;
        frame.Kind = layout.Photometric == PHOTOMETRIC_PALETTE ? Colors::Indexed
                     : layout.Photometric == PHOTOMETRIC_SEPARATED && layout.Samples == 4 ? Colors::Cmyk
                                                                                       : Colors::Other;
        float x = 0;
        float y = 0;
        uint16_t unit = RESUNIT_INCH;
        TIFFGetFieldDefaulted(tiff.get(), TIFFTAG_RESOLUTIONUNIT, &unit);
        if (unit != RESUNIT_NONE && TIFFGetField(tiff.get(), TIFFTAG_XRESOLUTION, &x) != 0 &&
            TIFFGetField(tiff.get(), TIFFTAG_YRESOLUTION, &y) != 0 && x > 0 && y > 0)
        {
            frame.DpiX = unit == RESUNIT_CENTIMETER ? x * 2.54 : x;
            frame.DpiY = unit == RESUNIT_CENTIMETER ? y * 2.54 : y;
        }
        uint16_t orientation = 0;
        if (TIFFGetField(tiff.get(), TIFFTAG_ORIENTATION, &orientation) != 0 && orientation >= 1 && orientation <= 8)
            frame.Orientation = orientation;
        const uint64_t directory = TIFFCurrentDirOffset(tiff.get());
        if (classic && directory <= UINT32_MAX)
        {
            frame.HasExif = true;
            frame.ExifStart = 0;
            frame.ExifSize = m_bytes->size();
            frame.ExifDirectory = static_cast<uint32_t>(directory);
        }
        Frames.push_back(std::move(frame));
        m_directories.push_back(directory);
    } while (Frames.size() < 65535 && TIFFReadDirectory(tiff.get()) != 0);
    return Frames.empty() ? Status::Damaged : Status::Ok;
}

Status TiffPicture::DecodeDirect(TIFF* tiff, const Layout& layout, const DecodeRequest& request, Pixels& pixels)
{
    const size_t sample = layout.Bits / 8;
    const size_t step = sample * layout.Samples;
    const tmsize_t length = TIFFScanlineSize(tiff);
    if (length <= 0 || static_cast<uint64_t>(length) < static_cast<uint64_t>(pixels.Width) * step)
        return Status::Damaged;
    if (length > tmsize_t(1) << 28)
        return Status::TooLarge;
    std::vector<uint8_t> line(static_cast<size_t>(length));
    auto get = [&](const uint8_t* in, bool alpha) {
        if (layout.Bits == 8)
            return *in;
        float value;
        memcpy(&value, in, 4);
        if (!alpha)
            return LinearToByte(value);
        return static_cast<uint8_t>(value >= 1.0f ? 255 : value > 0.0f ? value * 255.0f + 0.5f : 0);
    };
    const bool gray = layout.Photometric == PHOTOMETRIC_MINISBLACK;
    const size_t colors = gray ? 1 : 3;
    const bool alpha = layout.Samples > colors && layout.HasExtra && layout.Extra != EXTRASAMPLE_UNSPECIFIED;
    for (uint32_t y = 0; y < pixels.Height; ++y)
    {
        if (TIFFReadScanline(tiff, line.data(), y, 0) < 0)
            return Status::Damaged;
        uint8_t* out = pixels.Bgra.data() + static_cast<size_t>(pixels.Width) * 4 * y;
        const uint8_t* in = line.data();
        for (uint32_t x = 0; x < pixels.Width; ++x, in += step, out += 4)
        {
            out[2] = get(in, false);
            out[1] = gray ? out[2] : get(in + sample, false);
            out[0] = gray ? out[2] : get(in + sample * 2, false);
            out[3] = alpha ? get(in + sample * colors, true) : 255;
        }
        if (request.Progress && !request.Progress(y + 1, pixels.Height))
            return Status::Canceled;
    }
    if (alpha && layout.Extra == EXTRASAMPLE_ASSOCALPHA)
        Unpremultiply(pixels.Bgra);
    return Status::Ok;
}

void TiffPicture::ReadIndices(TIFF* tiff, const Layout& layout, Pixels& pixels)
{
    if (layout.Tiled || layout.Samples != 1 || (layout.Bits != 1 && layout.Bits != 2 && layout.Bits != 4 && layout.Bits != 8))
        return;
    const tmsize_t length = TIFFScanlineSize(tiff);
    const uint64_t needed = (static_cast<uint64_t>(pixels.Width) * layout.Bits + 7) / 8;
    if (length <= 0 || static_cast<uint64_t>(length) < needed)
        return;
    std::vector<uint8_t> line(static_cast<size_t>(length));
    std::vector<uint8_t> indices(static_cast<size_t>(pixels.Width) * pixels.Height);
    for (uint32_t y = 0; y < pixels.Height; ++y)
    {
        if (TIFFReadScanline(tiff, line.data(), y, 0) < 0)
            return;
        for (uint32_t x = 0; x < pixels.Width; ++x)
        {
            const size_t bit = static_cast<size_t>(x) * layout.Bits;
            indices[static_cast<size_t>(y) * pixels.Width + x] =
                static_cast<uint8_t>((line[bit / 8] >> (8 - layout.Bits - bit % 8)) & ((1u << layout.Bits) - 1));
        }
    }
    pixels.Indices = std::move(indices);
}

Status TiffPicture::Decode(uint32_t index, const DecodeRequest& request, Pixels& pixels)
{
    const Frame& frame = Frames[index];
    if (!request.Limit.Allow(frame.Width, frame.Height))
        return Status::TooLarge;
    Memory memory;
    memory.Data = m_bytes->data();
    memory.Size = m_bytes->size();
    Tiff tiff = OpenMemory(memory, "r");
    if (!tiff || TIFFSetSubDirectory(tiff.get(), m_directories[index]) == 0)
        return Status::Damaged;
    if (Status allocated = pixels.Allocate(frame.Width, frame.Height); allocated != Status::Ok)
        return allocated;
    const Layout layout(tiff.get());
    if (layout.Direct())
        return DecodeDirect(tiff.get(), layout, request, pixels);

    char why[1024] = {};
    if (TIFFRGBAImageOK(tiff.get(), why) == 0)
        return Status::Unsupported;
    TIFFRGBAImage image = {};
    if (TIFFRGBAImageBegin(&image, tiff.get(), 1, why) == 0)
        return Status::Damaged;
    image.req_orientation = image.orientation;
    const bool premultiplied = image.alpha != 0;
    const bool opaque = image.alpha == EXTRASAMPLE_UNSPECIFIED;
    const int read = TIFFRGBAImageGet(&image, reinterpret_cast<uint32_t*>(pixels.Bgra.data()), frame.Width, frame.Height);
    TIFFRGBAImageEnd(&image);
    if (read == 0)
        return Status::Damaged;
    if (request.Progress && !request.Progress(frame.Height, frame.Height))
        return Status::Canceled;
    for (size_t i = 0; i < pixels.Bgra.size(); i += 4)
    {
        std::swap(pixels.Bgra[i], pixels.Bgra[i + 2]);
        if (opaque)
            pixels.Bgra[i + 3] = 255;
    }
    if (premultiplied)
        Unpremultiply(pixels.Bgra);
    if (request.KeepIndices && layout.Photometric == PHOTOMETRIC_PALETTE && TIFFSetSubDirectory(tiff.get(), m_directories[index]) != 0)
        ReadIndices(tiff.get(), layout, pixels);
    return Status::Ok;
}

}

OpenResult OpenTiff(const Bytes& bytes)
{
    const std::vector<uint8_t>& data = *bytes;
    if (data.size() < 8 || !((data[0] == 'I' && data[1] == 'I' && (data[2] == 42 || data[2] == 43) && data[3] == 0) ||
                             (data[0] == 'M' && data[1] == 'M' && data[2] == 0 && (data[3] == 42 || data[3] == 43))))
        return Status::NotThisFormat;
    auto picture = std::make_unique<TiffPicture>(bytes);
    if (Status read = picture->ReadPages(); read != Status::Ok)
        return read;
    return OpenResult(std::move(picture));
}

Status EncodeTiff(const Encoding& picture, std::vector<uint8_t>& out)
{
    out.clear();
    Memory memory;
    memory.Out = &out;
    Tiff tiff = OpenMemory(memory, "wl");
    if (!tiff)
        return Status::OutOfMemory;
    TIFF* const file = tiff.get();
    const uint16_t alpha = EXTRASAMPLE_UNASSALPHA;
    const uint16_t packing = picture.Packing == TiffPacking::None  ? COMPRESSION_NONE
                             : picture.Packing == TiffPacking::Zip ? COMPRESSION_ADOBE_DEFLATE
                                                                   : COMPRESSION_LZW;
    TIFFSetField(file, TIFFTAG_IMAGEWIDTH, picture.Width);
    TIFFSetField(file, TIFFTAG_IMAGELENGTH, picture.Height);
    TIFFSetField(file, TIFFTAG_BITSPERSAMPLE, 8);
    TIFFSetField(file, TIFFTAG_SAMPLESPERPIXEL, 4);
    TIFFSetField(file, TIFFTAG_EXTRASAMPLES, 1, &alpha);
    TIFFSetField(file, TIFFTAG_PHOTOMETRIC, PHOTOMETRIC_RGB);
    TIFFSetField(file, TIFFTAG_PLANARCONFIG, PLANARCONFIG_CONTIG);
    TIFFSetField(file, TIFFTAG_ORIENTATION, ORIENTATION_TOPLEFT);
    if (TIFFSetField(file, TIFFTAG_COMPRESSION, packing) == 0)
        return Status::Unsupported;
    if (packing != COMPRESSION_NONE)
        TIFFSetField(file, TIFFTAG_PREDICTOR, PREDICTOR_HORIZONTAL);
    TIFFSetField(file, TIFFTAG_RESOLUTIONUNIT, RESUNIT_INCH);
    TIFFSetField(file, TIFFTAG_XRESOLUTION, picture.DpiX);
    TIFFSetField(file, TIFFTAG_YRESOLUTION, picture.DpiY);
    TIFFSetField(file, TIFFTAG_ROWSPERSTRIP, TIFFDefaultStripSize(file, 0));
    std::vector<uint8_t> line(static_cast<size_t>(picture.Width) * 4);
    for (uint32_t y = 0; y < picture.Height; ++y)
    {
        const uint8_t* row = picture.Bgra + static_cast<size_t>(picture.Stride) * y;
        for (size_t x = 0; x < line.size(); x += 4)
        {
            line[x] = row[x + 2];
            line[x + 1] = row[x + 1];
            line[x + 2] = row[x];
            line[x + 3] = row[x + 3];
        }
        if (TIFFWriteScanline(file, line.data(), y, 0) < 0)
            return Status::OutOfMemory;
    }
    if (TIFFFlush(file) == 0)
        return Status::OutOfMemory;
    return Status::Ok;
}

}
}
