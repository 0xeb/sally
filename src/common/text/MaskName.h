// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// A name through a rename mask (masks.cpp's MaskName), toolkit-neutral: "*.bak" keeps the name and
// replaces the extension, "*." drops it, "?" copies one character, a plain text is itself; the
// result trimmed of trailing dots. Native's MaskName and the Qt panes' rename use the same.

#include <cwchar>
#include <limits>
#include <stdexcept>
#include <string>

// MaskName: the masked 'name' into 'buffer' (at most 'bufSize' characters with the terminator)
inline wchar_t* MaskNameInto(wchar_t* buffer, int bufSize, const wchar_t* name, const wchar_t* mask)
{
    if (buffer == nullptr || bufSize <= 0 || name == nullptr)
        return nullptr;
    if (mask == nullptr)
    {
        int i = 0; // SalStrCopyN: as much as fits, terminated
        for (; i < bufSize - 1 && name[i] != 0; i++)
            buffer[i] = name[i];
        buffer[i] = 0;
        return buffer;
    }

    // the first dot in the mask separates two operational parts: the first for the name,
    // the second for the extension (example: "a.b.c.d" + "*.*.old": "a.b.c" + "*" = "a.b.c";
    // "d" + "*.old" = "d.old" -> the result is the combination "a.b.c.d.old")

    int ignPoints = 0; // how many dots the name contains (this section corresponds to the text of the mask from the start to the first dot); the rest matches the extension (after the fisrt dot)
    const wchar_t* n = name;
    while (*n != 0)
        if (*n++ == '.')
            ignPoints++;
    const wchar_t* s = mask;
    while (*s != 0)
        if (*s++ == '.')
        {
            ignPoints--;
            break;
        } // in the mask, only one dot is meaningful (name.ext); the part after the second dot will be expanded at the end of the name
    //  while (*s != 0) if (*s++ == '.') {ignPoints--;}  // in this variant, sections in the name and mask between dots are matched from the end ("a.b.c.d" + "*.*.old": "a.b" + "*"; "c" + "*"; "d" + "old" -> "a.b.c.old")
    if (ignPoints < 0)
        ignPoints = 0;
    //  if (ignPoints == 0 && *name == '.') ignPoints++;   // dot at the start of the name should be ignored (not an extension); fix: ".cvspass" is an extension in Windows...

    n = name;
    wchar_t* d = buffer;
    wchar_t* endBuf = buffer + bufSize - 1;
    s = mask;
    while (*s != 0 && d < endBuf)
    {
        switch (*s)
        {
        case '*': // copy the rest of the name section (up to the "ignPoints+1"-th dot)
        {
            while (*n != 0)
            {
                if (*n == '.')
                {
                    if (ignPoints > 0)
                        ignPoints--; // this dot is part of the section, continue
                    else
                        break;
                }
                *d++ = *n++;
                if (d >= endBuf)
                    break;
            }
            break;
        }

        case '?': // copy one character unless it is the end of the name section (up to the "ignPoints+1"-th dot)
        {
            if (*n != 0)
            {
                if (*n == '.')
                {
                    if (ignPoints > 0)
                    {
                        ignPoints--; // this dot is part of the section, continue
                        *d++ = *n++;
                    }
                }
                else
                    *d++ = *n++;
            }
            break;
        }

        case '.': // end of the current name section (jump to the next section in the name)
        {
            *d++ = '.';
            while (*n != 0)
            {
                if (*n == '.')
                {
                    if (ignPoints > 0)
                        ignPoints--; // this dot is part of the section, continue
                    else
                        break;
                }
                n++;
            }
            if (*n == '.')
                n++;
            break;
        }

        default:
        {
            *d++ = *s; // regular character - just copy it
            if (*n != 0)
            {
                if (*n != '.')
                    n++; // if it isn't a '.', skip one character from the name
                else
                {
                    if (ignPoints > 0)
                    {
                        ignPoints--;
                        n++; // if the dot is part of the section, skip it as well
                    }
                }
            }
            break;
        }
        }
        s++;
    }
    while (--d >= buffer && *d == '.')
        ; // the result must be trimmed of trailing '.'
    *++d = 0;
    return buffer;
}

// MaskNameOwnedW: the same into an owned string (room for the name's and the mask's characters)
inline std::wstring MaskNameOwned(const wchar_t* name, const wchar_t* mask)
{
    if (name == nullptr)
        return {};
    if (mask == nullptr)
        return name;
    const size_t nameLength = wcslen(name);
    const size_t maskLength = wcslen(mask);
    const size_t maxCapacity = static_cast<size_t>((std::numeric_limits<int>::max)());
    if (nameLength >= maxCapacity || maskLength >= maxCapacity - nameLength)
        throw std::length_error("masked name exceeds the supported string size");
    std::wstring result(nameLength + maskLength + 1, L'\0');
    MaskNameInto(result.data(), static_cast<int>(result.size()), name, mask);
    result.resize(wcslen(result.c_str()));
    return result;
}
