// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

inline bool NameDisplayIsControl(wchar_t c)
{
    return (c >= 0x0001 && c <= 0x001F) || c == 0x007F;
}

inline bool NameIsEscapedByte(const std::wstring& text, size_t i)
{
    const unsigned c = static_cast<unsigned>(text[i]);
    if (c < 0xDC80 || c > 0xDCFF)
        return false;
    return i == 0 || static_cast<unsigned>(text[i - 1]) < 0xD800 || static_cast<unsigned>(text[i - 1]) > 0xDBFF;
}

inline wchar_t NameControlPicture(wchar_t c)
{
    return c == 0x007F ? static_cast<wchar_t>(0x2421) : static_cast<wchar_t>(0x2400 + c);
}

inline std::wstring NameControlPictures()
{
    std::wstring all;
    for (wchar_t c = 0x0001; c <= 0x001F; c++)
        all += NameControlPicture(c);
    all += NameControlPicture(0x007F);
    return all;
}

inline std::wstring NameDisplayText(std::wstring text, bool pictures = false)
{
    for (size_t i = 0; i < text.size(); i++)
        if (NameDisplayIsControl(text[i]))
            text[i] = pictures ? NameControlPicture(text[i]) : L'?';
        else if (NameIsEscapedByte(text, i))
            text[i] = L'?';
    return text;
}

inline std::wstring NameEscapedBytesReplaced(std::wstring text, wchar_t with = 0xFFFD)
{
    for (size_t i = 0; i < text.size(); i++)
        if (NameIsEscapedByte(text, i))
            text[i] = with;
    return text;
}

inline bool NameHasEscapedBytes(const std::wstring& text)
{
    for (size_t i = 0; i < text.size(); i++)
        if (NameIsEscapedByte(text, i))
            return true;
    return false;
}

template <typename Encode>
bool NameEscapedBytesToUtf8(const std::wstring& text, std::string& bytes, Encode encode)
{
    std::string out;
    size_t run = 0;
    for (size_t i = 0; i <= text.size(); i++)
    {
        if (i < text.size() && !NameIsEscapedByte(text, i))
            continue;
        if (i > run)
        {
            std::string piece;
            if (!encode(text.substr(run, i - run), piece))
                return false;
            out += piece;
        }
        if (i < text.size())
            out += static_cast<char>(static_cast<unsigned>(text[i]) - 0xDC00);
        run = i + 1;
    }
    bytes.swap(out);
    return true;
}
