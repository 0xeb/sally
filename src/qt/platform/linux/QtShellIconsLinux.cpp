// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-FileCopyrightText: 1997 Dimitrie O. Paun
// SPDX-FileCopyrightText: 1997 Bertho A. Stultiens
// SPDX-License-Identifier: GPL-2.0-or-later

#include "../QtShellIcons.h"
#include "common/ui/PngPixels.h"

#include <QDir>
#include <QFile>
#include <QImage>
#include <QMimeDatabase>
#include <QPainter>
#include <QSvgRenderer>
#include <QProcess>
#include "../QtPlatformServices.h"

#include <map>
#include <memory>
#include <mutex>
#include <set>

namespace sally::qt
{
bool QtFileOwnIcon(const std::wstring& path, int index, int size, SalIconPixels& icon)
{
    if (index != 0 || (path.size() < 4 || path.compare(path.size() - 4, 4, L".ico") != 0))
        return false;
    QFile file(QString::fromStdWString(path));
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QByteArray data = file.readAll();
    return ReadIcoFrame(reinterpret_cast<const unsigned char*>(data.constData()), static_cast<std::size_t>(data.size()), size, icon);
}

int QtFileIconCount(const std::wstring& path)
{
    SalIconPixels icon;
    return QtFileOwnIcon(path, 0, 32, icon) || QtFileOwnIcon(path, 0, 16, icon) ? 1 : 0;
}

bool QtShellFolderIcon(SalIconPixels& icon, int size)
{
    (void)icon;
    (void)size;
    return false;
}

bool QtShellFileIcon(const std::wstring& path, SalIconPixels& icon)
{
    (void)path;
    (void)icon;
    return false;
}

namespace
{
// the desktop's icon theme: GNOME's setting, else GTK 3's, else hicolor (no platform theme plugin
// tells Qt)
QString DesktopIconTheme()
{
    QProcess gsettings;
    gsettings.setProcessEnvironment(QtPlatformExternalEnvironment()); // a package's libraries not lent to it
    gsettings.start(QStringLiteral("gsettings"), {QStringLiteral("get"), QStringLiteral("org.gnome.desktop.interface"),
                                                  QStringLiteral("icon-theme")});
    if (gsettings.waitForFinished(2000) && gsettings.exitCode() == 0)
    {
        QString name = QString::fromUtf8(gsettings.readAllStandardOutput()).trimmed();
        if (name.size() >= 2 && (name.startsWith('\'') || name.startsWith('"')))
            name = name.mid(1, name.size() - 2);
        if (!name.isEmpty())
            return name;
    }
    QFile gtk(QDir::homePath() + QStringLiteral("/.config/gtk-3.0/settings.ini"));
    if (gtk.open(QIODevice::ReadOnly))
        for (const QByteArray& line : gtk.readAll().split('\n'))
            if (line.trimmed().startsWith("gtk-icon-theme-name"))
                return QString::fromUtf8(line.mid(line.indexOf('=') + 1)).trimmed();
    // no desktop says which: GTK's own default (hicolor, which follows it in the chain, has no type icons, and a
    // machine without a desktop session would show none)
    return QStringLiteral("Adwaita");
}

// The freedesktop icon theme lookup (the icon theme specification), for the PNG images of one
// size: the theme's index.theme names its directories and their sizes, and the themes it inherits
// from; hicolor last. Read once per theme.
struct IconThemeDirs
{
    QStringList bases;   // where the themes live (XDG_DATA_HOME/icons, XDG_DATA_DIRS/icons, ...)
    QStringList chain;   // the theme, its parents, hicolor
    std::map<QString, std::vector<std::pair<QString, int>>> dirs; // per theme: (subdir, size)
};

std::vector<std::pair<QString, int>> ThemeDirs(const QStringList& bases, const QString& theme, QStringList& inherits)
{
    std::vector<std::pair<QString, int>> out;
    for (const QString& base : bases)
    {
        QFile index(base + QLatin1Char('/') + theme + QStringLiteral("/index.theme"));
        if (!index.open(QIODevice::ReadOnly))
            continue;
        QString section;
        std::map<QString, int> sizes;
        QStringList directories;
        for (const QByteArray& raw : index.readAll().split('\n'))
        {
            const QString line = QString::fromUtf8(raw).trimmed();
            if (line.startsWith(QLatin1Char('[')))
            {
                section = line.mid(1, line.size() - 2);
                continue;
            }
            const int eq = line.indexOf(QLatin1Char('='));
            if (eq < 0)
                continue;
            const QString key = line.left(eq).trimmed(), value = line.mid(eq + 1).trimmed();
            if (section == QStringLiteral("Icon Theme") && key == QStringLiteral("Directories"))
                directories = value.split(QLatin1Char(','), Qt::SkipEmptyParts);
            else if (section == QStringLiteral("Icon Theme") && key == QStringLiteral("Inherits"))
                inherits = value.split(QLatin1Char(','), Qt::SkipEmptyParts);
            else if (key == QStringLiteral("Size") && !section.contains(QLatin1Char('@')))
                sizes[section] = value.toInt();
        }
        for (const QString& d : directories)
            if (sizes.count(d.trimmed()))
                out.emplace_back(d.trimmed(), sizes[d.trimmed()]);
        break; // the first base holding the theme's index
    }
    return out;
}

// the icons' state, shared by the GUI thread and the panels' icon readers
std::mutex& IconsLock()
{
    static std::mutex lock;
    return lock;
}

std::shared_ptr<const IconThemeDirs>& ThemeDirsSlot() // under IconsLock
{
    static std::shared_ptr<const IconThemeDirs> dirs;
    return dirs;
}

std::map<std::wstring, SalIconPixels>& TypeIcons() // under IconsLock: per type and size
{
    static std::map<std::wstring, SalIconPixels> icons;
    return icons;
}

IconThemeDirs LoadDesktopIconDirs()
{
    {
        IconThemeDirs d;
        const QString home = qEnvironmentVariable("XDG_DATA_HOME", QDir::homePath() + QStringLiteral("/.local/share"));
        d.bases << home + QStringLiteral("/icons") << QDir::homePath() + QStringLiteral("/.icons");
        const QString xdg = qEnvironmentVariable("XDG_DATA_DIRS", QStringLiteral("/usr/local/share:/usr/share"));
        for (const QString& dir : xdg.split(QLatin1Char(':'), Qt::SkipEmptyParts))
            d.bases << dir + QStringLiteral("/icons");
        d.bases.removeDuplicates();
        QStringList pending{DesktopIconTheme()};
        while (!pending.isEmpty() && d.chain.size() < 16)
        {
            const QString theme = pending.takeFirst().trimmed();
            if (theme.isEmpty() || d.chain.contains(theme))
                continue;
            QStringList inherits;
            d.dirs[theme] = ThemeDirs(d.bases, theme, inherits);
            d.chain << theme;
            pending << inherits;
        }
        if (!d.chain.contains(QStringLiteral("hicolor")))
        {
            QStringList none;
            d.dirs[QStringLiteral("hicolor")] = ThemeDirs(d.bases, QStringLiteral("hicolor"), none);
            d.chain << QStringLiteral("hicolor");
        }
        return d;
    }
}

// read once per theme (again after QtDropPaneIcons)
std::shared_ptr<const IconThemeDirs> DesktopIconDirs()
{
    std::lock_guard<std::mutex> guard(IconsLock());
    std::shared_ptr<const IconThemeDirs>& dirs = ThemeDirsSlot();
    if (dirs == nullptr)
        dirs = std::make_shared<const IconThemeDirs>(LoadDesktopIconDirs());
    return dirs;
}

// the icon's file in the theme chain: per theme its PNG at exactly 'size', else its SVG (a theme whose
// icons are scalable has PNGs of a few sizes only: Adwaita 46 at 16 px); past the chain, the PNG
// nearest in size (larger first). Empty when there is none.
QString IconFile(const QString& name, int size)
{
    const std::shared_ptr<const IconThemeDirs> d = DesktopIconDirs();
    QString nearest;
    int nearestSize = 0;
    for (const QString& theme : d->chain)
    {
        const auto found = d->dirs.find(theme);
        if (found == d->dirs.end())
            continue;
        QString svg;
        for (const auto& [subdir, dirSize] : found->second)
            for (const QString& base : d->bases)
            {
                const QString stem = base + QLatin1Char('/') + theme + QLatin1Char('/') + subdir + QLatin1Char('/') + name;
                const QString png = stem + QStringLiteral(".png");
                if (QFile::exists(png))
                {
                    if (dirSize == size)
                        return png;
                    // larger beats smaller; among larger the smallest, among smaller the largest
                    const bool better = nearest.isEmpty() ||
                                        (dirSize > size ? nearestSize < size || dirSize < nearestSize : nearestSize < size && dirSize > nearestSize);
                    if (better)
                    {
                        nearest = png;
                        nearestSize = dirSize;
                    }
                }
                else if (svg.isEmpty() && QFile::exists(stem + QStringLiteral(".svg")))
                    svg = stem + QStringLiteral(".svg");
            }
        if (!svg.isEmpty())
            return svg;
    }
    return nearest;
}

// the image as an icon of 'size' (the alpha's zero is the mask)
void IconFromImage(const QImage& image, int size, SalIconPixels& icon)
{
    const QImage argb = image.convertToFormat(QImage::Format_ARGB32);
    icon.size = size;
    icon.argb.resize(static_cast<size_t>(size) * size);
    icon.mask.resize(icon.argb.size());
    for (int y = 0; y < size; y++)
    {
        const QRgb* line = reinterpret_cast<const QRgb*>(argb.constScanLine(y));
        for (int x = 0; x < size; x++)
        {
            const size_t i = static_cast<size_t>(y) * size + x;
            icon.argb[i] = line[x];
            icon.mask[i] = qAlpha(line[x]) == 0 ? 1 : 0;
        }
    }
}

// a scalable icon rendered at 'size'
bool ReadSvgIcon(const QString& file, int size, SalIconPixels& icon)
{
    QSvgRenderer renderer(file);
    if (!renderer.isValid())
        return false;
    QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    renderer.render(&painter, QRectF(0, 0, size, size));
    painter.end();
    IconFromImage(image, size, icon);
    return true;
}

// the PNG decoded as Sally decodes its own images (pnglite)
bool ReadPngIcon(const QString& file, int size, SalIconPixels& icon)
{
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QByteArray data = f.readAll();
    int w = 0, h = 0;
    std::vector<std::uint32_t> pixels;
    if (!DecodePngPixels(data.constData(), static_cast<size_t>(data.size()), PngGetAlpha, w, h, pixels) || w <= 0 ||
        h <= 0)
        return false;
    // a PNG without an alpha channel (greyscale or RGB; indexed without a tRNS chunk) is opaque: pnglite, as
    // native's loader, leaves its alpha 0, which would mask every pixel away (the theme's own icons have alpha;
    // an RGB one drew nothing at all)
    const unsigned char colorType = data.size() > 25 ? static_cast<unsigned char>(data[25]) : 0;
    if (colorType == 0 || colorType == 2 || (colorType == 3 && !data.contains("tRNS")))
        for (std::uint32_t& pixel : pixels)
            pixel |= 0xFF000000u;
    if (w != size || h != size)
    {
        // another size's PNG (the theme has none of this one): scaled smoothly
        QImage image(reinterpret_cast<const uchar*>(pixels.data()), w, h, w * 4, QImage::Format_ARGB32);
        IconFromImage(image.scaled(size, size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation), size, icon);
        return true;
    }
    icon.size = size;
    icon.argb = pixels;
    icon.mask.assign(pixels.size(), 0);
    for (size_t i = 0; i < pixels.size(); i++)
        icon.mask[i] = (pixels[i] >> 24) == 0 ? 1 : 0;
    return true;
}
}

namespace
{
std::wstring TypeIconKey(const std::wstring& type, int size)
{
    return type + L'@' + std::to_wstring(size);
}

// a theme icon by name, kept per name and size
bool ThemeIcon(const QStringList& candidates, const std::wstring& key, int size, SalIconPixels& icon)
{
    {
        std::lock_guard<std::mutex> guard(IconsLock());
        const auto found = TypeIcons().find(TypeIconKey(key, size));
        if (found != TypeIcons().end())
        {
            icon = found->second;
            return icon.IsValid();
        }
    }
    SalIconPixels pixels;
    for (const QString& candidate : candidates)
    {
        const QString file = IconFile(candidate, size);
        if (!file.isEmpty() && (file.endsWith(QStringLiteral(".svg")) ? ReadSvgIcon(file, size, pixels) : ReadPngIcon(file, size, pixels)))
            break;
    }
    std::lock_guard<std::mutex> guard(IconsLock());
    TypeIcons()[TypeIconKey(key, size)] = pixels;
    icon = pixels;
    return icon.IsValid();
}
}

namespace
{
// the extensions' types, looked up once each (the GUI thread's: QtPaneIconSourceOf and QtDropPaneIcons run there)
std::map<std::wstring, std::wstring>& ExtensionTypes()
{
    static std::map<std::wstring, std::wstring> types;
    return types;
}
}

QtPaneIconSource QtPaneIconSourceOf(const std::wstring& name, bool directory, std::wstring& typeKey)
{
    // a file without an extension reads no icon (native's ReadDirectory); the others their
    // extension's type, looked up once per extension (a lookup by name costs about 0.1 ms) - a
    // compressed file's two (tar.gz) together, as the types' globs name them
    const size_t dot = name.rfind(L'.');
    if (directory || dot == std::wstring::npos || dot + 1 == name.size())
        return QtPaneIconSource::None;
    std::wstring extension = name.substr(dot + 1);
    static const std::set<std::wstring> compressed{L"gz", L"bz2", L"xz", L"zst", L"lz", L"lzma", L"lzo", L"lz4", L"z", L"Z", L"br"};
    const size_t previous = dot > 0 ? name.rfind(L'.', dot - 1) : std::wstring::npos;
    if (compressed.count(extension) && previous != std::wstring::npos)
        extension = name.substr(previous + 1);
    std::map<std::wstring, std::wstring>& types = ExtensionTypes();
    auto found = types.find(extension);
    if (found == types.end())
    {
        const QMimeDatabase mimes;
        const QString type = mimes.mimeTypeForFile(QStringLiteral("x.") + QString::fromStdWString(extension),
                                                   QMimeDatabase::MatchExtension)
                                 .name();
        found = types.emplace(extension, type.toStdWString()).first;
    }
    typeKey = found->second;
    return QtPaneIconSource::Type;
}

bool QtPaneTypeIcon(const std::wstring& typeKey, int size, SalIconPixels& icon)
{
    std::lock_guard<std::mutex> guard(IconsLock());
    const auto found = TypeIcons().find(TypeIconKey(typeKey, size));
    if (found == TypeIcons().end() || !found->second.IsValid())
        return false;
    icon = found->second;
    return true;
}

bool QtPaneIconFallback(const std::wstring& /*name*/, int size, SalIconPixels& icon)
{
    // the theme's plain document (native's: the association cache's document slot)
    return ThemeIcon({QStringLiteral("text-x-generic")}, L"text-x-generic", size, icon);
}

bool QtReadPaneIcon(const std::wstring& /*directory*/, const std::wstring& /*name*/, bool directoryItem,
                    QtPaneIconSource source, const std::wstring& typeKey, int size, SalIconPixels& icon)
{
    if (directoryItem || source != QtPaneIconSource::Type)
        return false;
    const QMimeDatabase mimes;
    const QMimeType type = mimes.mimeTypeForName(QString::fromStdWString(typeKey));
    return ThemeIcon({type.iconName(), type.genericIconName(), QStringLiteral("text-x-generic")}, typeKey, size, icon);
}

int QtAssociationsSettleMs()
{
    return 5100; // QMimeProviderBase's 5 s between looks at the database's files, and a little more
}

void QtDropPaneIcons()
{
    std::lock_guard<std::mutex> guard(IconsLock());
    TypeIcons().clear();
    ThemeDirsSlot().reset(); // the theme read again
    ExtensionTypes().clear(); // and the extensions' types (Reread Associations: a type registered since)
}

bool QtDrawIcon(const SalIconPixels& icon, std::vector<SalRgb>& cell)
{
    if (!icon.IsValid() || cell.size() != icon.argb.size())
        return false;
    const bool alpha = icon.HasAlpha();
    for (size_t i = 0; i < icon.argb.size(); i++)
    {
        const SalRgb d = cell[i];
        const std::uint32_t p = icon.argb[i];
        if (!alpha)
        {
            const unsigned r = (icon.mask[i] != 0 ? d.R : 0) ^ ((p >> 16) & 255);
            const unsigned g = (icon.mask[i] != 0 ? d.G : 0) ^ ((p >> 8) & 255);
            const unsigned b = (icon.mask[i] != 0 ? d.B : 0) ^ (p & 255);
            cell[i] = {static_cast<unsigned char>(r), static_cast<unsigned char>(g), static_cast<unsigned char>(b)};
            continue;
        }
        const unsigned a = p >> 24;
        auto channel = [a](unsigned c, unsigned dst) {
            const unsigned premultiplied = (c * a + 127) / 255;
            return static_cast<unsigned char>(premultiplied + (dst * (255 - a) + 127) / 255);
        };
        cell[i] = {channel((p >> 16) & 255, d.R), channel((p >> 8) & 255, d.G), channel(p & 255, d.B)};
    }
    return true;
}

bool QtLoadIcon(const unsigned char* ico, size_t length, int size, SalIconPixels& icon)
{
    if (ReadIcoFrame(ico, length, size, icon))
        return true;
    auto u16 = [&](size_t at) { return static_cast<unsigned>(ico[at] | ico[at + 1] << 8); };
    auto u32 = [&](size_t at) { return static_cast<std::uint32_t>(u16(at) | u16(at + 2) << 16); };
    // the file's one frame (with several, LoadImage's choice of the best one is not reproduced)
    if (length < 22 || u16(0) != 0 || u16(2) != 1 || u16(4) != 1)
        return false;
    const size_t h = u32(18);
    if (h + 40 > length || u32(h) != 40)
        return false;
    const int w = static_cast<int>(u32(h + 4)), hh = static_cast<int>(u32(h + 8)) / 2;
    const unsigned bpp = u16(h + 14);
    if (w <= 0 || w != hh || w % size != 0 || (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 24 && bpp != 32))
        return false;
    const unsigned colors = bpp <= 8 ? (u32(h + 32) != 0 ? u32(h + 32) : 1u << bpp) : 0;
    const size_t palette = h + 40, pixels = palette + 4 * static_cast<size_t>(colors);
    const size_t stride = ((static_cast<size_t>(w) * bpp + 31) / 32) * 4, maskStride = ((static_cast<size_t>(w) + 31) / 32) * 4;
    const size_t masks = pixels + stride * w;
    if (masks + maskStride * w > length)
        return false;
    auto color = [&](int x, int y) -> std::uint32_t { // 0x00RRGGBB (0xAARRGGBB at 32 bpp), y from the top
        const size_t row = pixels + stride * static_cast<size_t>(w - 1 - y);
        if (bpp == 32)
            return u32(row + 4 * static_cast<size_t>(x));
        if (bpp == 24)
            return ico[row + 3 * x] | ico[row + 3 * x + 1] << 8 | ico[row + 3 * x + 2] << 16;
        const unsigned bits = ico[row + static_cast<size_t>(x) * bpp / 8];
        const unsigned index = (bits >> (8 - bpp - (x * bpp) % 8)) & ((1u << bpp) - 1);
        return index < colors ? u32(palette + 4 * static_cast<size_t>(index)) & 0xFFFFFF : 0;
    };
    auto masked = [&](int x, int y) {
        return (ico[masks + maskStride * static_cast<size_t>(w - 1 - y) + x / 8] >> (7 - x % 8)) & 1;
    };
    const int f = w / size;
    icon.size = size;
    icon.argb.assign(static_cast<size_t>(size) * size, 0);
    icon.mask.assign(icon.argb.size(), 0);
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++)
        {
            // shrink_row_* in STRETCH_ANDSCANS: every merged source pixel ANDed in, rows as well
            std::uint32_t c = ~0u;
            unsigned m = 1;
            for (int sy = 0; sy < f; sy++)
                for (int sx = 0; sx < f; sx++)
                {
                    c &= color(x * f + sx, y * f + sy);
                    m &= masked(x * f + sx, y * f + sy);
                }
            icon.argb[static_cast<size_t>(y) * size + x] = bpp == 32 ? c : c & 0xFFFFFF;
            icon.mask[static_cast<size_t>(y) * size + x] = static_cast<std::uint8_t>(m);
        }
    return true;
}

bool QtImageListDraw(const std::vector<QtIcoData>& icons, int size, SalRgb background, std::vector<SalRgb>& out)
{
    std::vector<SalIconPixels> frames;
    for (const QtIcoData& ico : icons)
    {
        SalIconPixels icon;
        if (!ReadIcoFrame(ico.data, ico.length, size, icon))
            return false;
        frames.push_back(std::move(icon));
    }
    if (frames.empty())
        return false;
    // Wine's image list keeps its images in a device-dependent bitmap, and ImageList_ReplaceIcon
    // draws the icon over what the image held (a new image: black): each channel premultiplied,
    // P = (c * a + 127) / 255, plus the old value times the inverse alpha; the mask is the icon's.
    // ImageList_Draw ILD_NORMAL: the background ANDed with the mask, the image ORed over it.
    const SalIconPixels& last = frames.back();
    out.assign(last.argb.size(), background);
    for (size_t i = 0; i < last.argb.size(); i++)
    {
        unsigned held[3] = {0, 0, 0};
        for (const SalIconPixels& icon : frames)
        {
            const unsigned a = icon.argb[i] >> 24;
            for (int k = 0; k < 3; k++)
            {
                const unsigned c = (icon.argb[i] >> (16 - 8 * k)) & 255;
                held[k] = (c * a + 127) / 255 + (held[k] * (255 - a) + 127) / 255;
            }
        }
        if (last.mask[i] == 0)
            out[i] = {static_cast<unsigned char>(held[0]), static_cast<unsigned char>(held[1]),
                      static_cast<unsigned char>(held[2])};
        else
            out[i] = {static_cast<unsigned char>(background.R | held[0]), static_cast<unsigned char>(background.G | held[1]),
                      static_cast<unsigned char>(background.B | held[2])};
    }
    return true;
}

bool QtDrawStockIconCell(const unsigned char* ico, size_t length, int size, SalRgb face, SalRgb transparent,
                         std::vector<SalRgb>& cell)
{
    SalIconPixels icon;
    if (!ReadIcoFrame(ico, length, size, icon))
        return false;
    const bool alpha = icon.HasAlpha();
    cell.assign(icon.argb.size(), face);
    for (size_t i = 0; i < icon.argb.size(); i++)
    {
        const SalRgb base = icon.mask[i] != 0 ? transparent : face;
        const std::uint32_t p = icon.argb[i];
        if (!alpha)
        {
            // DI_NORMAL without alpha: the mask ANDed, the colour XORed
            const unsigned r = (icon.mask[i] != 0 ? base.R : 0) ^ ((p >> 16) & 255);
            const unsigned g = (icon.mask[i] != 0 ? base.G : 0) ^ ((p >> 8) & 255);
            const unsigned b = (icon.mask[i] != 0 ? base.B : 0) ^ (p & 255);
            cell[i] = {static_cast<unsigned char>(r), static_cast<unsigned char>(g), static_cast<unsigned char>(b)};
            continue;
        }
        const unsigned a = p >> 24;
        auto channel = [a](unsigned c, unsigned dst) {
            const unsigned premultiplied = (c * a + 127) / 255;
            return static_cast<unsigned char>(premultiplied + (dst * (255 - a) + 127) / 255);
        };
        cell[i] = {channel((p >> 16) & 255, base.R), channel((p >> 8) & 255, base.G), channel(p & 255, base.B)};
    }
    return true;
}

bool QtDrawAlphaListIcon(const SalIconPixels& icon, bool viaIconList, std::vector<SalRgb>& cell)
{
    if (!icon.IsValid() || cell.size() != icon.argb.size())
        return false;
    bool alpha = false;
    for (std::uint32_t p : icon.argb)
        alpha |= (p >> 24) != 0;
    for (size_t i = 0; i < icon.argb.size(); i++)
    {
        std::uint32_t p = icon.argb[i];
        if (viaIconList && (p >> 24) == 0)
            p = 0; // CIconList::GetIcon: a transparent pixel black
        if (!alpha)
        {
            // no alpha channel: the mask decides (add_dib_bits masks the colour out)
            if (icon.mask[i] == 0)
                cell[i] = {static_cast<unsigned char>(p >> 16), static_cast<unsigned char>(p >> 8),
                           static_cast<unsigned char>(p)};
            continue;
        }
        const unsigned a = p >> 24;
        auto channel = [a](unsigned c, unsigned dst) {
            const unsigned premultiplied = c * a / 255; // alpha_blend_image: truncated
            return static_cast<unsigned char>(premultiplied + (dst * (255 - a) + 127) / 255);
        };
        const SalRgb d = cell[i];
        cell[i] = {channel((p >> 16) & 255, d.R), channel((p >> 8) & 255, d.G), channel(p & 255, d.B)};
    }
    return true;
}

bool QtDrawThemedComboButton(int width, int height, std::vector<SalRgb>& cell)
{
    (void)width;
    (void)height;
    (void)cell;
    return false;
}

bool QtMenuArrowGlyph(int size, std::vector<unsigned char>& ink)
{
    if (size <= 0)
        return false;
    // DFCS_MENUARROW geometry from Wine user32/uitools.c (UITOOLS95_DrawFrameMenu).
    // Integer scan lines include the triangle's outline, matching the retained native bitmap.
    const int radius = 187 * size / 750;
    const int tip = 468 * size / 750;
    const int center = 352 * size / 750 + 1;
    ink.assign(static_cast<size_t>(size) * size, 0);
    for (int y = center - radius; y <= center + radius && y < size; ++y)
        for (int x = tip - radius; x <= tip - std::abs(y - center) && x < size; ++x)
            if (x >= 0 && y >= 0)
                ink[static_cast<size_t>(y) * size + x] = 1;
    return true;
}

std::unique_ptr<QtMenuEndingWatch> QtWatchMenuEndingMessages(
    std::function<void(const char* message, unsigned long long wParam)> seen)
{
    (void)seen; // no Windows messages
    return {};
}
}
