// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <initializer_list>
#include <utility>

namespace pictview
{
enum class ClipboardImageFormat { DibV5, Dib, Bitmap };

// Format availability can include delayed or Windows-synthesized data that
// cannot actually be retrieved. The caller keeps the clipboard open throughout.
template<class Available, class Decode>
auto ReadClipboardImageFormats(Available available, Decode decode)
{
    using Result = decltype(decode(ClipboardImageFormat::DibV5));
    Result firstFailure{};
    bool attempted = false;
    for (const auto format : {ClipboardImageFormat::DibV5, ClipboardImageFormat::Dib, ClipboardImageFormat::Bitmap})
        if (available(format))
        {
            auto result = decode(format);
            if (result.Success)
                return result;
            if (!attempted)
                firstFailure = std::move(result);
            attempted = true;
        }
    return firstFailure;
}
}
