// SPDX-FileCopyrightText: 1999-2000 Juergen Schmied
// SPDX-FileCopyrightText: 2001-2002 Jon Griffiths
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: LGPL-2.1-or-later

#pragma once

#include <algorithm>
#include <string>

template <class Measure>
std::wstring CompactPathText(const std::wstring& path, int width, const Measure& measure)
{
    width = (std::max)(0, width);
    if (path.empty() || measure(path) <= width)
        return path;
    size_t file = 0;
    for (size_t i = 0; i + 1 < path.size(); ++i)
        if ((path[i] == L'\\' || path[i] == L'/' || path[i] == L':') &&
            path[i + 1] != L'\\' && path[i + 1] != L'/')
            file = i + 1;
    if (file)
        --file;
    const std::wstring dots = L"...";
    const int dotsWidth = measure(dots);
    if (file)
    {
        const std::wstring suffix = path.substr(file);
        const int suffixWidth = measure(suffix);
        size_t prefix = file;
        bool ellipses = false;
        while (prefix)
        {
            if (measure(path.substr(0, prefix)) + suffixWidth + (ellipses ? dotsWidth : 0) <= width)
                return path.substr(0, prefix) + (ellipses ? dots : L"") + suffix;
            const size_t remove = ellipses ? 1 : 3;
            prefix = prefix > remove ? prefix - remove : 0;
            ellipses = true;
        }
        return dots + suffix;
    }
    size_t prefix = path.size();
    do
    {
        --prefix;
    } while (prefix && measure(path.substr(0, prefix)) + dotsWidth > width);
    if (prefix)
        return path.substr(0, prefix) + dots;
    std::wstring result;
    const int dotWidth = dotsWidth / 3;
    for (int written = 0; result.size() < 3 && written + dotWidth < width; written += dotWidth)
        result += L'.';
    return result;
}
