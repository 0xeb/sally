// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QByteArray>
#include <QImage>
#include <QString>

#include <cstdint>
#include <functional>
#include <memory>

class QPrinter;
class QWidget;

namespace sally::qt
{
enum class DesktopArea
{
    Screen,
    Application,
    Window,
    Client,
    AllScreens,
};

enum class WallpaperStyle
{
    Center,
    Tile,
    Stretch,
};

QString PrintPreviewFile();

struct PluginDesktop
{
    std::function<bool(QWidget* owner, DesktopArea area, bool cursor, QImage& picture)> capture;
    std::function<bool(int id, std::uint32_t modifiers, std::uint32_t key, std::function<void()> pressed)> takeKey;
    std::function<void(int id)> releaseKey;
    std::function<QByteArray()> wallpaper;
    std::function<bool(const QByteArray& state)> restoreWallpaper;
    std::function<bool(const QString& file, WallpaperStyle style)> setWallpaper;
    std::function<bool()> clearWallpaper;
    std::function<bool(WallpaperStyle)> hasStyle;
    std::function<QString()> pictureFolder;
    std::function<std::unique_ptr<QPrinter>()> defaultPrinter;
    std::function<bool(QWidget* owner, QPrinter& printer)> choosePrinter;
};

PluginDesktop& Desktop();
void FillDesktop(PluginDesktop& desktop);
}
