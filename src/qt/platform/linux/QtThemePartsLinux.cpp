// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "../QtThemeParts.h"
#include "../QtShellIcons.h"
#include "../../dialogs/QtConfigurationFont.h"
#include "common/lang/DialogTypeface.h"

#include "common/ui/ThemeImage.h"

#include <QDir>
#include <QFile>

namespace sally::qt
{
    SalLangFont QtSystemDialogFont(unsigned language, int)
    {
        const auto localized = Sally::Appearance::LanguageDialogTypeface(language);
        return {localized.face ? localized.face : L"Tahoma", 8, 400, false, localized.face ? localized.charset : 1};
    }

    bool QtDialogFrameMargins(std::uint32_t, std::uint32_t, int&, int&, int&, int&)
    {
        return false;
    }

    void QtApplyFramelessBorder(std::uintptr_t) {}

    bool QtMoveBorderedClientWindow(std::uintptr_t, int, int)
    {
        return false;
    }

    bool QtBorderedClientOrigin(std::uintptr_t, int&, int&)
    {
        return false;
    }

    int QtMessageBoxFrameWidth()
    {
        return 2 * 3;
    }

    namespace
    {
        const ThemeData* LightTheme()
        {
            static const ThemeData* theme = []() -> const ThemeData*
            {
                auto* data = new ThemeData;
                QFile ini(QStringLiteral(":/theme/light/light.ini"));
                if (!ini.open(QIODevice::ReadOnly))
                {
                    delete data;
                    return nullptr;
                }
                data->LoadIni(QString::fromUtf8(ini.readAll()).toStdWString());
                const QDir dir(QStringLiteral(":/theme/light"));
                for (const QString& name : dir.entryList({QStringLiteral("*.bmp")}, QDir::Files))
                {
                    QFile file(dir.filePath(name));
                    if (!file.open(QIODevice::ReadOnly))
                        continue;
                    const QByteArray bytes = file.readAll();
                    ThemeBitmap bitmap;
                    if (ThemeBitmapFromBmp(reinterpret_cast<const unsigned char*>(bytes.constData()),
                                           static_cast<std::size_t>(bytes.size()), bitmap))
                        data->AddBitmap(name.toStdWString(), std::move(bitmap));
                }
                return data;
            }();
            return theme;
        }

        ThemePart Part(const QtThemePart& p)
        {
            return {p.cls, p.part, p.state, p.stateId};
        }
    }

    bool QtDrawThemePart(QImage& image, const QRect& rect, const QtThemePart& part)
    {
        const ThemeData* theme = LightTheme();
        if (theme == nullptr || image.isNull())
            return false;
        if (image.format() != QImage::Format_RGB32 && image.format() != QImage::Format_ARGB32)
            image = image.convertToFormat(QImage::Format_RGB32);
        ThemeCanvas canvas{reinterpret_cast<std::uint32_t*>(image.bits()), image.width(), image.height(),
                           static_cast<int>(image.bytesPerLine() / 4)};
        return ThemeDrawBackground(canvas, *theme, Part(part),
                                   {rect.left(), rect.top(), rect.left() + rect.width(), rect.top() + rect.height()});
    }

    QRect QtThemeContentRect(const QRect& rect, const QtThemePart& part)
    {
        const ThemeData* theme = LightTheme();
        if (theme == nullptr)
            return rect;
        const ThemeRect r = ThemeContentRect(*theme, Part(part),
                                             {rect.left(), rect.top(), rect.left() + rect.width(), rect.top() + rect.height()});
        return QRect(r.left, r.top, r.right - r.left, r.bottom - r.top);
    }

    bool QtThemeTextColor(const QtThemePart& part, SalRgb& color)
    {
        const ThemeData* theme = LightTheme();
        std::uint32_t value = 0;
        if (theme == nullptr || !theme->Color(part.cls, part.part, part.state, L"TextColor", value))
            return false;
        color = {static_cast<unsigned char>(value >> 16), static_cast<unsigned char>(value >> 8),
                 static_cast<unsigned char>(value)};
        return true;
    }

    QtMenuFontSpec QtDialogFont(const std::wstring& face, int points, int weight, bool italic)
    {
        QtMenuFontSpec font;
        font.face = face == L"MS Shell Dlg" || face == L"MS Shell Dlg 2" ? std::wstring(L"Tahoma") : face;
        font.pixelSize = (points * 96 + 36) / 72;
        font.weight = weight;
        font.italic = italic;
        return font;
    }

    bool QtDrawSystemIcon(QtSystemIcon icon, int size, SalRgb face, QImage& out)
    {
        static const char* const files[] = {":/theme/light/oic_hand.ico", ":/theme/light/oic_ques.ico",
                                            ":/theme/light/oic_bang.ico", ":/theme/light/oic_note.ico"};
        QFile file(QString::fromLatin1(files[static_cast<int>(icon)]));
        if (!file.open(QIODevice::ReadOnly))
            return false;
        const QByteArray bytes = file.readAll();
        SalIconPixels pixels;
        if (!QtLoadIcon(reinterpret_cast<const unsigned char*>(bytes.constData()), static_cast<size_t>(bytes.size()), size,
                        pixels))
            return false;
        std::vector<SalRgb> cell(static_cast<size_t>(size) * size, face);
        if (!QtDrawIcon(pixels, cell))
            return false;
        out = QImage(size, size, QImage::Format_RGB32);
        for (int y = 0; y < size; y++)
            for (int x = 0; x < size; x++)
            {
                const SalRgb c = cell[static_cast<size_t>(y) * size + x];
                out.setPixel(x, y, qRgb(c.R, c.G, c.B));
            }
        return true;
    }

    bool QtDrawImageListSystemIcon(QtSystemIcon icon, int size, SalRgb background, QImage& out)
    {
        static const char* const files[] = {":/theme/light/oic_hand.ico", ":/theme/light/oic_ques.ico",
                                            ":/theme/light/oic_bang.ico", ":/theme/light/oic_note.ico"};
        QFile file(QString::fromLatin1(files[static_cast<int>(icon)]));
        if (!file.open(QIODevice::ReadOnly))
            return false;
        const QByteArray bytes = file.readAll();
        SalIconPixels pixels;
        if (!QtLoadIcon(reinterpret_cast<const unsigned char*>(bytes.constData()), static_cast<size_t>(bytes.size()), size,
                        pixels) ||
            !pixels.IsValid())
            return false;
        out = QImage(size, size, QImage::Format_RGB32);
        out.fill(QColor(background.R, background.G, background.B));
        for (int y = 0; y < pixels.size && y < size; y++)
            for (int x = 0; x < pixels.size && x < size; x++)
            {
                const std::uint32_t p = pixels.argb[static_cast<size_t>(y) * pixels.size + x];
                const unsigned a = pixels.HasAlpha() ? (p >> 24)
                                                     : (!pixels.mask.empty() && pixels.mask[static_cast<size_t>(y) * pixels.size + x] ? 0 : 255);
                auto blend = [a](unsigned channel, unsigned back)
                {
                    const unsigned v = channel * a / 255 + (back * (255 - a) + 127) / 255;
                    return static_cast<int>(v > 255 ? 255 : v);
                };
                out.setPixel(x, y, qRgb(blend((p >> 16) & 0xff, background.R), blend((p >> 8) & 0xff, background.G), blend(p & 0xff, background.B)));
            }
        return true;
    }

    SalRgb QtSystemGrayText()
    {
        return {106, 106, 106};
    }

    bool QtThemePartSize(const QtThemePart& part, QSize& size)
    {
        const ThemeData* theme = LightTheme();
        int w = 0, h = 0;
        if (theme == nullptr || !ThemePartSize(*theme, Part(part), w, h))
            return false;
        size = QSize(w, h);
        return true;
    }

    bool QtThemeContentMargins(const QtThemePart& part, QMargins& margins)
    {
        const ThemeData* theme = LightTheme();
        int l = 0, r = 0, t = 0, b = 0;
        if (theme == nullptr || !ThemePartMargins(*theme, Part(part), L"ContentMargins", l, r, t, b))
            return false;
        margins = QMargins(l, t, r, b);
        return true;
    }
}
