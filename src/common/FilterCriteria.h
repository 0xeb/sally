// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The Advanced Options' criteria (Find, and the Copy/Move dialog's Advanced...): the attributes a
// file must have or lack, its size between a minimum and a maximum, its last write within a span
// back from now or between two dates - toolkit-neutral, with native's members, so native's
// CFilterCriteria (its registry Save and Load, its dialog) derives from it and the Qt frontend
// shares the same check, the same preparation and the same description.

#include "SalWinTypes.h"
#include "SalTimeConvert.h"
#include "IRegistry.h"
#ifdef _WIN32
#include <commctrl.h> // HIMAGELIST in the SDK interfaces
#endif
#include "../plugins/shared/spl_com.h" // CQuadWord

#include <array>
#include <functional>
#include <vector>
#include <type_traits>
#include <cstring>
#include <string>

enum CFilterCriteriaTimeModeEnum
{
    fctmIgnore, // ignore date and time
    fctmDuring, // modified within xxx seconds/minutes/hours/days/weeks/months/years (from now on)
    fctmFromTo  // modified from - to
};

// the order must match the 'sizeUnits' array
enum CFilterCriteriaSizeUnitsEnum
{
    fcsuBytes,
    fcsuKB,
    fcsuMB,
    fcsuGB,
    fcsuTB,
    fcsuPB,
    fcsuEB,
};

// the order must match the 'timeUnits' array
enum CFilterCriteriaTimeUnitsEnum
{
    fctuSeconds,
    fctuMinutes,
    fctuHours,
    fctuDays,
    fctuWeeks,
    fctuMonths,
    fctuYears
};

// 'in' units of 'units' in bytes
inline void SizeToBytes(CQuadWord* out, const CQuadWord* in, CFilterCriteriaSizeUnitsEnum units)
{
    unsigned __int64 factor = 1;
    for (int i = 0; i < static_cast<int>(units) && i < 6; i++)
        factor *= 1024;
    if (units < fcsuBytes || units > fcsuEB)
        return; // unknown units: 'out' untouched
    out->SetUI64(in->Value * factor);
}

// the largest number of 'units' that still fits in CQuadWord in bytes
inline void MaxSizeForUnits(CQuadWord* out, CFilterCriteriaSizeUnitsEnum units)
{
    if (units < fcsuBytes || units > fcsuEB)
        return;
    unsigned __int64 factor = 1;
    for (int i = 0; i < static_cast<int>(units); i++)
        factor *= 1024;
    out->SetUI64(static_cast<unsigned __int64>(0xffffffffffffffff) / factor);
}

// the largest number of 'units' searched back (300 years)
inline void MaxTimeForUnits(unsigned __int64* out, CFilterCriteriaTimeUnitsEnum units)
{
    switch (units)
    {
    case fctuSeconds: *out = static_cast<unsigned __int64>(300) * 365 * 24 * 60 * 60; break;
    case fctuMinutes: *out = static_cast<unsigned __int64>(300) * 365 * 24 * 60; break;
    case fctuHours: *out = static_cast<unsigned __int64>(300) * 365 * 24; break;
    case fctuDays: *out = static_cast<unsigned __int64>(300) * 365; break;
    case fctuWeeks: *out = static_cast<unsigned __int64>(300) * 52; break;
    case fctuMonths: *out = static_cast<unsigned __int64>(300) * 12; break;
    case fctuYears: *out = static_cast<unsigned __int64>(300); break;
    }
}

// The description's texts (IDS_FFA_*), from the caller's strings
struct SalFilterCriteriaTexts
{
    std::wstring options, attributes, size, date, time, none;
};

class SalFilterCriteria
{
public:
    // Attributes: individual bits correspond to the FILE_ATTRIBUTE_xxx constants
    DWORD AttributesMask;  // if the bit is zero, the checkbox is grayed out and the attribute does not matter
    DWORD AttributesValue; // if the corresponding bit in 'AttributesMask' equals 1, this bit indicates the attribute state

    // Size Min/Max
    int UseMinSize;
    CQuadWord MinSize;
    CFilterCriteriaSizeUnitsEnum MinSizeUnits;

    int UseMaxSize;
    CQuadWord MaxSize;
    CFilterCriteriaSizeUnitsEnum MaxSizeUnits;

    // Date & Time
    CFilterCriteriaTimeModeEnum TimeMode;

    //   during
    CQuadWord DuringTime;
    CFilterCriteriaTimeUnitsEnum DuringTimeUnits;

    //   from - to
    int UseFromDate;
    int UseFromTime;
    unsigned __int64 From; // local time

    int UseToDate;
    int UseToTime;
    unsigned __int64 To; // local time

protected:
    // precomputed in PrepareForTest
    BOOL UseMinTime;          // check MinTime
    unsigned __int64 MinTime; // local time
    BOOL UseMaxTime;          // check MaxTime
    unsigned __int64 MaxTime; // local time
    CQuadWord MinSizeBytes;   // 'MinSize' converted to bytes
    CQuadWord MaxSizeBytes;   // 'MaxSize' converted to bytes
    BOOL NeedPrepare;         // just a guard flag: if TRUE, PrepareForTest must be called before calling Test

public:
    SalFilterCriteria() { Reset(); }

    std::array<std::uint64_t, 17> PersistentValues() const
    {
        return {AttributesMask, AttributesValue, static_cast<std::uint64_t>(UseMinSize != 0), MinSize.Value,
                static_cast<std::uint64_t>(MinSizeUnits), static_cast<std::uint64_t>(UseMaxSize != 0), MaxSize.Value,
                static_cast<std::uint64_t>(MaxSizeUnits), static_cast<std::uint64_t>(TimeMode), DuringTime.Value,
                static_cast<std::uint64_t>(DuringTimeUnits), static_cast<std::uint64_t>(UseFromDate != 0),
                static_cast<std::uint64_t>(UseFromTime != 0),
                TimeMode == fctmFromTo && (UseFromDate || UseFromTime) ? From : 0,
                static_cast<std::uint64_t>(UseToDate != 0), static_cast<std::uint64_t>(UseToTime != 0),
                TimeMode == fctmFromTo && (UseToDate || UseToTime) ? To : 0};
    }

    // the initial values (the dialog's Reset): nothing asked; 'From' a day before 'To', now
    void Reset()
    {
        AttributesMask = 0; // 0 -> indeterminate checkbox state
        AttributesValue = 0;
        UseMinSize = FALSE;
        MinSize.Set(1, 0);
        MinSizeUnits = fcsuKB;
        UseMaxSize = FALSE;
        MaxSize.Set(1, 0);
        MaxSizeUnits = fcsuKB;
        TimeMode = fctmIgnore;
        DuringTime.Set(1, 0);
        DuringTimeUnits = fctuDays;
        UseFromDate = TRUE;
        UseFromTime = FALSE;
        UseToDate = TRUE;
        UseToTime = FALSE;
        SYSTEMTIME st;
        SalGetSystemTime(&st);
        SalSystemTimeToFileTime(&st, reinterpret_cast<FILETIME*>(&To));
        From = To - static_cast<unsigned __int64>(10000000) * 60 * 60 * 24; // one day back
        NeedPrepare = FALSE; // nothing to prepare for these
        UseMinTime = FALSE;
        UseMaxTime = FALSE;
    }

    // PrepareForTest at the local time 'now' (PrepareForTest: the current one): the sizes in bytes;
    // "modified during" the span back from now (days and longer from midnight; a month back on a
    // day the month lacks: its last), never later than now; "from - to" whole days unless the
    // times are on, the end the very end of its second
    void PrepareForTestAt(const SYSTEMTIME& now)
    {
        UseMinTime = FALSE;
        UseMaxTime = FALSE;
        if (UseMinSize)
            SizeToBytes(&MinSizeBytes, &MinSize, MinSizeUnits);
        if (UseMaxSize)
            SizeToBytes(&MaxSizeBytes, &MaxSize, MaxSizeUnits);
        if (TimeMode == fctmDuring)
        {
            SYSTEMTIME st = now;
            st.wDayOfWeek = 0; // redundant; not worked with
            SYSTEMTIME stCurrent = st;
            unsigned __int64 offset = 0;
            switch (DuringTimeUnits)
            {
            case fctuSeconds: offset = DuringTime.Value * static_cast<unsigned __int64>(10000000); break;
            case fctuMinutes: offset = DuringTime.Value * static_cast<unsigned __int64>(10000000) * 60; break;
            case fctuHours: offset = DuringTime.Value * static_cast<unsigned __int64>(10000000) * 60 * 60; break;
            case fctuDays:
            case fctuWeeks:
            {
                st.wHour = st.wMinute = st.wSecond = st.wMilliseconds = 0; // by the date only
                const unsigned __int64 days = DuringTimeUnits == fctuDays ? DuringTime.Value : DuringTime.Value * 7;
                offset = days * static_cast<unsigned __int64>(10000000) * 60 * 60 * 24;
                break;
            }
            case fctuMonths:
            case fctuYears:
            {
                st.wHour = st.wMinute = st.wSecond = st.wMilliseconds = 0; // by the date only
                if (DuringTimeUnits == fctuMonths)
                {
                    for (unsigned __int64 i = 0; i < DuringTime.Value; i++)
                    {
                        if (st.wMonth > 1)
                            st.wMonth--;
                        else
                        {
                            st.wMonth = 12; // January -> December, a year back
                            st.wYear--;
                        }
                    }
                }
                else
                    st.wYear = st.wYear - static_cast<WORD>(DuringTime.Value);
                if (st.wMonth >= 1 && st.wMonth <= 12) // a day the month lacks: its last
                {
                    static const WORD daysPerMonth[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
                    int maxDay = daysPerMonth[st.wMonth - 1];
                    if (LeapYear(st.wYear) && st.wMonth == 2)
                        maxDay++;
                    if (st.wDay > maxDay)
                        st.wDay = static_cast<WORD>(maxDay);
                }
                break;
            }
            }
            if (SalSystemTimeToFileTime(&st, reinterpret_cast<FILETIME*>(&MinTime)))
            {
                MinTime -= offset;
                UseMinTime = TRUE;
            }
            if (SalSystemTimeToFileTime(&stCurrent, reinterpret_cast<FILETIME*>(&MaxTime)))
                UseMaxTime = TRUE; // since 2.52b1 no future files in "Modified during"
        }
        if (TimeMode == fctmFromTo)
        {
            if (UseFromDate)
            {
                SYSTEMTIME st;
                if (SalFileTimeToSystemTime(reinterpret_cast<FILETIME*>(&From), &st))
                {
                    st.wMilliseconds = 0; // the control returns suspicious values
                    if (!UseFromTime)
                        st.wHour = st.wMinute = st.wSecond = 0;
                    if (SalSystemTimeToFileTime(&st, reinterpret_cast<FILETIME*>(&MinTime)))
                        UseMinTime = TRUE;
                }
            }
            if (UseToDate)
            {
                SYSTEMTIME st;
                if (SalFileTimeToSystemTime(reinterpret_cast<FILETIME*>(&To), &st))
                {
                    st.wMilliseconds = 0;
                    if (!UseToTime)
                    {
                        st.wHour = 23;
                        st.wMinute = 59;
                        st.wSecond = 59;
                    }
                    if (SalSystemTimeToFileTime(&st, reinterpret_cast<FILETIME*>(&MaxTime)))
                    {
                        MaxTime += 9999999; // the very end of the interval at FILETIME's resolution
                        UseMaxTime = TRUE;
                    }
                }
            }
        }
        NeedPrepare = FALSE;
    }

    void PrepareForTest()
    {
        SYSTEMTIME now;
        SalGetLocalTime(&now);
        PrepareForTestAt(now);
    }

    // TRUE when a file (or a folder) with these properties passes; 'modified' is UTC, compared in
    // local time; a size criterion leaves folders out
    // CFilterCriteria::Save: only the values that differ from the defaults (the key cleared before);
    // From and To only for "modified from - to" with their date or time used (an unused one would
    // only bring back the moment it was saved)
    void SaveTo(IRegistry& registry, HKEY key) const
    {
        const SalFilterCriteria def;
        auto dword = [&](const wchar_t* name, DWORD value) { registry.SetDWord(key, name, value); };
        if (AttributesMask != def.AttributesMask)
            dword(L"Attributes Mask", AttributesMask);
        if (AttributesValue != def.AttributesValue)
            dword(L"Attributes Value", AttributesValue);
        if (UseMinSize != def.UseMinSize)
            dword(L"UseMinSize", static_cast<DWORD>(UseMinSize));
        if (MinSize != def.MinSize)
        {
            dword(L"MinSizeLo", MinSize.LoDWord);
            dword(L"MinSizeHi", MinSize.HiDWord);
        }
        if (MinSizeUnits != def.MinSizeUnits)
            dword(L"MinSizeUnits", static_cast<DWORD>(MinSizeUnits));
        if (UseMaxSize != def.UseMaxSize)
            dword(L"UseMaxSize", static_cast<DWORD>(UseMaxSize));
        if (MaxSize != def.MaxSize)
        {
            dword(L"MaxSizeLo", MaxSize.LoDWord);
            dword(L"MaxSizeHi", MaxSize.HiDWord);
        }
        if (MaxSizeUnits != def.MaxSizeUnits)
            dword(L"MaxSizeUnits", static_cast<DWORD>(MaxSizeUnits));
        if (TimeMode != def.TimeMode)
            dword(L"TimeMode", static_cast<DWORD>(TimeMode));
        if (DuringTime != def.DuringTime)
        {
            dword(L"DuringTimeLo", DuringTime.LoDWord);
            dword(L"DuringTimeHi", DuringTime.HiDWord);
        }
        if (DuringTimeUnits != def.DuringTimeUnits)
            dword(L"DuringUnits", static_cast<DWORD>(DuringTimeUnits));
        if (UseFromDate != def.UseFromDate)
            dword(L"UseFromDate", static_cast<DWORD>(UseFromDate));
        if (UseFromTime != def.UseFromTime)
            dword(L"UseFromTime", static_cast<DWORD>(UseFromTime));
        if (From != def.From && TimeMode == fctmFromTo && (UseFromDate || UseFromTime))
        {
            dword(L"FromLo", static_cast<DWORD>(From & 0xffffffffu));
            dword(L"FromHi", static_cast<DWORD>(From >> 32));
        }
        if (UseToDate != def.UseToDate)
            dword(L"UseToDate", static_cast<DWORD>(UseToDate));
        if (UseToTime != def.UseToTime)
            dword(L"UseToTime", static_cast<DWORD>(UseToTime));
        if (To != def.To && TimeMode == fctmFromTo && (UseToDate || UseToTime))
        {
            dword(L"ToLo", static_cast<DWORD>(To & 0xffffffffu));
            dword(L"ToHi", static_cast<DWORD>(To >> 32));
        }
    }

    // Configuration versions through 13 used separate attribute, size and time operators.
    RegistryResult LoadLegacy(IRegistry& registry, HKEY hKey)
    {
        auto status = RegistryResult::Ok();
        const auto read = [&](const wchar_t* name, auto& field)
        {
            DWORD value = 0;
            const auto result = registry.GetDWord(hKey, name, value);
            if (result.success)
                field = static_cast<std::remove_reference_t<decltype(field)>>(value);
            else if (status.success && !result.notFound())
                status = result;
        };
        // attributes
        int archive = 2;
        int readOnly = 2;
        int hidden = 2;
        int system = 2;
        int compressed = 2;
        int directory = 2;

        read(L"Archive", archive);
        read(L"ReadOnly", readOnly);
        read(L"Hidden", hidden);
        read(L"System", system);
        read(L"Compressed", compressed);
        read(L"Directory", directory);

        AttributesMask = 0;
        AttributesValue = 0;

        if (archive != 2)
        {
            AttributesMask |= FILE_ATTRIBUTE_ARCHIVE;
            if (archive == 1)
                AttributesValue |= FILE_ATTRIBUTE_ARCHIVE;
        }

        if (readOnly != 2)
        {
            AttributesMask |= FILE_ATTRIBUTE_READONLY;
            if (readOnly == 1)
                AttributesValue |= FILE_ATTRIBUTE_READONLY;
        }

        if (hidden != 2)
        {
            AttributesMask |= FILE_ATTRIBUTE_HIDDEN;
            if (hidden == 1)
                AttributesValue |= FILE_ATTRIBUTE_HIDDEN;
        }

        if (system != 2)
        {
            AttributesMask |= FILE_ATTRIBUTE_SYSTEM;
            if (system == 1)
                AttributesValue |= FILE_ATTRIBUTE_SYSTEM;
        }

        if (compressed != 2)
        {
            AttributesMask |= FILE_ATTRIBUTE_COMPRESSED;
            if (compressed == 1)
                AttributesValue |= FILE_ATTRIBUTE_COMPRESSED;
        }

        if (directory != 2)
        {
            AttributesMask |= FILE_ATTRIBUTE_DIRECTORY;
            if (directory == 1)
                AttributesValue |= FILE_ATTRIBUTE_DIRECTORY;
        }

        // size
        UseMinSize = FALSE;
        UseMaxSize = FALSE;

        int sizeAction = 0;
        CQuadWord size = CQuadWord(0, 0);
        read(L"SizeAction", sizeAction);
        read(L"SizeLo", size.LoDWord);
        read(L"SizeHi", size.HiDWord);

        switch (sizeAction) // size:
        {
        case 1: // greater than
        {
            UseMinSize = TRUE;
            MinSize.SetUI64(size.Value + (unsigned __int64)1);
            MinSizeUnits = fcsuBytes;
            break;
        }

        case 2: // greater or equal to
        {
            UseMinSize = TRUE;
            MinSize = size;
            MinSizeUnits = fcsuBytes;
            break;
        }

        case 3: // equal to
        {
            UseMinSize = TRUE;
            MinSize = size;
            MinSizeUnits = fcsuBytes;
            UseMaxSize = TRUE;
            MaxSize = size;
            MaxSizeUnits = fcsuBytes;
            break;
        }

        case 4: // smaller or equal to
        {
            UseMaxSize = TRUE;
            MaxSize = size;
            MaxSizeUnits = fcsuBytes;
            break;
        }

        case 5: // smaller than
        {
            UseMaxSize = TRUE;
            if (size.Value > (unsigned __int64)0)
                MaxSize.SetUI64(size.Value - (unsigned __int64)1);
            MaxSizeUnits = fcsuBytes;
            break;
        }
        }

        // date/time
        UseFromDate = FALSE;
        UseToDate = FALSE;
        int dateAction = 0;
        int day = 1;
        int month = 1;
        int year = 1601;
        int timeAction = 0;
        int hour = 0;
        int minute = 0;
        int second = 0;
        read(L"DateAction", dateAction);
        read(L"Day", day);
        read(L"Month", month);
        read(L"Year", year);
        read(L"TimeAction", timeAction);
        read(L"Hour", hour);
        read(L"Minute", minute);
        read(L"Second", second);

        SYSTEMTIME st{};
        st.wYear = static_cast<WORD>(year);
        st.wMonth = static_cast<WORD>(month);
        st.wDay = static_cast<WORD>(day);
        st.wHour = static_cast<WORD>(hour);
        st.wMinute = static_cast<WORD>(minute);
        st.wSecond = static_cast<WORD>(second);

        switch (dateAction)
        {
        case 1: // older than
        case 2: // older or equal to
        {
            if (timeAction == 0)
            {
                st.wHour = 0;
                st.wMinute = 0;
                st.wSecond = 0;
            }
            if (SalSystemTimeToFileTime(&st, (FILETIME*)&To))
            {
                UseToDate = TRUE;
                if (timeAction == 1)
                    UseToTime = TRUE;
                if (dateAction == 1) // older than
                {
                    if (timeAction == 1)
                        To -= (unsigned __int64)10000000; // second
                    else
                        To -= (unsigned __int64)10000000 * 60 * 60 * 24; // day
                }
            }
            break;
        }

        case 3: // equal to
        {
            if (timeAction == 0)
            {
                st.wHour = 0;
                st.wMinute = 0;
                st.wSecond = 0;
            }
            if (SalSystemTimeToFileTime(&st, (FILETIME*)&From))
            {
                To = From;
                UseFromDate = TRUE;
                UseToDate = TRUE;

                if (timeAction == 1)
                {
                    UseFromTime = TRUE;
                    UseToTime = TRUE;
                }
            }
            break;
        }

        case 4: // newer or equal to
        case 5: // newer than
        {
            if (timeAction == 0)
            {
                st.wHour = 0;
                st.wMinute = 0;
                st.wSecond = 0;
            }
            if (SalSystemTimeToFileTime(&st, (FILETIME*)&From))
            {
                UseFromDate = TRUE;
                if (timeAction == 1)
                    UseFromTime = TRUE;
                if (dateAction == 5) // newer than
                {
                    if (timeAction == 1)
                        From += (unsigned __int64)10000000; // second
                    else
                        From += (unsigned __int64)10000000 * 60 * 60 * 24; // day
                }
            }
            break;
        }
        }

        if (UseFromDate || UseToDate)
            TimeMode = fctmFromTo;

        NeedPrepare = TRUE;
        return status;
    }

    // CFilterCriteria::Load: each value present taken (GetValueW: a DWORD of that type, no larger)
    RegistryResult LoadFrom(IRegistry& registry, HKEY key)
    {
        auto status = RegistryResult::Ok();
        auto read = [&](const wchar_t* name, DWORD& value) {
            RegValueType type = RegValueType::None;
            std::vector<uint8_t> data;
            const auto result = registry.GetValue(key, name, type, data);
            if (!result.success && !result.notFound() && status.success)
                status = result;
            if (!result.success || type != RegValueType::DWord || data.size() > sizeof(DWORD))
                return false;
            DWORD read = value;
            if (!data.empty())
                memcpy(&read, data.data(), data.size());
            value = read;
            return true;
        };
        auto number = [&](const wchar_t* name, auto& member) {
            DWORD value = static_cast<DWORD>(member);
            if (read(name, value))
                member = static_cast<std::remove_reference_t<decltype(member)>>(value);
        };
        auto half = [&](const wchar_t* name, unsigned __int64& member, bool high) {
            DWORD value = static_cast<DWORD>(high ? member >> 32 : member & 0xffffffffu);
            if (read(name, value))
                member = high ? (member & 0xffffffffu) | (static_cast<unsigned __int64>(value) << 32)
                              : (member & ~static_cast<unsigned __int64>(0xffffffffu)) | value;
        };
        read(L"Attributes Mask", AttributesMask);
        read(L"Attributes Value", AttributesValue);
        number(L"UseMinSize", UseMinSize);
        read(L"MinSizeLo", MinSize.LoDWord);
        read(L"MinSizeHi", MinSize.HiDWord);
        number(L"MinSizeUnits", MinSizeUnits);
        number(L"UseMaxSize", UseMaxSize);
        read(L"MaxSizeLo", MaxSize.LoDWord);
        read(L"MaxSizeHi", MaxSize.HiDWord);
        number(L"MaxSizeUnits", MaxSizeUnits);
        number(L"TimeMode", TimeMode);
        read(L"DuringTimeLo", DuringTime.LoDWord);
        read(L"DuringTimeHi", DuringTime.HiDWord);
        number(L"DuringUnits", DuringTimeUnits);
        number(L"UseFromDate", UseFromDate);
        number(L"UseFromTime", UseFromTime);
        half(L"FromLo", From, false);
        half(L"FromHi", From, true);
        number(L"UseToDate", UseToDate);
        number(L"UseToTime", UseToTime);
        half(L"ToLo", To, false);
        half(L"ToHi", To, true);
        NeedPrepare = TRUE;
        return status;
    }

    BOOL Test(DWORD attributes, const CQuadWord* size, const FILETIME* modified) const
    {
        BOOL ok = (attributes & AttributesMask) == (AttributesValue & AttributesMask);
        if (ok && (UseMinSize || UseMaxSize))
        {
            if ((attributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
                ok = FALSE;
            else
            {
                if (UseMinSize)
                    ok = *size >= MinSizeBytes;
                if (ok && UseMaxSize)
                    ok = *size <= MaxSizeBytes;
            }
        }
        if (ok && TimeMode != fctmIgnore)
        {
            unsigned __int64 time;
            if (!SalFileTimeToLocalFileTime(modified, reinterpret_cast<FILETIME*>(&time)))
                time = 0; // deterministic on an error
            if (UseMinTime)
                ok = time >= MinTime;
            if (ok && UseMaxTime)
                ok = time <= MaxTime;
        }
        return ok;
    }

    // GetAdvancedDescription: "Options: Attributes: +A-H, Size, Date, Time" of what is set (after
    // preparing); 'dirty' when anything differs from the defaults ("None" then not)
    std::wstring Description(const SalFilterCriteriaTexts& texts, BOOL& dirty)
    {
        int count = 1;
        PrepareForTest();
        std::wstring description = texts.options;
        if (AttributesMask != 0)
        {
            description += texts.attributes;
            description += L": ";
            const struct
            {
                DWORD attribute;
                const wchar_t *on, *off;
            } letters[] = {{FILE_ATTRIBUTE_ARCHIVE, L"+A", L"-A"},    {FILE_ATTRIBUTE_READONLY, L"+R", L"-R"},
                           {FILE_ATTRIBUTE_HIDDEN, L"+H", L"-H"},     {FILE_ATTRIBUTE_SYSTEM, L"+S", L"-S"},
                           {FILE_ATTRIBUTE_COMPRESSED, L"+C", L"-C"}, {FILE_ATTRIBUTE_ENCRYPTED, L"+E", L"-E"},
                           {FILE_ATTRIBUTE_DIRECTORY, L"+D", L"-D"}};
            for (const auto& l : letters)
                if (AttributesMask & l.attribute)
                    description += AttributesValue & l.attribute ? l.on : l.off;
            count++;
        }
        if (UseMinSize || UseMaxSize)
        {
            if (count > 1)
                description += L", ";
            description += texts.size;
            count++;
        }
        if (TimeMode != fctmIgnore)
        {
            if (count > 1)
                description += L", ";
            description += TimeMode == fctmFromTo || DuringTimeUnits >= fctuDays ? texts.date : texts.time;
            count++;
        }
        if (TimeMode == fctmFromTo && (UseFromTime || UseToTime))
        {
            if (count > 1)
                description += L", ";
            description += texts.time;
            count++;
        }
        if (count == 1)
            description = texts.none;
        dirty = count > 1;
        return description;
    }

    // after PrepareForTest: the dialog's checks (a span reaching an existing date, from before to)
    bool PreparedMinTime() const { return UseMinTime != FALSE; }
    unsigned __int64 PreparedMinTimeValue() const { return MinTime; }
    unsigned __int64 PreparedMaxTimeValue() const { return MaxTime; }

    static bool LeapYear(int year) { return !(year % 400) || ((year % 100) && !(year % 4)); }
};
