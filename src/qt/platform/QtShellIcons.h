// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/ui/IconPixels.h"
#include "common/ui/MainFramePalette.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace sally::qt
{
int QtFileIconCount(const std::wstring& path);
bool QtFileOwnIcon(const std::wstring& path, int index, int size, SalIconPixels& icon);
bool QtShellFolderIcon(SalIconPixels& icon, int size = 16);
#ifdef _WIN32
bool QtReadPluginIcon(std::uintptr_t handle, int size, SalIconPixels& icon);
#endif

bool QtDrawStockIconCell(const unsigned char* ico, size_t length, int size, SalRgb face, SalRgb transparent,
                         std::vector<SalRgb>& cell);

bool QtDrawAlphaListIcon(const SalIconPixels& icon, bool viaIconList, std::vector<SalRgb>& cell);

struct QtIcoData
{
    const unsigned char* data = nullptr;
    size_t length = 0;
};
bool QtImageListDraw(const std::vector<QtIcoData>& icons, int size, SalRgb background, std::vector<SalRgb>& out);

bool QtLoadIcon(const unsigned char* ico, size_t length, int size, SalIconPixels& icon);

bool QtShellFileIcon(const std::wstring& path, SalIconPixels& icon);

enum class QtPaneIconSource
{
    None,
    Own,
    Type,
};
QtPaneIconSource QtPaneIconSourceOf(const std::wstring& name, bool directory, std::wstring& typeKey);
bool QtPaneTypeIcon(const std::wstring& typeKey, int size, SalIconPixels& icon);
bool QtPaneIconFallback(const std::wstring& name, int size, SalIconPixels& icon);
bool QtReadPaneIcon(const std::wstring& directory, const std::wstring& name, bool directoryItem, QtPaneIconSource source,
                    const std::wstring& typeKey, int size, SalIconPixels& icon);
void QtDropPaneIcons();
int QtAssociationsSettleMs();

bool QtDrawIcon(const SalIconPixels& icon, std::vector<SalRgb>& cell);

bool QtDrawThemedComboButton(int width, int height, std::vector<SalRgb>& cell);

bool QtMenuArrowGlyph(int size, std::vector<unsigned char>& ink);

class QtMenuEndingWatch
{
public:
    virtual ~QtMenuEndingWatch() = default;
};
std::unique_ptr<QtMenuEndingWatch> QtWatchMenuEndingMessages(
    std::function<void(const char* message, unsigned long long wParam)> seen);

std::wstring QtPaneFolderTypeName();
std::wstring QtPaneFileTypeName(const std::wstring& extension);
}
