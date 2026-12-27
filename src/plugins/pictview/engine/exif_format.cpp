// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "engine_support.h"

#include <cstring>
#include <iterator>

#include "common/SalCrt.h"

namespace pictview
{
namespace engine
{

void TrimMetadataValue(std::wstring& value)
{
    const std::size_t terminator = value.find(L'\0');
    if (terminator != std::wstring::npos)
        value.resize(terminator);

    const std::size_t first = value.find_first_not_of(L" \t\r\n");
    if (first == std::wstring::npos)
    {
        value.clear();
        return;
    }

    const std::size_t last = value.find_last_not_of(L" \t\r\n");
    value = value.substr(first, last - first + 1);
}

namespace
{

struct ExifTagName
{
    uint16_t Tag;
    const wchar_t* Name;
};

const ExifTagName ExifTagNames[] = {
    {0x0001, L"InteroperabilityIndex"}, {0x0002, L"InteroperabilityVersion"},
    {0x00FE, L"NewSubfileType"}, {0x0100, L"ImageWidth"}, {0x0101, L"ImageLength"},
    {0x0102, L"BitsPerSample"}, {0x0103, L"Compression"}, {0x0106, L"PhotometricInterpretation"},
    {0x010D, L"DocumentName"}, {0x010E, L"ImageDescription"}, {0x010F, L"Make"}, {0x0110, L"Model"},
    {0x0111, L"StripOffsets"}, {0x0112, L"Orientation"}, {0x0115, L"SamplesPerPixel"},
    {0x0116, L"RowsPerStrip"}, {0x0117, L"StripByteCounts"}, {0x011A, L"XResolution"},
    {0x011B, L"YResolution"}, {0x011C, L"PlanarConfiguration"}, {0x0128, L"ResolutionUnit"},
    {0x012D, L"TransferFunction"}, {0x0131, L"Software"}, {0x0132, L"DateTime"}, {0x013B, L"Artist"},
    {0x013C, L"HostComputer"}, {0x013E, L"WhitePoint"}, {0x013F, L"PrimaryChromaticities"},
    {0x0201, L"JPEGInterchangeFormat"}, {0x0202, L"JPEGInterchangeFormatLength"},
    {0x0211, L"YCbCrCoefficients"}, {0x0212, L"YCbCrSubSampling"}, {0x0213, L"YCbCrPositioning"},
    {0x0214, L"ReferenceBlackWhite"}, {0x4746, L"Rating"}, {0x4749, L"RatingPercent"},
    {0x8298, L"Copyright"}, {0x829A, L"ExposureTime"}, {0x829D, L"FNumber"}, {0x8769, L"ExifIFDPointer"},
    {0x8822, L"ExposureProgram"}, {0x8824, L"SpectralSensitivity"}, {0x8825, L"GPSInfoIFDPointer"},
    {0x8827, L"PhotographicSensitivity"}, {0x8828, L"OECF"}, {0x8830, L"SensitivityType"},
    {0x8831, L"StandardOutputSensitivity"}, {0x8832, L"RecommendedExposureIndex"}, {0x8833, L"ISOSpeed"},
    {0x9000, L"ExifVersion"}, {0x9003, L"DateTimeOriginal"}, {0x9004, L"DateTimeDigitized"},
    {0x9010, L"OffsetTime"}, {0x9011, L"OffsetTimeOriginal"}, {0x9012, L"OffsetTimeDigitized"},
    {0x9101, L"ComponentsConfiguration"}, {0x9102, L"CompressedBitsPerPixel"},
    {0x9201, L"ShutterSpeedValue"}, {0x9202, L"ApertureValue"}, {0x9203, L"BrightnessValue"},
    {0x9204, L"ExposureBiasValue"}, {0x9205, L"MaxApertureValue"}, {0x9206, L"SubjectDistance"},
    {0x9207, L"MeteringMode"}, {0x9208, L"LightSource"}, {0x9209, L"Flash"}, {0x920A, L"FocalLength"},
    {0x9214, L"SubjectArea"}, {0x927C, L"MakerNote"}, {0x9286, L"UserComment"},
    {0x9290, L"SubSecTime"}, {0x9291, L"SubSecTimeOriginal"}, {0x9292, L"SubSecTimeDigitized"},
    {0x9C9B, L"XPTitle"}, {0x9C9C, L"XPComment"}, {0x9C9D, L"XPAuthor"}, {0x9C9E, L"XPKeywords"},
    {0x9C9F, L"XPSubject"}, {0xA000, L"FlashpixVersion"}, {0xA001, L"ColorSpace"},
    {0xA002, L"PixelXDimension"}, {0xA003, L"PixelYDimension"}, {0xA004, L"RelatedSoundFile"},
    {0xA005, L"InteroperabilityIFDPointer"}, {0xA20B, L"FlashEnergy"},
    {0xA20C, L"SpatialFrequencyResponse"}, {0xA20E, L"FocalPlaneXResolution"},
    {0xA20F, L"FocalPlaneYResolution"}, {0xA210, L"FocalPlaneResolutionUnit"},
    {0xA214, L"SubjectLocation"}, {0xA215, L"ExposureIndex"}, {0xA217, L"SensingMethod"},
    {0xA300, L"FileSource"}, {0xA301, L"SceneType"}, {0xA302, L"CFAPattern"},
    {0xA401, L"CustomRendered"}, {0xA402, L"ExposureMode"}, {0xA403, L"WhiteBalance"},
    {0xA404, L"DigitalZoomRatio"}, {0xA405, L"FocalLengthIn35mmFilm"}, {0xA406, L"SceneCaptureType"},
    {0xA407, L"GainControl"}, {0xA408, L"Contrast"}, {0xA409, L"Saturation"}, {0xA40A, L"Sharpness"},
    {0xA40B, L"DeviceSettingDescription"}, {0xA40C, L"SubjectDistanceRange"},
    {0xA420, L"ImageUniqueID"}, {0xA430, L"CameraOwnerName"}, {0xA431, L"BodySerialNumber"},
    {0xA432, L"LensSpecification"}, {0xA433, L"LensMake"}, {0xA434, L"LensModel"},
    {0xA435, L"LensSerialNumber"}, {0xA460, L"CompositeImage"}, {0xA500, L"Gamma"},
};

const ExifTagName GpsTagNames[] = {
    {0x0000, L"GPSVersionID"}, {0x0001, L"GPSLatitudeRef"}, {0x0002, L"GPSLatitude"},
    {0x0003, L"GPSLongitudeRef"}, {0x0004, L"GPSLongitude"}, {0x0005, L"GPSAltitudeRef"},
    {0x0006, L"GPSAltitude"}, {0x0007, L"GPSTimeStamp"}, {0x0008, L"GPSSatellites"},
    {0x0009, L"GPSStatus"}, {0x000A, L"GPSMeasureMode"}, {0x000B, L"GPSDOP"}, {0x000C, L"GPSSpeedRef"},
    {0x000D, L"GPSSpeed"}, {0x000E, L"GPSTrackRef"}, {0x000F, L"GPSTrack"}, {0x0010, L"GPSImgDirectionRef"},
    {0x0011, L"GPSImgDirection"}, {0x0012, L"GPSMapDatum"}, {0x0013, L"GPSDestLatitudeRef"},
    {0x0014, L"GPSDestLatitude"}, {0x0015, L"GPSDestLongitudeRef"}, {0x0016, L"GPSDestLongitude"},
    {0x0017, L"GPSDestBearingRef"}, {0x0018, L"GPSDestBearing"}, {0x0019, L"GPSDestDistanceRef"},
    {0x001A, L"GPSDestDistance"}, {0x001B, L"GPSProcessingMethod"}, {0x001C, L"GPSAreaInformation"},
    {0x001D, L"GPSDateStamp"}, {0x001E, L"GPSDifferential"}, {0x001F, L"GPSHPositioningError"},
};

std::wstring Utf16LeText(const uint8_t* bytes, size_t count)
{
    std::wstring text;
    text.reserve(count / 2);
    for (size_t i = 0; i + 1 < count; i += 2)
    {
        const uint32_t unit = bytes[i] | (static_cast<uint32_t>(bytes[i + 1]) << 8);
        if (sizeof(wchar_t) > 2 && unit >= 0xDC00 && unit <= 0xDFFF && !text.empty() &&
            static_cast<uint32_t>(text.back()) >= 0xD800 && static_cast<uint32_t>(text.back()) <= 0xDBFF)
            text.back() = static_cast<wchar_t>(0x10000 + ((static_cast<uint32_t>(text.back()) - 0xD800) << 10) + (unit - 0xDC00));
        else
            text.push_back(static_cast<wchar_t>(unit));
    }
    return text;
}

}

std::wstring ExifTagDisplayName(const std::wstring& group, uint16_t tag)
{
    const bool gps = group == L"GPS";
    const ExifTagName* begin = gps ? std::begin(GpsTagNames) : std::begin(ExifTagNames);
    const ExifTagName* end = gps ? std::end(GpsTagNames) : std::end(ExifTagNames);
    for (const ExifTagName* entry = begin; entry != end; ++entry)
    {
        if (entry->Tag == tag)
            return entry->Name;
    }
    wchar_t text[16] = {};
    swprintf_s(text, L"Tag 0x%04X", static_cast<unsigned int>(tag));
    return text;
}

std::wstring FormatRational(uint64_t packed, bool isSigned)
{
    const uint32_t numerator = static_cast<uint32_t>(packed & 0xFFFFFFFFull);
    const uint32_t denominator = static_cast<uint32_t>(packed >> 32);
    std::wstring text = isSigned ? std::to_wstring(static_cast<int32_t>(numerator)) : std::to_wstring(numerator);
    if (denominator != 1)
    {
        text += L"/";
        text += isSigned ? std::to_wstring(static_cast<int32_t>(denominator)) : std::to_wstring(denominator);
    }
    return text;
}

std::wstring FormatExifBytes(uint16_t tag, const uint8_t* bytes, size_t count)
{
    if (bytes == nullptr || count == 0)
        return std::wstring();

    if (tag >= 0x9C9B && tag <= 0x9C9F)
    {
        std::wstring text = Utf16LeText(bytes, count);
        TrimMetadataValue(text);
        return text;
    }
    if (tag == 0x9286 && count > 8)
    {
        if (memcmp(bytes, "UNICODE\0", 8) == 0)
        {
            std::wstring text = Utf16LeText(bytes + 8, count - 8);
            TrimMetadataValue(text);
            return text;
        }
        if (memcmp(bytes, "ASCII\0\0\0", 8) == 0)
        {
            std::wstring text;
            for (size_t i = 8; i < count && bytes[i] != 0; ++i)
                text.push_back(bytes[i] < 0x80 ? static_cast<wchar_t>(bytes[i]) : L'?');
            TrimMetadataValue(text);
            return text;
        }
    }
    bool printable = count <= 64;
    for (size_t i = 0; printable && i < count; ++i)
        printable = bytes[i] == 0 || (bytes[i] >= 0x20 && bytes[i] < 0x7F);
    if (printable)
    {
        std::wstring text;
        for (size_t i = 0; i < count && bytes[i] != 0; ++i)
            text.push_back(static_cast<wchar_t>(bytes[i]));
        if (!text.empty())
            return text;
    }
    return L"(" + std::to_wstring(count) + L" bytes)";
}

}
}
