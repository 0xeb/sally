// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/ui/IconPixels.h"

#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace sally::qt
{
struct QtIconOverlayHandler
{
    std::wstring name;
    std::wstring description;
};

struct QtProviderMark
{
    SalIconPixels images[3];
};
inline std::deque<QtProviderMark>& QtProviderMarks()
{
    static std::deque<QtProviderMark> marks;
    return marks;
}
inline std::uint32_t QtAddProviderMark(QtProviderMark mark)
{
    QtProviderMarks().push_back(std::move(mark));
    return static_cast<std::uint32_t>(QtProviderMarks().size());
}
inline const SalIconPixels* QtProviderMarkImage(std::uint32_t mark, int size)
{
    if (mark == 0 || mark > QtProviderMarks().size())
        return nullptr;
    for (const SalIconPixels& image : QtProviderMarks()[mark - 1].images)
        if (image.IsValid() && image.size == size)
            return &image;
    return nullptr;
}

#ifdef _WIN32
void QtInitIconOverlays(bool enabled, const std::wstring& disabled);
const std::vector<QtIconOverlayHandler>& QtIconOverlayHandlers();
bool QtHasIconOverlays();
const SalIconPixels* QtIconOverlayImage(int handler, int size);

class QtIconOverlayReader
{
public:
    QtIconOverlayReader();
    ~QtIconOverlayReader();
    QtIconOverlayReader(const QtIconOverlayReader&) = delete;
    QtIconOverlayReader& operator=(const QtIconOverlayReader&) = delete;
    int Overlay(const std::wstring& path, unsigned long attributes, bool ownMark);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
#else
inline void QtInitIconOverlays(bool, const std::wstring&) {}
inline const std::vector<QtIconOverlayHandler>& QtIconOverlayHandlers()
{
    static const std::vector<QtIconOverlayHandler> none;
    return none;
}
inline bool QtHasIconOverlays() { return false; }
inline const SalIconPixels* QtIconOverlayImage(int, int) { return nullptr; }
class QtIconOverlayReader
{
public:
    int Overlay(const std::wstring&, unsigned long, bool) { return -1; }
};
#endif
}
