// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtPanelIcons.h"

#include "../platform/QtShellIcons.h"

#include <QByteArray>
#include <QFile>
#include <QImage>
#include <QString>

#include <vector>

namespace sally::qt
{
namespace
{
QByteArray ReadWholeFile(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool ReadIco(const QByteArray& file, int size, SalIconPixels& icon)
{
    return ReadIcoFrame(reinterpret_cast<const unsigned char*>(file.constData()), static_cast<size_t>(file.size()),
                        size, icon);
}

bool ReadIco16(const QByteArray& file, SalIconPixels& icon)
{
    return ReadIco(file, 16, icon);
}
}

void LoadQtPanelIcons(const std::string& folderIconFile, QtPanelColors& colors)
{
    SalIconPixels& folder = colors.folderIcon;
    if (!QtShellFolderIcon(folder) && !(!folderIconFile.empty() &&
                                        ReadIco16(ReadWholeFile(QString::fromStdString(folderIconFile)), folder)))
        ReadIco16(ReadWholeFile(":/sally/stock/folder"), folder);

    SalIconPixels& folder32 = colors.folderIcon32;
    if (!QtShellFolderIcon(folder32, 32) &&
        !(!folderIconFile.empty() && ReadIco(ReadWholeFile(QString::fromStdString(folderIconFile)), 32, folder32)))
        ReadIco(ReadWholeFile(":/sally/stock/folder"), 32, folder32);
    SalIconPixels& folder48 = colors.folderIcon48;
    if (!QtShellFolderIcon(folder48, 48) &&
        !(!folderIconFile.empty() && ReadIco(ReadWholeFile(QString::fromStdString(folderIconFile)), 48, folder48)))
        ReadIco(ReadWholeFile(":/sally/stock/folder"), 48, folder48);
    ReadIco16(ReadWholeFile(":/sally/updir"), colors.upDirIcon);
    ReadIco(ReadWholeFile(":/sally/updir"), 32, colors.upDirIcon32);
    ReadIco(ReadWholeFile(":/sally/updir"), 48, colors.upDirIcon48);
    ReadIco16(ReadWholeFile(":/sally/stock/file"), colors.fileIcon);
    ReadIco(ReadWholeFile(":/sally/stock/file"), 32, colors.fileIcon32);
    ReadIco(ReadWholeFile(":/sally/stock/file"), 48, colors.fileIcon48);

    ReadIco16(ReadWholeFile(":/sally/stock/overlay-shortcut"), colors.shortcutOverlay);
    ReadIco16(ReadWholeFile(":/sally/stock/overlay-shared"), colors.sharedOverlay);
    ReadIco16(ReadWholeFile(":/sally/stock/overlay-slow-file"), colors.offlineOverlay);
    ReadIco(ReadWholeFile(":/sally/stock/overlay-shortcut"), 32, colors.shortcutOverlay32);
    ReadIco(ReadWholeFile(":/sally/stock/overlay-shared"), 32, colors.sharedOverlay32);
    ReadIco(ReadWholeFile(":/sally/stock/overlay-slow-file"), 32, colors.offlineOverlay32);
    ReadIco(ReadWholeFile(":/sally/stock/overlay-shortcut"), 48, colors.shortcutOverlay48);
    ReadIco(ReadWholeFile(":/sally/stock/overlay-shared"), 48, colors.sharedOverlay48);
    ReadIco(ReadWholeFile(":/sally/stock/overlay-slow-file"), 48, colors.offlineOverlay48);

    colors.directoryLine.driveIcon = QtPanelDriveIcon(colors.directoryLine.face, {StockIcon::DriveSystem, StockIcon::DriveSystem});
}

QImage QtPanelDriveIcon(const QColor& face, const SalIconPixels& icon)
{
    const int size = 16;
    if (!icon.IsValid() || icon.size != size)
        return QImage();
    std::vector<SalRgb> cell(static_cast<size_t>(size) * size,
                             SalRgb{static_cast<unsigned char>(face.red()), static_cast<unsigned char>(face.green()),
                                    static_cast<unsigned char>(face.blue())});
    if (!QtDrawAlphaListIcon(icon, false, cell) && !QtDrawIcon(icon, cell))
        return QImage();
    QImage image(size, size, QImage::Format_RGB32);
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++)
        {
            const SalRgb& p = cell[static_cast<size_t>(y) * size + x];
            image.setPixel(x, y, qRgb(p.R, p.G, p.B));
        }
    return image;
}

QImage QtPanelDriveIcon(const QColor& face, const std::vector<StockIcon>& history, const std::wstring& shellRoot)
{
    const int size = 16;
    const SalRgb bg{static_cast<unsigned char>(face.red()), static_cast<unsigned char>(face.green()),
                    static_cast<unsigned char>(face.blue())};
#ifdef _WIN32
    if (!history.empty() && history.back() == StockIcon::DriveRemovable && !shellRoot.empty())
    {
        SalIconPixels shell;
        if (QtShellFileIcon(shellRoot, shell))
            if (const QImage image = QtPanelDriveIcon(face, shell); !image.isNull())
                return image;
    }
#else
    (void)shellRoot;
#endif
    std::vector<QByteArray> files;
    std::vector<QtIcoData> icons;
    for (StockIcon icon : history)
        files.push_back(ReadWholeFile(QStringLiteral(":/sally/stock/") + QLatin1String(StockIconFileName(icon))));
    for (const QByteArray& file : files)
        icons.push_back({reinterpret_cast<const unsigned char*>(file.constData()), static_cast<size_t>(file.size())});
    std::vector<SalRgb> pixels;
    if (!QtImageListDraw(icons, size, bg, pixels))
        return QImage();
    QImage image(size, size, QImage::Format_RGB32);
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++)
        {
            const SalRgb& p = pixels[static_cast<size_t>(y) * size + x];
            image.setPixel(x, y, qRgb(p.R, p.G, p.B));
        }
    return image;
}
}
