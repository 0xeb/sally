// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "picture_codec.h"

#include <cstring>

#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>

namespace pictview
{
namespace portable
{
namespace
{

template <typename T>
class Ref
{
public:
    Ref() = default;
    explicit Ref(T value) : m_value(value) {}
    Ref(Ref&& other) noexcept : m_value(other.m_value) { other.m_value = nullptr; }
    Ref& operator=(Ref&& other) noexcept
    {
        std::swap(m_value, other.m_value);
        return *this;
    }
    ~Ref()
    {
        if (m_value != nullptr)
            CFRelease(m_value);
    }
    T Get() const { return m_value; }
    explicit operator bool() const { return m_value != nullptr; }

private:
    T m_value = nullptr;
};

void DropBytes(void* info, const void*, size_t) { delete static_cast<Bytes*>(info); }

Ref<CGImageSourceRef> MakeSource(const Bytes& bytes)
{
    Ref<CGDataProviderRef> provider(CGDataProviderCreateWithData(new Bytes(bytes), bytes->data(), bytes->size(), DropBytes));
    if (!provider)
        return {};
    return Ref<CGImageSourceRef>(CGImageSourceCreateWithDataProvider(provider.Get(), nullptr));
}

double Number(CFDictionaryRef properties, CFStringRef key, double missing)
{
    double value = missing;
    const void* number = CFDictionaryGetValue(properties, key);
    if (number != nullptr && CFGetTypeID(number) == CFNumberGetTypeID())
        CFNumberGetValue(static_cast<CFNumberRef>(number), kCFNumberDoubleType, &value);
    return value;
}

Status Draw(CGImageRef image, Pixels& pixels)
{
    const size_t width = CGImageGetWidth(image);
    const size_t height = CGImageGetHeight(image);
    if (Status allocated = pixels.Allocate(static_cast<uint32_t>(width), static_cast<uint32_t>(height)); allocated != Status::Ok)
        return allocated;
    Ref<CGColorSpaceRef> space(CGColorSpaceCreateWithName(kCGColorSpaceSRGB));
    Ref<CGContextRef> context(CGBitmapContextCreate(pixels.Bgra.data(), width, height, 8, width * 4, space.Get(),
                                                    static_cast<uint32_t>(kCGImageAlphaPremultipliedFirst) |
                                                        static_cast<uint32_t>(kCGBitmapByteOrder32Little)));
    if (!context)
        return Status::OutOfMemory;
    CGContextSetBlendMode(context.Get(), kCGBlendModeCopy);
    CGContextDrawImage(context.Get(), CGRectMake(0, 0, static_cast<CGFloat>(width), static_cast<CGFloat>(height)), image);
    context = Ref<CGContextRef>();
    Unpremultiply(pixels.Bgra);
    return Status::Ok;
}

bool FindExif(const std::vector<uint8_t>& data, size_t& start)
{
    if (data.size() < 16)
        return false;
    if ((memcmp(data.data(), "II*\0", 4) == 0) || (memcmp(data.data(), "MM\0*", 4) == 0))
    {
        start = 0;
        return true;
    }
    if (memcmp(data.data() + 4, "ftyp", 4) != 0)
        return false;
    static constexpr uint8_t kPrefix[] = {'E', 'x', 'i', 'f', 0, 0};
    const uint8_t* at = data.data();
    const uint8_t* const end = data.data() + data.size();
    while (end - at > 14)
    {
        const void* found = memmem(at, static_cast<size_t>(end - at), kPrefix, sizeof(kPrefix));
        if (found == nullptr)
            return false;
        at = static_cast<const uint8_t*>(found) + sizeof(kPrefix);
        if (end - at > 8 && (memcmp(at, "II*\0", 4) == 0 || memcmp(at, "MM\0*", 4) == 0))
        {
            start = static_cast<size_t>(at - data.data());
            return true;
        }
    }
    return false;
}

class SystemPicture final : public Picture
{
public:
    SystemPicture(Bytes bytes, Ref<CGImageSourceRef> source) : m_bytes(std::move(bytes)), m_source(std::move(source))
    {
        Format = Container::System;
    }

    Status ReadFrames()
    {
        const size_t count = CGImageSourceGetCount(m_source.Get());
        for (size_t i = 0; i < count; ++i)
        {
            Ref<CFDictionaryRef> properties(CGImageSourceCopyPropertiesAtIndex(m_source.Get(), i, nullptr));
            if (!properties)
                return Status::Damaged;
            const double width = Number(properties.Get(), kCGImagePropertyPixelWidth, 0);
            const double height = Number(properties.Get(), kCGImagePropertyPixelHeight, 0);
            if (!(width >= 1 && height >= 1 && width <= UINT32_MAX && height <= UINT32_MAX))
                return Status::Damaged;
            Frame frame;
            frame.Width = static_cast<uint32_t>(width);
            frame.Height = static_cast<uint32_t>(height);
            frame.DpiX = Number(properties.Get(), kCGImagePropertyDPIWidth, 96.0);
            frame.DpiY = Number(properties.Get(), kCGImagePropertyDPIHeight, 96.0);
            const void* alpha = CFDictionaryGetValue(properties.Get(), kCGImagePropertyHasAlpha);
            const void* model = CFDictionaryGetValue(properties.Get(), kCGImagePropertyColorModel);
            const bool gray = model != nullptr && CFEqual(model, kCGImagePropertyColorModelGray);
            const bool cmyk = model != nullptr && CFEqual(model, kCGImagePropertyColorModelCMYK);
            frame.Channels = (gray ? 1 : cmyk ? 4 : 3) + (alpha == kCFBooleanTrue ? 1 : 0);
            frame.Kind = cmyk ? Colors::Cmyk : Colors::Other;
            frame.BitsPerPixel = frame.Channels * static_cast<uint32_t>(Number(properties.Get(), kCGImagePropertyDepth, 8));
            const double orientation = Number(properties.Get(), kCGImagePropertyOrientation, 0);
            if (orientation >= 1 && orientation <= 8)
                frame.Orientation = static_cast<int>(orientation);
            if (i == 0 && FindExif(*m_bytes, frame.ExifStart))
            {
                frame.HasExif = true;
                frame.ExifSize = m_bytes->size() - frame.ExifStart;
            }
            Frames.push_back(std::move(frame));
        }
        return Frames.empty() ? Status::Damaged : Status::Ok;
    }

    Status Decode(uint32_t index, const DecodeRequest& request, Pixels& pixels) override
    {
        if (!request.Limit.Allow(Frames[index].Width, Frames[index].Height))
            return Status::TooLarge;
        const void* keys[] = {kCGImageSourceShouldCache};
        const void* values[] = {kCFBooleanFalse};
        Ref<CFDictionaryRef> options(
            CFDictionaryCreate(nullptr, keys, values, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks));
        Ref<CGImageRef> image(CGImageSourceCreateImageAtIndex(m_source.Get(), index, options.Get()));
        if (!image)
            return Status::Damaged;
        if (Status drawn = Draw(image.Get(), pixels); drawn != Status::Ok)
            return drawn;
        return request.Progress && !request.Progress(pixels.Height, pixels.Height) ? Status::Canceled : Status::Ok;
    }

    bool Thumbnail(uint32_t index, Pixels& pixels) override
    {
        const void* keys[] = {kCGImageSourceCreateThumbnailFromImageIfAbsent};
        const void* values[] = {kCFBooleanFalse};
        Ref<CFDictionaryRef> options(
            CFDictionaryCreate(nullptr, keys, values, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks));
        Ref<CGImageRef> image(CGImageSourceCreateThumbnailAtIndex(m_source.Get(), index, options.Get()));
        return image && Draw(image.Get(), pixels) == Status::Ok;
    }

private:
    Bytes m_bytes;
    Ref<CGImageSourceRef> m_source;
};

}

OpenResult OpenSystem(const Bytes& bytes)
{
    Ref<CGImageSourceRef> source = MakeSource(bytes);
    if (!source || CGImageSourceGetType(source.Get()) == nullptr)
        return Status::NotThisFormat;
    auto picture = std::make_unique<SystemPicture>(bytes, std::move(source));
    if (Status read = picture->ReadFrames(); read != Status::Ok)
        return read;
    return OpenResult(std::move(picture));
}

bool SystemKnowsAsRaw(const Bytes& bytes)
{
    Ref<CGImageSourceRef> source = MakeSource(bytes);
    const CFStringRef type = source ? CGImageSourceGetType(source.Get()) : nullptr;
    return type != nullptr && !CFEqual(type, CFSTR("public.tiff"));
}

std::vector<std::wstring> SystemExtensions()
{
    static const struct
    {
        CFStringRef Type;
        const wchar_t* Extensions;
    } kTypes[] = {
        {CFSTR("public.heic"), L".heic,.heif,.hif"},
        {CFSTR("public.avif"), L".avif"},
        {CFSTR("public.jpeg-2000"), L".jp2,.j2k,.jpf"},
        {CFSTR("public.jpeg-xl"), L".jxl"},
        {CFSTR("com.adobe.raw-image"), L".dng"},
        {CFSTR("com.canon.cr2-raw-image"), L".cr2"},
        {CFSTR("com.canon.cr3-raw-image"), L".cr3"},
        {CFSTR("com.canon.crw-raw-image"), L".crw"},
        {CFSTR("com.nikon.raw-image"), L".nef"},
        {CFSTR("com.nikon.nrw-raw-image"), L".nrw"},
        {CFSTR("com.sony.arw-raw-image"), L".arw"},
        {CFSTR("com.sony.raw-image"), L".srf"},
        {CFSTR("com.sony.sr2-raw-image"), L".sr2"},
        {CFSTR("com.olympus.or-raw-image"), L".orf"},
        {CFSTR("com.olympus.raw-image"), L".orf"},
        {CFSTR("com.panasonic.rw2-raw-image"), L".rw2"},
        {CFSTR("com.panasonic.raw-image"), L".raw"},
        {CFSTR("com.fuji.raw-image"), L".raf"},
        {CFSTR("com.pentax.raw-image"), L".pef"},
        {CFSTR("com.samsung.raw-image"), L".srw"},
        {CFSTR("com.leica.rwl-raw-image"), L".rwl"},
        {CFSTR("com.leafamerica.raw-image"), L".mos"},
        {CFSTR("com.hasselblad.3fr-raw-image"), L".3fr"},
        {CFSTR("com.epson.raw-image"), L".erf"},
    };
    std::vector<std::wstring> lists;
    Ref<CFArrayRef> known(CGImageSourceCopyTypeIdentifiers());
    if (!known)
        return lists;
    const CFRange all = CFRangeMake(0, CFArrayGetCount(known.Get()));
    for (const auto& entry : kTypes)
    {
        if (CFArrayContainsValue(known.Get(), all, entry.Type))
            lists.emplace_back(entry.Extensions);
    }
    return lists;
}

}
}
