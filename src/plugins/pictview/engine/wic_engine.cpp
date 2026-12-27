// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "engine_support.h"

#include <wincodec.h>
#include <wrl/client.h>

#include "common/ExtendedLengthPath.h"

#include <algorithm>
#include <cwchar>
#include <limits>
#include <new>
#include <propidl.h>
#include <sstream>
#include <utility>

namespace pictview
{
using namespace engine;

namespace
{

ImageError MakeWicError(HRESULT hr, const wchar_t* message)
{
    if (hr == WINCODEC_ERR_COMPONENTNOTFOUND || hr == WINCODEC_ERR_UNKNOWNIMAGEFORMAT)
        return MakeError(ImageErrorCode::UnsupportedFormat, hr, message);
    return MakeError(ImageErrorCode::OpenFailed, hr, message);
}

bool IsCanceled(const CancellationToken& cancellation)
{
    return cancellation.IsCancellationRequested();
}

bool GetFriendlyDecoderName(IWICBitmapDecoder* decoder, std::wstring& name)
{
    Microsoft::WRL::ComPtr<IWICBitmapDecoderInfo> info;
    if (decoder == nullptr || FAILED(decoder->GetDecoderInfo(&info)) || info == nullptr)
        return false;

    UINT chars = 0;
    HRESULT hr = info->GetFriendlyName(0, nullptr, &chars);
    if (hr != WINCODEC_ERR_INSUFFICIENTBUFFER || chars == 0)
        return false;

    std::vector<wchar_t> buffer(chars);
    if (FAILED(info->GetFriendlyName(chars, buffer.data(), &chars)))
        return false;

    name.assign(buffer.data());
    return true;
}

bool TryGetUnsignedShortMetadata(IWICMetadataQueryReader* reader, const wchar_t* query, uint16_t& value)
{
    if (reader == nullptr)
        return false;

    PROPVARIANT prop;
    PropVariantInit(&prop);
    HRESULT hr = reader->GetMetadataByName(query, &prop);
    if (FAILED(hr))
    {
        PropVariantClear(&prop);
        return false;
    }

    bool ok = false;
    if (prop.vt == VT_UI1)
    {
        value = prop.bVal;
        ok = true;
    }
    else if (prop.vt == VT_UI2)
    {
        value = prop.uiVal;
        ok = true;
    }
    else if (prop.vt == VT_UI4 && prop.ulVal <= (std::numeric_limits<uint16_t>::max)())
    {
        value = static_cast<uint16_t>(prop.ulVal);
        ok = true;
    }

    PropVariantClear(&prop);
    return ok;
}

std::wstring WidenAsciiMetadata(LPCSTR value)
{
    std::wstring widened;
    if (value == nullptr)
        return widened;

    const BYTE* bytes = reinterpret_cast<const BYTE*>(value);
    while (*bytes != 0)
    {
        if (*bytes >= 0x80)
            return std::wstring();
        widened.push_back(static_cast<wchar_t>(*bytes));
        ++bytes;
    }
    return widened;
}

std::wstring MetadataPropVariantToString(const PROPVARIANT& prop)
{
    switch (prop.vt)
    {
    case VT_LPWSTR:
        return prop.pwszVal != nullptr ? std::wstring(prop.pwszVal) : std::wstring();
    case VT_BSTR:
        return prop.bstrVal != nullptr ? std::wstring(prop.bstrVal) : std::wstring();
    case VT_LPSTR:
        return WidenAsciiMetadata(prop.pszVal);
    case VT_UI1:
        return std::to_wstring(prop.bVal);
    case VT_UI2:
        return std::to_wstring(prop.uiVal);
    case VT_UI4:
        return std::to_wstring(prop.ulVal);
    case VT_I2:
        return std::to_wstring(prop.iVal);
    case VT_I4:
        return std::to_wstring(prop.lVal);
    case VT_R4:
    {
        std::wostringstream stream;
        stream << prop.fltVal;
        return stream.str();
    }
    case VT_R8:
    {
        std::wostringstream stream;
        stream << prop.dblVal;
        return stream.str();
    }
    case VT_FILETIME:
    {
        SYSTEMTIME time = {};
        if (!FileTimeToSystemTime(&prop.filetime, &time))
            return std::wstring();

        wchar_t buffer[32] = {};
        swprintf_s(buffer,
                   L"%04u-%02u-%02u %02u:%02u:%02u UTC",
                   time.wYear,
                   time.wMonth,
                   time.wDay,
                   time.wHour,
                   time.wMinute,
                   time.wSecond);
        return buffer;
    }
    default:
        return std::wstring();
    }
}

void AppendMetadataDetail(std::vector<ImageMetadataEntry>& details,
                          const wchar_t* name,
                          std::wstring value)
{
    TrimMetadataValue(value);
    if (name == nullptr || name[0] == L'\0' || value.empty())
        return;

    for (const ImageMetadataEntry& entry : details)
    {
        if (entry.Name == name)
            return;
    }

    ImageMetadataEntry entry;
    entry.Name = name;
    entry.Value = std::move(value);
    details.push_back(std::move(entry));
}

void TryAppendMetadataQuery(IWICMetadataQueryReader* reader,
                            const wchar_t* name,
                            const wchar_t* query,
                            std::vector<ImageMetadataEntry>& details)
{
    if (reader == nullptr || query == nullptr)
        return;

    PROPVARIANT prop;
    PropVariantInit(&prop);
    HRESULT hr = reader->GetMetadataByName(query, &prop);
    if (SUCCEEDED(hr))
        AppendMetadataDetail(details, name, MetadataPropVariantToString(prop));
    PropVariantClear(&prop);
}

void ProbeFrameMetadataDetails(IWICBitmapFrameDecode* frame,
                               std::vector<ImageMetadataEntry>& details)
{
    Microsoft::WRL::ComPtr<IWICMetadataQueryReader> reader;
    if (frame == nullptr || FAILED(frame->GetMetadataQueryReader(&reader)) || reader == nullptr)
        return;

    struct MetadataQuery
    {
        const wchar_t* Name;
        const wchar_t* Query;
    };

    const MetadataQuery queries[] = {
        {L"Image description", L"/app1/ifd/{ushort=270}"},
        {L"Image description", L"/ifd/{ushort=270}"},
        {L"Camera make", L"/app1/ifd/{ushort=271}"},
        {L"Camera make", L"/ifd/{ushort=271}"},
        {L"Camera model", L"/app1/ifd/{ushort=272}"},
        {L"Camera model", L"/ifd/{ushort=272}"},
        {L"Image date", L"/app1/ifd/{ushort=306}"},
        {L"Image date", L"/ifd/{ushort=306}"},
        {L"Artist", L"/app1/ifd/{ushort=315}"},
        {L"Artist", L"/ifd/{ushort=315}"},
        {L"Copyright", L"/app1/ifd/{ushort=33432}"},
        {L"Copyright", L"/ifd/{ushort=33432}"},
        {L"Exposure time", L"/app1/ifd/exif/{ushort=33434}"},
        {L"Exposure time", L"/ifd/exif/{ushort=33434}"},
        {L"F-number", L"/app1/ifd/exif/{ushort=33437}"},
        {L"F-number", L"/ifd/exif/{ushort=33437}"},
        {L"ISO speed", L"/app1/ifd/exif/{ushort=34855}"},
        {L"ISO speed", L"/ifd/exif/{ushort=34855}"},
        {L"Date taken", L"/app1/ifd/exif/{ushort=36867}"},
        {L"Date taken", L"/ifd/exif/{ushort=36867}"},
        {L"Date digitized", L"/app1/ifd/exif/{ushort=36868}"},
        {L"Date digitized", L"/ifd/exif/{ushort=36868}"},
        {L"Focal length", L"/app1/ifd/exif/{ushort=37386}"},
        {L"Focal length", L"/ifd/exif/{ushort=37386}"},
        {L"Lens model", L"/app1/ifd/exif/{ushort=42036}"},
        {L"Lens model", L"/ifd/exif/{ushort=42036}"},
    };

    for (const MetadataQuery& query : queries)
        TryAppendMetadataQuery(reader.Get(), query.Name, query.Query, details);
}

void AppendComments(IWICMetadataQueryReader* reader, std::wstring& comment)
{
    const wchar_t* const queries[] = {
        L"/com/TextEntry",
        L"/commentext/TextEntry",
        L"/tEXt/{str=Comment}",
        L"/tEXt/{str=Description}",
        L"/iTXt/TextEntry",
    };
    for (const wchar_t* query : queries)
    {
        PROPVARIANT value;
        PropVariantInit(&value);
        if (SUCCEEDED(reader->GetMetadataByName(query, &value)))
        {
            std::wstring text;
            if (value.vt == VT_LPSTR)
                text = DecodeCommentBytes(value.pszVal);
            else if (value.vt == VT_LPWSTR && value.pwszVal != nullptr)
                text = value.pwszVal;
            while (!text.empty() && (text.back() == L'\0' || text.back() == L'\r' || text.back() == L'\n' || text.back() == L' '))
                text.pop_back();
            if (!text.empty() && comment.find(text) == std::wstring::npos)
            {
                if (!comment.empty())
                    comment += L"\n";
                comment += text;
            }
        }
        PropVariantClear(&value);
    }
}

void ProbeFrameComment(IWICBitmapFrameDecode* frame, ImageFrameInfo& info)
{
    Microsoft::WRL::ComPtr<IWICMetadataQueryReader> reader;
    if (frame != nullptr && SUCCEEDED(frame->GetMetadataQueryReader(&reader)) && reader != nullptr)
        AppendComments(reader.Get(), info.Comment);
}

void ProbeOrientation(IWICBitmapFrameDecode* frame, ImageFrameInfo& info)
{
    Microsoft::WRL::ComPtr<IWICMetadataQueryReader> reader;
    if (frame == nullptr || FAILED(frame->GetMetadataQueryReader(&reader)) || reader == nullptr)
        return;

    uint16_t orientation = 1;
    if (TryGetUnsignedShortMetadata(reader.Get(), L"/app1/ifd/{ushort=274}", orientation) ||
        TryGetUnsignedShortMetadata(reader.Get(), L"/ifd/{ushort=274}", orientation))
    {
        info.HasOrientation = true;
        info.Orientation = orientation;
    }
}

void ProbeGifFrameMetadata(IWICBitmapFrameDecode* frame, ImageFrameInfo& info)
{
    Microsoft::WRL::ComPtr<IWICMetadataQueryReader> reader;
    if (frame == nullptr || FAILED(frame->GetMetadataQueryReader(&reader)) || reader == nullptr)
        return;

    uint16_t delayHundredths = 0;
    if (TryGetUnsignedShortMetadata(reader.Get(), L"/grctlext/Delay", delayHundredths))
    {
        info.HasAnimationDelay = true;
        info.AnimationDelayMilliseconds = static_cast<uint32_t>(delayHundredths) * 10u;
    }

    uint16_t disposal = 0;
    if (TryGetUnsignedShortMetadata(reader.Get(), L"/grctlext/Disposal", disposal) && disposal <= (std::numeric_limits<uint8_t>::max)())
    {
        info.HasGifDisposal = true;
        info.GifDisposal = static_cast<uint8_t>(disposal);
    }

    uint16_t left = 0;
    uint16_t top = 0;
    if (TryGetUnsignedShortMetadata(reader.Get(), L"/imgdesc/Left", left))
        info.OffsetLeft = left;
    if (TryGetUnsignedShortMetadata(reader.Get(), L"/imgdesc/Top", top))
        info.OffsetTop = top;
}

void ProbeGifCanvas(IWICBitmapDecoder* decoder, ImageMetadata& metadata)
{
    Microsoft::WRL::ComPtr<IWICMetadataQueryReader> reader;
    if (decoder == nullptr || FAILED(decoder->GetMetadataQueryReader(&reader)) || reader == nullptr)
        return;
    uint16_t width = 0;
    uint16_t height = 0;
    if (TryGetUnsignedShortMetadata(reader.Get(), L"/logscrdesc/Width", width) &&
        TryGetUnsignedShortMetadata(reader.Get(), L"/logscrdesc/Height", height) && width > 0 && height > 0)
    {
        metadata.CanvasWidth = width;
        metadata.CanvasHeight = height;
    }
    if (!metadata.Frames.empty())
        AppendComments(reader.Get(), metadata.Frames[0].Comment);
}

bool ParseExifTagQuery(const std::wstring& item, uint16_t& tag)
{
    const std::size_t equals = item.find(L"ushort=");
    if (equals == std::wstring::npos)
        return false;
    const unsigned long value = wcstoul(item.c_str() + equals + 7, nullptr, 10);
    if (value > 0xFFFF)
        return false;
    tag = static_cast<uint16_t>(value);
    return true;
}

std::wstring ExifPropVariantToString(uint16_t tag, const PROPVARIANT& prop)
{
    switch (prop.vt)
    {
    case VT_UI8:
        return FormatRational(prop.uhVal.QuadPart, false);
    case VT_I8:
        return FormatRational(static_cast<uint64_t>(prop.hVal.QuadPart), true);
    case VT_BLOB:
        return FormatExifBytes(tag, prop.blob.pBlobData, prop.blob.cbSize);
    case VT_VECTOR | VT_UI1:
        return FormatExifBytes(tag, prop.caub.pElems, prop.caub.cElems);
    case VT_VECTOR | VT_UI2:
        return JoinVector(prop.caui.pElems, prop.caui.cElems, [](USHORT v) { return std::to_wstring(v); });
    case VT_VECTOR | VT_UI4:
        return JoinVector(prop.caul.pElems, prop.caul.cElems, [](ULONG v) { return std::to_wstring(v); });
    case VT_VECTOR | VT_UI8:
        return JoinVector(prop.cauh.pElems, prop.cauh.cElems, [](ULARGE_INTEGER v) { return FormatRational(v.QuadPart, false); });
    case VT_VECTOR | VT_I8:
        return JoinVector(prop.cah.pElems, prop.cah.cElems,
                          [](LARGE_INTEGER v) { return FormatRational(static_cast<uint64_t>(v.QuadPart), true); });
    case VT_VECTOR | VT_LPSTR:
        return JoinVector(prop.calpstr.pElems, prop.calpstr.cElems, [](LPSTR v) { return WidenAsciiMetadata(v); });
    case VT_VECTOR | VT_LPWSTR:
        return JoinVector(prop.calpwstr.pElems, prop.calpwstr.cElems,
                          [](LPWSTR v) { return v != nullptr ? std::wstring(v) : std::wstring(); });
    default:
        return MetadataPropVariantToString(prop);
    }
}

void CollectExifTags(IWICMetadataQueryReader* reader, const wchar_t* group, std::vector<ImageExifEntry>& entries, int depth)
{
    constexpr std::size_t maximumEntries = 2048;
    Microsoft::WRL::ComPtr<IEnumString> names;
    if (reader == nullptr || depth > 3 || FAILED(reader->GetEnumerator(&names)) || names == nullptr)
        return;

    LPOLESTR rawName = nullptr;
    while (entries.size() < maximumEntries && names->Next(1, &rawName, nullptr) == S_OK)
    {
        const std::wstring item = rawName != nullptr ? rawName : L"";
        CoTaskMemFree(rawName);
        rawName = nullptr;

        PROPVARIANT value;
        PropVariantInit(&value);
        if (SUCCEEDED(reader->GetMetadataByName(item.c_str(), &value)))
        {
            if (value.vt == VT_UNKNOWN && value.punkVal != nullptr)
            {
                Microsoft::WRL::ComPtr<IWICMetadataQueryReader> child;
                if (SUCCEEDED(value.punkVal->QueryInterface(IID_PPV_ARGS(&child))))
                {
                    const wchar_t* childGroup = item == L"/exif"      ? L"Exif"
                                                : item == L"/gps"     ? L"GPS"
                                                : item == L"/interop" ? L"Interoperability"
                                                                      : group;
                    CollectExifTags(child.Get(), childGroup, entries, depth + 1);
                }
            }
            else
            {
                uint16_t tag = 0;
                if (ParseExifTagQuery(item, tag))
                {
                    ImageExifEntry entry;
                    entry.Tag = tag;
                    entry.Group = group;
                    entry.Name = ExifTagDisplayName(entry.Group, tag);
                    entry.Value = ExifPropVariantToString(tag, value);
                    switch (value.vt)
                    {
                    case VT_UI1:
                        entry.HasNumber = true;
                        entry.Number = value.bVal;
                        break;
                    case VT_UI2:
                        entry.HasNumber = true;
                        entry.Number = value.uiVal;
                        break;
                    case VT_UI4:
                        entry.HasNumber = true;
                        entry.Number = value.ulVal;
                        break;
                    case VT_I2:
                        entry.HasNumber = true;
                        entry.Number = value.iVal;
                        break;
                    case VT_I4:
                        entry.HasNumber = true;
                        entry.Number = value.lVal;
                        break;
                    }
                    TrimMetadataValue(entry.Value);
                    entries.push_back(std::move(entry));
                }
            }
        }
        PropVariantClear(&value);
    }
}

void ProbeFrameExif(IWICBitmapFrameDecode* frame, std::vector<ImageExifEntry>& entries)
{
    Microsoft::WRL::ComPtr<IWICMetadataQueryReader> reader;
    if (frame == nullptr || FAILED(frame->GetMetadataQueryReader(&reader)) || reader == nullptr)
        return;

    for (const wchar_t* root : {L"/app1/ifd", L"/ifd"})
    {
        PROPVARIANT value;
        PropVariantInit(&value);
        if (SUCCEEDED(reader->GetMetadataByName(root, &value)) && value.vt == VT_UNKNOWN && value.punkVal != nullptr)
        {
            Microsoft::WRL::ComPtr<IWICMetadataQueryReader> ifd;
            if (SUCCEEDED(value.punkVal->QueryInterface(IID_PPV_ARGS(&ifd))))
                CollectExifTags(ifd.Get(), L"IFD0", entries, 0);
        }
        PropVariantClear(&value);
        if (!entries.empty())
            break;
    }
}

ImagePixelFormat ClassifyPixelFormat(const GUID& format)
{
    if (IsEqualGUID(format, GUID_NULL))
        return ImagePixelFormat::Unknown;
    if (IsEqualGUID(format, GUID_WICPixelFormat1bppIndexed) || IsEqualGUID(format, GUID_WICPixelFormat2bppIndexed) ||
        IsEqualGUID(format, GUID_WICPixelFormat4bppIndexed) || IsEqualGUID(format, GUID_WICPixelFormat8bppIndexed))
        return ImagePixelFormat::Indexed;
    if (IsEqualGUID(format, GUID_WICPixelFormat16bppBGR555))
        return ImagePixelFormat::Bgr555;
    if (IsEqualGUID(format, GUID_WICPixelFormat32bppCMYK) || IsEqualGUID(format, GUID_WICPixelFormat64bppCMYK) ||
        IsEqualGUID(format, GUID_WICPixelFormat40bppCMYKAlpha) || IsEqualGUID(format, GUID_WICPixelFormat80bppCMYKAlpha))
        return ImagePixelFormat::Cmyk;
    return ImagePixelFormat::Other;
}

ImageContainer ClassifyContainer(const GUID& container)
{
    const struct
    {
        const GUID& Format;
        ImageContainer Container;
    } known[] = {
        {GUID_ContainerFormatBmp, ImageContainer::Bmp},
        {GUID_ContainerFormatGif, ImageContainer::Gif},
        {GUID_ContainerFormatIco, ImageContainer::Ico},
        {GUID_ContainerFormatJpeg, ImageContainer::Jpeg},
        {GUID_ContainerFormatPng, ImageContainer::Png},
        {GUID_ContainerFormatTiff, ImageContainer::Tiff},
        {GUID_ContainerFormatWmp, ImageContainer::JpegXr},
        {GUID_ContainerFormatDds, ImageContainer::Dds},
    };
    for (const auto& entry : known)
    {
        if (IsEqualGUID(container, entry.Format))
            return entry.Container;
    }
    return ImageContainer::Other;
}

void DescribePixelFormat(IWICImagingFactory* factory, const GUID& format, ImageFrameInfo& info)
{
    info.PixelFormat = ClassifyPixelFormat(format);
    if (factory == nullptr || IsEqualGUID(format, GUID_NULL))
        return;
    Microsoft::WRL::ComPtr<IWICComponentInfo> component;
    Microsoft::WRL::ComPtr<IWICPixelFormatInfo> pixelFormat;
    if (FAILED(factory->CreateComponentInfo(format, &component)) || FAILED(component.As(&pixelFormat)))
        return;
    UINT bits = 0;
    UINT channels = 0;
    if (SUCCEEDED(pixelFormat->GetBitsPerPixel(&bits)))
        info.BitsPerPixel = bits;
    if (SUCCEEDED(pixelFormat->GetChannelCount(&channels)))
        info.ChannelCount = channels;
}

ImageError ProbeFrame(IWICImagingFactory* factory,
                      IWICBitmapDecoder* decoder,
                      ImageContainer container,
                      uint32_t index,
                      ImageFrameInfo& info,
                      std::vector<ImageMetadataEntry>* details,
                      std::vector<ImageExifEntry>* exif)
{
    Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
    HRESULT hr = decoder->GetFrame(index, &frame);
    if (FAILED(hr))
        return MakeError(ImageErrorCode::MetadataFailed, hr, L"Unable to read image frame metadata.");

    UINT width = 0;
    UINT height = 0;
    hr = frame->GetSize(&width, &height);
    if (FAILED(hr))
        return MakeError(ImageErrorCode::MetadataFailed, hr, L"Unable to read image dimensions.");

    info.Width = width;
    info.Height = height;
    frame->GetResolution(&info.DpiX, &info.DpiY);
    GUID pixelFormat = GUID_NULL;
    frame->GetPixelFormat(&pixelFormat);
    DescribePixelFormat(factory, pixelFormat, info);
    ProbeOrientation(frame.Get(), info);
    ProbeFrameComment(frame.Get(), info);
    if (container == ImageContainer::Gif)
        ProbeGifFrameMetadata(frame.Get(), info);
    if (details != nullptr)
        ProbeFrameMetadataDetails(frame.Get(), *details);
    if (exif != nullptr)
        ProbeFrameExif(frame.Get(), *exif);
    return ImageError::Ok();
}

bool SourceIsSmallerThanFrame(IWICBitmapSource* source, const ImageFrameInfo& frameInfo)
{
    if (source == nullptr)
        return false;

    UINT width = 0;
    UINT height = 0;
    if (FAILED(source->GetSize(&width, &height)) || width == 0 || height == 0)
        return false;

    const uint64_t sourcePixels = static_cast<uint64_t>(width) * height;
    const uint64_t framePixels = static_cast<uint64_t>(frameInfo.Width) * frameInfo.Height;
    return sourcePixels > 0 && sourcePixels < framePixels;
}

void ReadPaletteIndices(IWICBitmapSource* source, uint32_t width, uint32_t height, std::vector<uint8_t>& indices)
{
    indices.clear();
    WICPixelFormatGUID format = {};
    if (FAILED(source->GetPixelFormat(&format)))
        return;
    uint32_t bits = 0;
    if (IsEqualGUID(format, GUID_WICPixelFormat1bppIndexed))
        bits = 1;
    else if (IsEqualGUID(format, GUID_WICPixelFormat2bppIndexed))
        bits = 2;
    else if (IsEqualGUID(format, GUID_WICPixelFormat4bppIndexed))
        bits = 4;
    else if (IsEqualGUID(format, GUID_WICPixelFormat8bppIndexed))
        bits = 8;
    else
        return;
    const uint64_t stride = (static_cast<uint64_t>(width) * bits + 7) / 8;
    const uint64_t size = stride * height;
    if (size > UINT_MAX)
        return;
    try
    {
        std::vector<uint8_t> packed(static_cast<size_t>(size));
        if (FAILED(source->CopyPixels(nullptr, static_cast<UINT>(stride), static_cast<UINT>(size), packed.data())))
            return;
        UnpackPaletteIndices(packed.data(), static_cast<uint32_t>(stride), width, height, bits, indices);
    }
    catch (const std::bad_alloc&)
    {
        indices.clear();
    }
}

DecodeFrameResult DecodeBitmapSourceToBgra(IWICImagingFactory* factory,
                                           IWICBitmapSource* source,
                                           const ImageFrameInfo& frameInfo,
                                           const DecodeOptions& options,
                                           const CancellationToken& cancellation)
{
    DecodeFrameResult result;

    if (source == nullptr)
    {
        result.Error = MakeError(ImageErrorCode::InvalidArgument, E_INVALIDARG, L"Image source is invalid.");
        return result;
    }

    if (IsCanceled(cancellation))
    {
        result.Error = MakeError(ImageErrorCode::Canceled, HRESULT_FROM_WIN32(ERROR_CANCELLED), L"Image decode was canceled.");
        return result;
    }

    UINT width = 0;
    UINT height = 0;
    HRESULT hr = source->GetSize(&width, &height);
    if (FAILED(hr))
    {
        result.Error = MakeError(ImageErrorCode::DecodeFailed, hr, L"Unable to read image source dimensions.");
        return result;
    }

    result.Error = CheckDecodeLimits(width, height, options.Limits);
    if (!result.Error.Succeeded())
        return result;

    Microsoft::WRL::ComPtr<IWICFormatConverter> converter;
    hr = factory->CreateFormatConverter(&converter);
    if (FAILED(hr))
    {
        result.Error = MakeError(ImageErrorCode::DecodeFailed, hr, L"Unable to create WIC format converter.");
        return result;
    }

    hr = converter->Initialize(source, GUID_WICPixelFormat32bppBGRA,
                               WICBitmapDitherTypeNone, nullptr, 0.0,
                               WICBitmapPaletteTypeCustom);
    if (FAILED(hr))
    {
        result.Error = MakeError(ImageErrorCode::DecodeFailed, hr, L"Unable to convert image source to 32-bit BGRA pixels.");
        return result;
    }

    if (IsCanceled(cancellation))
    {
        result.Error = MakeError(ImageErrorCode::Canceled, HRESULT_FROM_WIN32(ERROR_CANCELLED), L"Image decode was canceled.");
        return result;
    }

    result.Surface.Width = width;
    result.Surface.Height = height;
    result.Surface.Stride = width * 4u;
    const uint64_t byteCount = static_cast<uint64_t>(result.Surface.Stride) * height;

    try
    {
        result.Surface.Pixels.resize(static_cast<size_t>(byteCount));
    }
    catch (const std::bad_alloc&)
    {
        result.Error = MakeError(ImageErrorCode::OutOfMemory, E_OUTOFMEMORY, L"Unable to allocate decoded image buffer.");
        return result;
    }

    const uint32_t bandRows = DecodeBandRows(result.Surface.Stride, height);
    for (uint32_t top = 0; top < height; top += bandRows)
    {
        const uint32_t rows = std::min(bandRows, height - top);
        const WICRect band = {0, static_cast<INT>(top), static_cast<INT>(width), static_cast<INT>(rows)};
        hr = converter->CopyPixels(&band, result.Surface.Stride, result.Surface.Stride * rows,
                                   result.Surface.Pixels.data() + static_cast<size_t>(result.Surface.Stride) * top);
        if (FAILED(hr))
        {
            result.Surface.Pixels.clear();
            result.Error = MakeError(ImageErrorCode::DecodeFailed, hr, L"Unable to copy decoded image pixels.");
            return result;
        }
        if (rows == height)
            break;
        if (IsCanceled(cancellation))
            break;
        if (options.Progress)
            options.Progress(static_cast<uint32_t>((static_cast<uint64_t>(top + rows) * 100u) / height));
    }

    if (IsCanceled(cancellation))
    {
        result.Surface.Pixels.clear();
        result.Error = MakeError(ImageErrorCode::Canceled, HRESULT_FROM_WIN32(ERROR_CANCELLED), L"Image decode was canceled.");
        return result;
    }

    if (options.KeepPaletteIndices && !(options.ApplyOrientation && OrientationNeedsTransform(frameInfo.Orientation)))
        ReadPaletteIndices(source, width, height, result.Surface.PaletteIndices);

    if (options.ApplyOrientation)
    {
        result.Error = ApplyOrientation(result.Surface, frameInfo);
        if (!result.Error.Succeeded())
        {
            result.Surface.Pixels.clear();
            return result;
        }
    }

    result.Error = ImageError::Ok();
    return result;
}

bool GetEncoderSettings(ImageSaveFormat format, GUID& containerFormat, WICPixelFormatGUID& pixelFormat)
{
    switch (format)
    {
    case ImageSaveFormat::Png:
        containerFormat = GUID_ContainerFormatPng;
        pixelFormat = GUID_WICPixelFormat32bppBGRA;
        return true;
    case ImageSaveFormat::Jpeg:
        containerFormat = GUID_ContainerFormatJpeg;
        pixelFormat = GUID_WICPixelFormat24bppBGR;
        return true;
    case ImageSaveFormat::Bmp:
        containerFormat = GUID_ContainerFormatBmp;
        pixelFormat = GUID_WICPixelFormat24bppBGR;
        return true;
    case ImageSaveFormat::Tiff:
        containerFormat = GUID_ContainerFormatTiff;
        pixelFormat = GUID_WICPixelFormat32bppBGRA;
        return true;
    case ImageSaveFormat::Gif:
        containerFormat = GUID_ContainerFormatGif;
        pixelFormat = GUID_WICPixelFormat8bppIndexed;
        return true;
    default:
        return false;
    }
}

HRESULT WriteEncoderFloatOption(IPropertyBag2* properties, const wchar_t* name, float value)
{
    PROPBAG2 option = {};
    option.pstrName = const_cast<LPOLESTR>(name);

    VARIANT variant = {};
    variant.vt = VT_R4;
    variant.fltVal = value;

    return properties->Write(1, &option, &variant);
}

HRESULT WriteEncoderByteOption(IPropertyBag2* properties, const wchar_t* name, BYTE value)
{
    PROPBAG2 option = {};
    option.pstrName = const_cast<LPOLESTR>(name);

    VARIANT variant = {};
    variant.vt = VT_UI1;
    variant.bVal = value;

    return properties->Write(1, &option, &variant);
}

bool JpegSubsamplingToWic(ImageJpegSubsampling subsampling, BYTE& value)
{
    switch (subsampling)
    {
    case ImageJpegSubsampling::OneToOneOne:
        value = static_cast<BYTE>(WICJpegYCrCbSubsampling444);
        return true;
    case ImageJpegSubsampling::TwoToOneOne:
        value = static_cast<BYTE>(WICJpegYCrCbSubsampling422);
        return true;
    case ImageJpegSubsampling::Default:
    default:
        return false;
    }
}

bool TiffCompressionToWic(ImageTiffCompression compression, BYTE& value)
{
    switch (compression)
    {
    case ImageTiffCompression::None:
        value = static_cast<BYTE>(WICTiffCompressionNone);
        return true;
    case ImageTiffCompression::Lzw:
        value = static_cast<BYTE>(WICTiffCompressionLZW);
        return true;
    case ImageTiffCompression::Zip:
        value = static_cast<BYTE>(WICTiffCompressionZIP);
        return true;
    case ImageTiffCompression::Default:
    default:
        return false;
    }
}

HRESULT ConfigureEncoderProperties(IPropertyBag2* properties, const SaveOptions& options)
{
    if (properties == nullptr)
        return S_OK;

    if (options.Format == ImageSaveFormat::Jpeg)
    {
        HRESULT hr = WriteEncoderFloatOption(properties,
                                             L"ImageQuality",
                                             (std::max)(0.0f, (std::min)(1.0f, options.JpegQuality)));
        if (FAILED(hr))
            return hr;

        BYTE subsampling = 0;
        if (JpegSubsamplingToWic(options.JpegSubsampling, subsampling))
            hr = WriteEncoderByteOption(properties, L"JpegYCrCbSubsampling", subsampling);

        return hr;
    }

    if (options.Format == ImageSaveFormat::Tiff)
    {
        BYTE compression = 0;
        if (TiffCompressionToWic(options.TiffCompression, compression))
            return WriteEncoderByteOption(properties, L"TiffCompressionMethod", compression);
    }

    return S_OK;
}

ImageError MakeSaveError(HRESULT hr, const wchar_t* message)
{
    if (hr == WINCODEC_ERR_COMPONENTNOTFOUND || hr == WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT)
        return MakeError(ImageErrorCode::UnsupportedFormat, hr, message);
    return MakeError(ImageErrorCode::SaveFailed, hr, message);
}

class ComApartment
{
public:
    ComApartment()
    {
        m_hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (m_hr == S_OK || m_hr == S_FALSE)
        {
            m_ownsApartment = true;
        }
        else if (m_hr == RPC_E_CHANGED_MODE)
        {
            m_hr = S_OK;
        }
    }

    ~ComApartment()
    {
        if (m_ownsApartment)
            CoUninitialize();
    }

    HRESULT Result() const { return m_hr; }

private:
    HRESULT m_hr = S_OK;
    bool m_ownsApartment = false;
};

class WicFrameSource final : public ImageFrameSource
{
public:
    WicFrameSource(Microsoft::WRL::ComPtr<IWICImagingFactory> factory, std::shared_ptr<std::vector<uint8_t>> bytes,
                   Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder)
        : m_factory(std::move(factory)), m_bytes(std::move(bytes)), m_decoder(std::move(decoder))
    {
    }

    DecodeFrameResult Decode(uint32_t frameIndex, const ImageFrameInfo& frameInfo, const DecodeOptions& options,
                             const CancellationToken& cancellation) override;
    DecodeFrameResult DecodeThumbnail(uint32_t frameIndex, const ImageFrameInfo& frameInfo, uint32_t maxWidth, uint32_t maxHeight,
                                      const ThumbnailDecodeOptions& thumbnailOptions, const DecodeOptions& options,
                                      const CancellationToken& cancellation) override;

private:
    Microsoft::WRL::ComPtr<IWICImagingFactory> m_factory;
    std::shared_ptr<std::vector<uint8_t>> m_bytes;
    Microsoft::WRL::ComPtr<IWICBitmapDecoder> m_decoder;
};

DecodeFrameResult WicFrameSource::Decode(uint32_t frameIndex, const ImageFrameInfo& frameInfo, const DecodeOptions& options,
                                         const CancellationToken& cancellation)
{
    DecodeFrameResult result;
    Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
    HRESULT hr = m_decoder->GetFrame(frameIndex, &frame);
    if (FAILED(hr))
    {
        result.Error = MakeError(ImageErrorCode::DecodeFailed, hr, L"Unable to read the requested image frame.");
        return result;
    }

    result = DecodeBitmapSourceToBgra(m_factory.Get(), frame.Get(), frameInfo, options, cancellation);
    result.Source = DecodeFrameResult::SourceKind::FullFrame;
    return result;
}

DecodeFrameResult WicFrameSource::DecodeThumbnail(uint32_t frameIndex, const ImageFrameInfo& frameInfo, uint32_t maxWidth,
                                                  uint32_t maxHeight, const ThumbnailDecodeOptions& thumbnailOptions,
                                                  const DecodeOptions& options, const CancellationToken& cancellation)
{
    DecodeFrameResult result;
    Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
    HRESULT hr = m_decoder->GetFrame(frameIndex, &frame);
    if (FAILED(hr))
    {
        result.Error = MakeError(ImageErrorCode::DecodeFailed, hr, L"Unable to read the requested image frame.");
        return result;
    }

    Microsoft::WRL::ComPtr<IWICBitmapSource> source;
    DecodeFrameResult::SourceKind sourceKind = DecodeFrameResult::SourceKind::FullFrame;

    if (thumbnailOptions.UseEmbeddedThumbnailSources)
    {
        Microsoft::WRL::ComPtr<IWICBitmapSource> embeddedThumbnail;
        if (SUCCEEDED(frame->GetThumbnail(&embeddedThumbnail)) &&
            SourceIsSmallerThanFrame(embeddedThumbnail.Get(), frameInfo))
        {
            source = embeddedThumbnail;
            sourceKind = DecodeFrameResult::SourceKind::EmbeddedThumbnail;
        }

        if (source == nullptr && frameIndex == 0)
        {
            Microsoft::WRL::ComPtr<IWICBitmapSource> preview;
            if (SUCCEEDED(m_decoder->GetPreview(&preview)) &&
                SourceIsSmallerThanFrame(preview.Get(), frameInfo))
            {
                source = preview;
                sourceKind = DecodeFrameResult::SourceKind::DecoderPreview;
            }
        }
    }

    if (source == nullptr)
    {
        hr = frame.As(&source);
        if (FAILED(hr))
        {
            result.Error = MakeError(ImageErrorCode::DecodeFailed, hr, L"Unable to use image frame as a WIC bitmap source.");
            return result;
        }
    }

    UINT sourceWidth = 0;
    UINT sourceHeight = 0;
    hr = source->GetSize(&sourceWidth, &sourceHeight);
    if (FAILED(hr))
    {
        result.Error = MakeError(ImageErrorCode::DecodeFailed, hr, L"Unable to read image source dimensions.");
        return result;
    }

    const uint32_t preOrientationMaxWidth = OrientationSwapsDimensions(frameInfo.Orientation) ? maxHeight : maxWidth;
    const uint32_t preOrientationMaxHeight = OrientationSwapsDimensions(frameInfo.Orientation) ? maxWidth : maxHeight;

    uint32_t targetWidth = sourceWidth;
    uint32_t targetHeight = sourceHeight;
    FitWithinBounds(sourceWidth, sourceHeight, preOrientationMaxWidth, preOrientationMaxHeight, targetWidth, targetHeight);

    Microsoft::WRL::ComPtr<IWICBitmapSource> decodeSource = source;
    if (targetWidth != sourceWidth || targetHeight != sourceHeight)
    {
        Microsoft::WRL::ComPtr<IWICBitmapScaler> scaler;
        hr = m_factory->CreateBitmapScaler(&scaler);
        if (FAILED(hr))
        {
            result.Error = MakeError(ImageErrorCode::DecodeFailed, hr, L"Unable to create WIC thumbnail scaler.");
            return result;
        }

        hr = scaler->Initialize(source.Get(), targetWidth, targetHeight, WICBitmapInterpolationModeFant);
        if (FAILED(hr))
        {
            result.Error = MakeError(ImageErrorCode::DecodeFailed, hr, L"Unable to scale image source for thumbnail output.");
            return result;
        }

        hr = scaler.As(&decodeSource);
        if (FAILED(hr))
        {
            result.Error = MakeError(ImageErrorCode::DecodeFailed, hr, L"Unable to use scaled thumbnail source.");
            return result;
        }
    }

    result = DecodeBitmapSourceToBgra(m_factory.Get(), decodeSource.Get(), frameInfo, options, cancellation);
    result.Source = sourceKind;
    return result;
}

}

struct ImageEngine::Backend
{
    ComApartment Apartment;
    Microsoft::WRL::ComPtr<IWICImagingFactory> Factory;

    OpenDocumentResult OpenDecoder(Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder, std::shared_ptr<std::vector<uint8_t>> bytes,
                                   const CancellationToken& cancellation) const;
    SaveImageResult EncodeSurface(const ImageSurface& surface, IStream* stream, const SaveOptions& options,
                                  const CancellationToken& cancellation, const GUID& containerFormat,
                                  const GUID& targetPixelFormat) const;
};

ImageEngine::ImageEngine()
    : m_backend(std::make_unique<Backend>())
{
    HRESULT hr = m_backend->Apartment.Result();
    if (FAILED(hr))
    {
        m_initializationError = MakeError(ImageErrorCode::ComInitializationFailed, hr, L"Unable to initialize COM for WIC.");
        return;
    }

    hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                          IID_PPV_ARGS(&m_backend->Factory));
    if (FAILED(hr))
    {
        m_initializationError = MakeError(ImageErrorCode::WicFactoryFailed, hr, L"Unable to create WIC imaging factory.");
        return;
    }

    m_initializationError = ImageError::Ok();
}

ImageEngine::~ImageEngine() = default;

bool ImageEngine::IsAvailable() const
{
    return m_initializationError.Succeeded() && m_backend->Factory != nullptr;
}

std::vector<std::wstring> ImageEngine::DecoderFileExtensions() const
{
    std::vector<std::wstring> lists;
    if (!m_backend->Factory)
        return lists;
    Microsoft::WRL::ComPtr<IEnumUnknown> components;
    if (FAILED(m_backend->Factory->CreateComponentEnumerator(WICDecoder, WICComponentEnumerateDefault, &components)) || !components)
        return lists;
    Microsoft::WRL::ComPtr<IUnknown> component;
    ULONG fetched = 0;
    while (components->Next(1, &component, &fetched) == S_OK && fetched == 1)
    {
        Microsoft::WRL::ComPtr<IWICBitmapCodecInfo> codec;
        UINT length = 0;
        if (SUCCEEDED(component.As(&codec)) && SUCCEEDED(codec->GetFileExtensions(0, nullptr, &length)) && length > 0)
        {
            std::wstring extensions(length, L'\0');
            if (SUCCEEDED(codec->GetFileExtensions(length, extensions.data(), &length)))
            {
                extensions.resize(wcsnlen(extensions.c_str(), extensions.size()));
                lists.push_back(std::move(extensions));
            }
        }
        component.Reset();
    }
    return lists;
}

OpenDocumentResult ImageEngine::OpenPath(const wchar_t* path,
                                         const CancellationToken& cancellation) const
{
    OpenDocumentResult result;
    if (path == nullptr || path[0] == L'\0')
    {
        result.Error = MakeError(ImageErrorCode::InvalidArgument, E_INVALIDARG, L"Image path is empty.");
        return result;
    }

    if (!IsAvailable())
    {
        result.Error = m_initializationError;
        return result;
    }

    if (IsCanceled(cancellation))
    {
        result.Error = MakeError(ImageErrorCode::Canceled, HRESULT_FROM_WIN32(ERROR_CANCELLED), L"Image open was canceled.");
        return result;
    }

    Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;
    const std::wstring openPath = Sally::ToExtendedLengthPath(path);
    HRESULT hr = m_backend->Factory->CreateDecoderFromFilename(openPath.c_str(), nullptr, GENERIC_READ,
                                                      WICDecodeMetadataCacheOnDemand,
                                                      &decoder);
    if (FAILED(hr))
    {
        result.Error = MakeWicError(hr, L"Unable to open image with WIC.");
        return result;
    }

    return m_backend->OpenDecoder(decoder, nullptr, cancellation);
}

OpenDocumentResult ImageEngine::OpenBytes(std::vector<uint8_t> bytes, const CancellationToken& cancellation) const
{
    OpenDocumentResult result;
    if (!IsAvailable())
    {
        result.Error = m_initializationError;
        return result;
    }

    if (IsCanceled(cancellation))
    {
        result.Error = MakeError(ImageErrorCode::Canceled, HRESULT_FROM_WIN32(ERROR_CANCELLED), L"Image open was canceled.");
        return result;
    }

    if (bytes.empty())
    {
        result.Error = MakeError(ImageErrorCode::UnsupportedFormat, WINCODEC_ERR_UNKNOWNIMAGEFORMAT, L"Unable to open image stream with WIC.");
        return result;
    }

    if (bytes.size() > (std::numeric_limits<DWORD>::max)())
    {
        result.Error = MakeError(ImageErrorCode::SizeLimitExceeded, HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE), L"Image data is too large.");
        return result;
    }

    auto held = std::make_shared<std::vector<uint8_t>>(std::move(bytes));
    Microsoft::WRL::ComPtr<IWICStream> stream;
    HRESULT hr = m_backend->Factory->CreateStream(&stream);
    if (SUCCEEDED(hr))
        hr = stream->InitializeFromMemory(held->data(), static_cast<DWORD>(held->size()));
    Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;
    if (SUCCEEDED(hr))
        hr = m_backend->Factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder);
    if (FAILED(hr))
    {
        result.Error = MakeWicError(hr, L"Unable to open image stream with WIC.");
        return result;
    }

    return m_backend->OpenDecoder(decoder, std::move(held), cancellation);
}

OpenDocumentResult ImageEngine::Backend::OpenDecoder(Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder,
                                                     std::shared_ptr<std::vector<uint8_t>> bytes,
                                                     const CancellationToken& cancellation) const
{
    OpenDocumentResult result;
    if (IsCanceled(cancellation))
    {
        result.Error = MakeError(ImageErrorCode::Canceled, HRESULT_FROM_WIN32(ERROR_CANCELLED), L"Image open was canceled.");
        return result;
    }

    ImageMetadata metadata;
    GUID containerFormat = GUID_NULL;
    HRESULT hr = decoder->GetContainerFormat(&containerFormat);
    if (FAILED(hr))
    {
        result.Error = MakeError(ImageErrorCode::MetadataFailed, hr, L"Unable to read image container format.");
        return result;
    }
    metadata.ContainerFormat = ClassifyContainer(containerFormat);
    GetFriendlyDecoderName(decoder.Get(), metadata.ContainerName);

    UINT frameCount = 0;
    hr = decoder->GetFrameCount(&frameCount);
    if (FAILED(hr) || frameCount == 0)
    {
        result.Error = MakeError(ImageErrorCode::MetadataFailed, FAILED(hr) ? hr : WINCODEC_ERR_BADIMAGE, L"Unable to read image frame count.");
        return result;
    }

    try
    {
        metadata.Frames.resize(frameCount);
    }
    catch (const std::bad_alloc&)
    {
        result.Error = MakeError(ImageErrorCode::OutOfMemory, E_OUTOFMEMORY, L"Unable to allocate image metadata.");
        return result;
    }

    for (UINT i = 0; i < frameCount; ++i)
    {
        if (IsCanceled(cancellation))
        {
            result.Error = MakeError(ImageErrorCode::Canceled, HRESULT_FROM_WIN32(ERROR_CANCELLED), L"Image open was canceled.");
            return result;
        }

        result.Error = ProbeFrame(Factory.Get(),
                                  decoder.Get(),
                                  metadata.ContainerFormat,
                                  i,
                                  metadata.Frames[i],
                                  i == 0 ? &metadata.Details : nullptr,
                                  &metadata.Frames[i].Exif);
        if (!result.Error.Succeeded())
            return result;
    }
    if (metadata.ContainerFormat == ImageContainer::Gif)
        ProbeGifCanvas(decoder.Get(), metadata);
    metadata.Exif = metadata.Frames[0].Exif;

    return MakeDocument(std::make_unique<WicFrameSource>(Factory, std::move(bytes), std::move(decoder)), std::move(metadata));
}

SaveImageResult ImageEngine::SaveSurfaceToPath(const ImageSurface& surface,
                                               const wchar_t* path,
                                               const SaveOptions& options,
                                               const CancellationToken& cancellation) const
{
    SaveImageResult result;
    if (path == nullptr || path[0] == L'\0')
    {
        result.Error = MakeError(ImageErrorCode::InvalidArgument, E_INVALIDARG, L"Output image path is empty.");
        return result;
    }

    if (!IsAvailable())
    {
        result.Error = m_initializationError;
        return result;
    }

    if (IsCanceled(cancellation))
    {
        result.Error = MakeError(ImageErrorCode::Canceled, HRESULT_FROM_WIN32(ERROR_CANCELLED), L"Image save was canceled.");
        return result;
    }

    result.Error = ValidateSaveSurface(surface);
    if (!result.Error.Succeeded())
        return result;

    GUID containerFormat = GUID_NULL;
    WICPixelFormatGUID targetPixelFormat = GUID_NULL;
    if (!GetEncoderSettings(options.Format, containerFormat, targetPixelFormat))
    {
        result.Error = MakeError(ImageErrorCode::UnsupportedFormat, E_INVALIDARG, L"Requested image save format is unsupported.");
        return result;
    }

    Microsoft::WRL::ComPtr<IWICStream> stream;
    HRESULT hr = m_backend->Factory->CreateStream(&stream);
    if (FAILED(hr))
    {
        result.Error = MakeSaveError(hr, L"Unable to create WIC output stream.");
        return result;
    }

    hr = stream->InitializeFromFilename(path, GENERIC_WRITE);
    if (FAILED(hr))
    {
        result.Error = MakeSaveError(hr, L"Unable to open output image file.");
        return result;
    }

    return m_backend->EncodeSurface(surface, stream.Get(), options, cancellation, containerFormat, targetPixelFormat);
}

SaveImageResult ImageEngine::SaveSurfaceToBytes(const ImageSurface& surface, std::vector<uint8_t>& bytes,
                                                const SaveOptions& options) const
{
    bytes.clear();
    SaveImageResult result;
    if (!IsAvailable())
    {
        result.Error = m_initializationError;
        return result;
    }
    result.Error = ValidateSaveSurface(surface);
    if (!result.Error.Succeeded())
        return result;
    GUID containerFormat = GUID_NULL;
    WICPixelFormatGUID targetPixelFormat = GUID_NULL;
    if (!GetEncoderSettings(options.Format, containerFormat, targetPixelFormat))
    {
        result.Error = MakeError(ImageErrorCode::UnsupportedFormat, E_INVALIDARG, L"Requested image save format is unsupported.");
        return result;
    }

    Microsoft::WRL::ComPtr<IStream> stream;
    HRESULT hr = CreateStreamOnHGlobal(nullptr, TRUE, &stream);
    if (FAILED(hr))
    {
        result.Error = MakeSaveError(hr, L"Unable to create a memory stream.");
        return result;
    }
    result = m_backend->EncodeSurface(surface, stream.Get(), options, CancellationToken(), containerFormat, targetPixelFormat);
    if (!result.Succeeded())
        return result;

    HGLOBAL memory = nullptr;
    STATSTG stat = {};
    if (FAILED(stream->Stat(&stat, STATFLAG_NONAME)) || FAILED(GetHGlobalFromStream(stream.Get(), &memory)) ||
        stat.cbSize.QuadPart > SIZE_MAX)
    {
        result.Error = MakeSaveError(E_FAIL, L"Unable to read the encoded image.");
        return result;
    }
    const void* data = GlobalLock(memory);
    if (data == nullptr)
    {
        result.Error = MakeSaveError(E_OUTOFMEMORY, L"Unable to read the encoded image.");
        return result;
    }
    const uint8_t* begin = static_cast<const uint8_t*>(data);
    bytes.assign(begin, begin + static_cast<size_t>(stat.cbSize.QuadPart));
    GlobalUnlock(memory);
    return result;
}

SaveImageResult ImageEngine::Backend::EncodeSurface(const ImageSurface& surface, IStream* stream, const SaveOptions& options,
                                                    const CancellationToken& cancellation, const GUID& containerFormat,
                                                    const GUID& targetPixelFormat) const
{
    SaveImageResult result;
    Microsoft::WRL::ComPtr<IWICBitmapEncoder> encoder;
    HRESULT hr = Factory->CreateEncoder(containerFormat, nullptr, &encoder);
    if (FAILED(hr))
    {
        result.Error = MakeSaveError(hr, L"Unable to create WIC encoder.");
        return result;
    }

    hr = encoder->Initialize(stream, WICBitmapEncoderNoCache);
    if (FAILED(hr))
    {
        result.Error = MakeSaveError(hr, L"Unable to initialize WIC encoder.");
        return result;
    }

    Microsoft::WRL::ComPtr<IWICBitmapFrameEncode> frame;
    Microsoft::WRL::ComPtr<IPropertyBag2> properties;
    hr = encoder->CreateNewFrame(&frame, &properties);
    if (FAILED(hr))
    {
        result.Error = MakeSaveError(hr, L"Unable to create WIC encoder frame.");
        return result;
    }

    hr = ConfigureEncoderProperties(properties.Get(), options);
    if (FAILED(hr))
    {
        result.Error = MakeSaveError(hr, L"Unable to configure WIC encoder options.");
        return result;
    }

    hr = frame->Initialize(properties.Get());
    if (FAILED(hr))
    {
        result.Error = MakeSaveError(hr, L"Unable to initialize WIC encoder frame.");
        return result;
    }

    hr = frame->SetSize(surface.Width, surface.Height);
    if (FAILED(hr))
    {
        result.Error = MakeSaveError(hr, L"Unable to set output image dimensions.");
        return result;
    }

    if (options.DpiX > 0.0 && options.DpiY > 0.0)
        frame->SetResolution(options.DpiX, options.DpiY);

    const uint64_t sourceBytes = static_cast<uint64_t>(surface.Stride) * surface.Height;
    Microsoft::WRL::ComPtr<IWICBitmap> bitmap;
    hr = Factory->CreateBitmapFromMemory(surface.Width,
                                           surface.Height,
                                           GUID_WICPixelFormat32bppBGRA,
                                           surface.Stride,
                                           static_cast<UINT>(sourceBytes),
                                           const_cast<BYTE*>(surface.Pixels.data()),
                                           &bitmap);
    if (FAILED(hr))
    {
        result.Error = MakeSaveError(hr, L"Unable to create WIC bitmap from decoded image surface.");
        return result;
    }

    WICPixelFormatGUID actualPixelFormat = targetPixelFormat;
    hr = frame->SetPixelFormat(&actualPixelFormat);
    if (FAILED(hr))
    {
        result.Error = MakeSaveError(hr, L"Unable to set output image pixel format.");
        return result;
    }

    Microsoft::WRL::ComPtr<IWICPalette> palette;
    if (options.Format == ImageSaveFormat::Gif)
    {
        hr = Factory->CreatePalette(&palette);
        if (FAILED(hr))
        {
            result.Error = MakeSaveError(hr, L"Unable to create WIC GIF palette.");
            return result;
        }

        hr = palette->InitializeFromBitmap(bitmap.Get(), 256, FALSE);
        if (FAILED(hr))
        {
            result.Error = MakeSaveError(hr, L"Unable to build WIC GIF palette.");
            return result;
        }

        hr = frame->SetPalette(palette.Get());
        if (FAILED(hr))
        {
            result.Error = MakeSaveError(hr, L"Unable to set WIC GIF palette.");
            return result;
        }
    }

    if (IsCanceled(cancellation))
    {
        result.Error = MakeError(ImageErrorCode::Canceled, HRESULT_FROM_WIN32(ERROR_CANCELLED), L"Image save was canceled.");
        return result;
    }

    Microsoft::WRL::ComPtr<IWICBitmapSource> source;
    hr = bitmap.As(&source);
    if (FAILED(hr))
    {
        result.Error = MakeSaveError(hr, L"Unable to use decoded image surface as a WIC bitmap source.");
        return result;
    }

    Microsoft::WRL::ComPtr<IWICFormatConverter> converter;
    if (!IsEqualGUID(actualPixelFormat, GUID_WICPixelFormat32bppBGRA))
    {
        hr = Factory->CreateFormatConverter(&converter);
        if (FAILED(hr))
        {
            result.Error = MakeSaveError(hr, L"Unable to create WIC save format converter.");
            return result;
        }

        hr = converter->Initialize(bitmap.Get(),
                                   actualPixelFormat,
                                   options.Format == ImageSaveFormat::Gif ? WICBitmapDitherTypeSolid : WICBitmapDitherTypeNone,
                                   palette.Get(),
                                   0.0,
                                   WICBitmapPaletteTypeCustom);
        if (FAILED(hr))
        {
            result.Error = MakeSaveError(hr, L"Unable to convert image surface for WIC encoder.");
            return result;
        }
        hr = converter.As(&source);
        if (FAILED(hr))
        {
            result.Error = MakeSaveError(hr, L"Unable to use converted image surface as a WIC bitmap source.");
            return result;
        }
    }

    hr = frame->WriteSource(source.Get(), nullptr);
    if (FAILED(hr))
    {
        result.Error = MakeSaveError(hr, L"Unable to write encoded image pixels.");
        return result;
    }

    hr = frame->Commit();
    if (FAILED(hr))
    {
        result.Error = MakeSaveError(hr, L"Unable to commit WIC encoder frame.");
        return result;
    }

    hr = encoder->Commit();
    if (FAILED(hr))
    {
        result.Error = MakeSaveError(hr, L"Unable to commit WIC encoder.");
        return result;
    }

    result.Error = ImageError::Ok();
    return result;
}

}
