// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QImage>
#include <QPainter>
#include <QRect>
#include <QSize>
#include <QtMath>

#include <algorithm>

namespace sally::qt
{
    inline QImage MakePaintImage(const QSize& logicalSize, qreal dpr)
    {
#ifdef _WIN32
        if (dpr > 1.0 && !logicalSize.isEmpty())
        {
            QImage image(qMax(1, qRound(logicalSize.width() * dpr)), qMax(1, qRound(logicalSize.height() * dpr)),
                         QImage::Format_RGB32);
            image.setDevicePixelRatio(dpr);
            return image;
        }
#else
        (void)dpr;
#endif
        return QImage(logicalSize, QImage::Format_RGB32);
    }

    inline QImage MakePaintImage(int logicalWidth, int logicalHeight, qreal dpr)
    {
        return MakePaintImage(QSize(logicalWidth, logicalHeight), dpr);
    }

    inline bool MatchesPaintImage(const QImage& image, const QSize& logicalSize, qreal dpr)
    {
#ifdef _WIN32
        if (dpr > 1.0 && !logicalSize.isEmpty())
        {
            return image.format() == QImage::Format_RGB32 && image.devicePixelRatio() == dpr &&
                   image.width() == qMax(1, qRound(logicalSize.width() * dpr)) &&
                   image.height() == qMax(1, qRound(logicalSize.height() * dpr));
        }
#else
        (void)dpr;
#endif
        return image.format() == QImage::Format_RGB32 && image.devicePixelRatio() == 1.0 && image.size() == logicalSize;
    }

    inline QSize LogicalImageSize(const QImage& image)
    {
        const qreal dpr = image.devicePixelRatio();
        if (dpr <= 1.0)
            return image.size();
        return QSize(qRound(image.width() / dpr), qRound(image.height() / dpr));
    }

    inline QRect LogicalImageRect(const QImage& image)
    {
        return QRect(QPoint(0, 0), LogicalImageSize(image));
    }

    inline QImage CopyLogicalRect(const QImage& source, const QRect& logicalRect)
    {
        const qreal dpr = source.devicePixelRatio();
        if (dpr <= 1.0)
            return source.copy(logicalRect);
        const QRect phys(qRound(logicalRect.left() * dpr), qRound(logicalRect.top() * dpr),
                         qMax(1, qRound(logicalRect.width() * dpr)), qMax(1, qRound(logicalRect.height() * dpr)));
        QImage out = source.copy(phys);
        out.setDevicePixelRatio(dpr);
        return out;
    }

    inline void BlitLogicalImage(QPainter& painter, const QRect& logicalDest, const QImage& source, const QRect& logicalSrc)
    {
        const qreal dpr = source.devicePixelRatio();
        if (dpr <= 1.0)
        {
            painter.drawImage(logicalDest, source, logicalSrc);
            return;
        }
        const QRect physSrc(qRound(logicalSrc.left() * dpr), qRound(logicalSrc.top() * dpr),
                            qRound(logicalSrc.width() * dpr), qRound(logicalSrc.height() * dpr));
        painter.drawImage(logicalDest, source, physSrc);
    }

    inline QRgb LogicalPixel(const QImage& image, int x, int y)
    {
        const qreal dpr = image.devicePixelRatio();
        if (dpr <= 1.0)
            return image.pixel(x, y);
        const int px = std::clamp(qRound(x * dpr), 0, std::max(0, image.width() - 1));
        const int py = std::clamp(qRound(y * dpr), 0, std::max(0, image.height() - 1));
        return image.pixel(px, py);
    }

    inline void SetLogicalPixel(QImage& image, int x, int y, QRgb rgb)
    {
        const qreal dpr = image.devicePixelRatio();
        if (dpr <= 1.0)
        {
            if (x >= 0 && y >= 0 && x < image.width() && y < image.height())
                image.setPixel(x, y, rgb);
            return;
        }
        const int x0 = std::max(0, qRound(x * dpr));
        const int y0 = std::max(0, qRound(y * dpr));
        const int x1 = std::min(image.width(), qRound((x + 1) * dpr));
        const int y1 = std::min(image.height(), qRound((y + 1) * dpr));
        for (int py = y0; py < y1; py++)
        {
            auto* line = reinterpret_cast<QRgb*>(image.scanLine(py));
            for (int px = x0; px < x1; px++)
                line[px] = rgb;
        }
    }

    inline void CopyLogicalPixel(QImage& dest, const QImage& src, int x, int y)
    {
        const qreal dpr = dest.devicePixelRatio();
        if (dpr <= 1.0)
        {
            if (x >= 0 && y >= 0 && x < dest.width() && y < dest.height() && x < src.width() && y < src.height())
                dest.setPixel(x, y, src.pixel(x, y));
            return;
        }
        const int x0 = std::max(0, qRound(x * dpr));
        const int y0 = std::max(0, qRound(y * dpr));
        const int x1 = std::min({dest.width(), src.width(), qRound((x + 1) * dpr)});
        const int y1 = std::min({dest.height(), src.height(), qRound((y + 1) * dpr)});
        for (int py = y0; py < y1; py++)
        {
            auto* dstLine = reinterpret_cast<QRgb*>(dest.scanLine(py));
            const auto* srcLine = reinterpret_cast<const QRgb*>(src.constScanLine(py));
            for (int px = x0; px < x1; px++)
                dstLine[px] = srcLine[px];
        }
    }

    inline void InvertLogicalPixel(QImage& image, int x, int y)
    {
        const qreal dpr = image.devicePixelRatio();
        if (dpr <= 1.0)
        {
            if (x >= 0 && y >= 0 && x < image.width() && y < image.height())
                image.setPixel(x, y, image.pixel(x, y) ^ 0x00FFFFFFu);
            return;
        }
        const int x0 = std::max(0, qRound(x * dpr));
        const int y0 = std::max(0, qRound(y * dpr));
        const int x1 = std::min(image.width(), qRound((x + 1) * dpr));
        const int y1 = std::min(image.height(), qRound((y + 1) * dpr));
        for (int py = y0; py < y1; py++)
        {
            auto* line = reinterpret_cast<QRgb*>(image.scanLine(py));
            for (int px = x0; px < x1; px++)
                line[px] ^= 0x00FFFFFFu;
        }
    }
}
