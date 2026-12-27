// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtPluginWindowsPosix.h"

#include "QtPluginDesktop.h"
#include "QtPluginDialogsPosix.h"
#include "../QtPlatformServices.h"
#include "SalWin32Posix.h"
#include "SalWindowServices.h"
#include "SalWin32PosixDesktop.h"

#include <QClipboard>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QMimeData>
#include <QPainter>
#include <QPointer>
#include <QSaveFile>
#include <QScreen>
#include <QStandardPaths>
#include <QWidget>

#include <algorithm>
#include <map>
#include <vector>

namespace sally::qt::pluginwindows
{
namespace
{
bool Windowless()
{
    const QString name = QGuiApplication::platformName();
    return name == QLatin1String("offscreen") || name == QLatin1String("minimal");
}
void Set(int32_t to[4], const QRect& r)
{
    if (to != nullptr)
        to[0] = r.left(), to[1] = r.top(), to[2] = r.left() + r.width(), to[3] = r.top() + r.height();
}
QtFormatPictures& Pictures()
{
    static QtFormatPictures pictures;
    return pictures;
}
struct ClipboardWatch
{
    uint32_t sequence = 1;
    std::vector<void*> windows;
};
ClipboardWatch& Clipboard()
{
    static ClipboardWatch watch;
    static const bool connected = [] {
        if (QClipboard* clipboard = QGuiApplication::clipboard())
            QObject::connect(clipboard, &QClipboard::dataChanged, qApp, [] {
                ++watch.sequence;
                for (void* window : std::vector<void*>(watch.windows))
                    OwnPostMessage(window, WM_CLIPBOARDUPDATE, 0, 0);
            });
        return true;
    }();
    (void)connected;
    return watch;
}
}

void SetDatePictures(const QtFormatPictures& pictures) { Pictures() = pictures; }

bool OwnWindowless() { return Windowless(); }
int OwnScreens(int index, int32_t monitor[4], int32_t work[4])
{
    if (Windowless())
    {
        Set(monitor, QRect(0, 0, 1920, 1080));
        Set(work, QRect(0, 0, 1920, 1080));
        return 1;
    }
    QList<QScreen*> screens = QGuiApplication::screens();
    if (QScreen* primary = QGuiApplication::primaryScreen(); primary != nullptr && screens.removeOne(primary))
        screens.prepend(primary);
    if (index >= 0 && index < screens.size())
    {
        Set(monitor, screens[index]->geometry());
        Set(work, screens[index]->availableGeometry());
    }
    return static_cast<int>(screens.size());
}

uint32_t OwnClipboardSequence() { return Clipboard().sequence; }

int OwnClipboardListener(void* window, int on)
{
    auto& windows = Clipboard().windows;
    windows.erase(std::remove(windows.begin(), windows.end(), window), windows.end());
    if (on != 0)
        windows.push_back(window);
    return TRUE;
}

int OwnClipboardPicture(int32_t size[2], void* pixels, int stride)
{
    const QClipboard* clipboard = QGuiApplication::clipboard();
    const QMimeData* data = clipboard != nullptr ? clipboard->mimeData() : nullptr;
    if (size == nullptr || data == nullptr || !data->hasImage())
        return FALSE;
    static QImage kept;
    static uint32_t keptAt = 0;
    if (keptAt != OwnClipboardSequence() || kept.isNull())
    {
        kept = clipboard->image().convertToFormat(QImage::Format_ARGB32);
        keptAt = OwnClipboardSequence();
    }
    const QImage image = kept;
    if (pixels != nullptr)
    {
        kept = QImage();
        if (size[0] != image.width() || size[1] != image.height() || stride < image.width() * 4)
            return FALSE;
        for (int y = 0; y < image.height(); ++y)
            std::copy_n(image.constScanLine(y), static_cast<size_t>(image.width()) * 4,
                        static_cast<uchar*>(pixels) + static_cast<size_t>(y) * static_cast<size_t>(stride));
        return TRUE;
    }
    size[0] = image.width(), size[1] = image.height();
    return image.isNull() ? FALSE : TRUE;
}

int OwnSetClipboardPicture(const void* pixels, int stride, int cx, int cy)
{
    QClipboard* clipboard = QGuiApplication::clipboard();
    if (clipboard == nullptr || pixels == nullptr || cx <= 0 || cy <= 0 || stride < cx * 4)
        return FALSE;
    const QImage image = QImage(static_cast<const uchar*>(pixels), cx, cy, stride, QImage::Format_ARGB32).copy();
    if (image.isNull())
        return FALSE;
    clipboard->setImage(image);
    return TRUE;
}

int OwnHotKey(void* window, int id, uint32_t modifiers, uint32_t key)
{
    static std::map<std::pair<void*, int>, int> taken;
    static int next = 0;
    const auto at = taken.find({window, id});
    if (key == 0)
    {
        if (at == taken.end())
            return FALSE;
        if (Desktop().releaseKey)
            Desktop().releaseKey(at->second);
        taken.erase(at);
        return TRUE;
    }
    if (at != taken.end() || !Desktop().takeKey)
        return FALSE;
    const int number = ++next;
    if (!Desktop().takeKey(number, modifiers, key,
                           [window, id, modifiers, key] { OwnPostMessage(window, WM_HOTKEY, static_cast<uintptr_t>(id), MAKELONG(modifiers, key)); }))
        return FALSE;
    taken[{window, id}] = number;
    return TRUE;
}

int OwnCaptureScreen(void* owner, int area, int cursor, void (*taken)(void*, const void*, int, int, int), void* arg)
{
    if (taken == nullptr)
        return FALSE;
    QImage picture;
    const QPointer<QWidget> window(PluginDialogOwner(owner));
    if (area == 5)
    {
        if (window.isNull())
            return FALSE;
        picture = window->window()->grab().toImage().convertToFormat(QImage::Format_ARGB32);
    }
    else
    {
        if (!Windowless())
        {
            QElapsedTimer waited;
            waited.start();
            while (waited.elapsed() < 250)
                QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 50);
        }
        if (area < 0 || area > 4 || !Desktop().capture || !Desktop().capture(window, static_cast<DesktopArea>(area), cursor != 0, picture))
            return FALSE;
    }
    if (picture.isNull())
        return FALSE;
    taken(arg, picture.constBits(), static_cast<int>(picture.bytesPerLine()), picture.width(), picture.height());
    return TRUE;
}

namespace
{
constexpr char WallpaperName[] = "PictView_Wallpaper";

QString PreviousWallpaper() { return Desktop().pictureFolder() + QStringLiteral("/PictView_Wallpaper.previous"); }
void KeepPrevious(const QByteArray& state)
{
    QSaveFile file(PreviousWallpaper());
    if (file.open(QIODevice::WriteOnly) && file.write(state) == state.size())
        file.commit();
}
QImage Styled(const QImage& picture, WallpaperStyle style)
{
    const QScreen* screen = QGuiApplication::primaryScreen();
    const QSize size = screen != nullptr ? (QSizeF(screen->size()) * screen->devicePixelRatio()).toSize() : picture.size();
    QImage drawn(size, QImage::Format_RGB32);
    drawn.fill(Qt::black);
    QPainter painter(&drawn);
    if (style == WallpaperStyle::Tile)
        painter.fillRect(drawn.rect(), QBrush(picture));
    else if (style == WallpaperStyle::Center)
        painter.drawImage(QPoint((size.width() - picture.width()) / 2, (size.height() - picture.height()) / 2), picture);
    else
    {
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(drawn.rect(), picture);
    }
    return drawn;
}
}

int OwnWallpaper(int operation, const wchar_t* file)
{
    const PluginDesktop& desktop = Desktop();
    if (!desktop.wallpaper || !desktop.setWallpaper)
        return FALSE;
    const QByteArray current = desktop.wallpaper();
    if (operation == 3)
    {
        QFile kept(PreviousWallpaper());
        if (!kept.open(QIODevice::ReadOnly))
            return FALSE;
        const QByteArray previous = kept.readAll();
        kept.close();
        if (!desktop.restoreWallpaper(previous))
            return FALSE;
        KeepPrevious(current);
        return TRUE;
    }
    if (operation == 4)
    {
        if (!desktop.clearWallpaper())
            return FALSE;
        KeepPrevious(current);
        return TRUE;
    }
    if (operation < 0 || operation > 2 || file == nullptr)
        return FALSE;
    const auto style = static_cast<WallpaperStyle>(operation);
    const QString source = QString::fromWCharArray(file);
    QImage picture(source);
    if (picture.isNull())
        return FALSE;
    if (!desktop.hasStyle(style))
        picture = Styled(picture, style);
    const QString first = QFileInfo(source).path() + QLatin1Char('/') + QLatin1String(WallpaperName) + QStringLiteral(".png");
    const QString second = QFileInfo(source).path() + QLatin1Char('/') + QLatin1String(WallpaperName) + QStringLiteral("_2.png");
    const QString shown = current.contains(QByteArray(WallpaperName) + ".png") ? second : first;
    if (!picture.save(shown, "PNG"))
        return FALSE;
    QFile::remove(source);
    if (!desktop.setWallpaper(shown, style))
        return FALSE;
    if (!current.contains(WallpaperName) && !current.isEmpty())
        KeepPrevious(current);
    return TRUE;
}

int OwnWallpaperFolder(wchar_t* path, int size)
{
    const QString folder = Desktop().pictureFolder ? Desktop().pictureFolder() : QString();
    if (folder.isEmpty() || !QDir().mkpath(folder))
        return 0;
    const std::wstring text = folder.toStdWString();
    if (path != nullptr && size > static_cast<int>(text.size()))
        std::copy_n(text.c_str(), text.size() + 1, path);
    return static_cast<int>(text.size());
}

int OwnFileDialog(void* owner, SalFileDialog* request)
{
    if (request == nullptr || request->chosen == nullptr)
        return FALSE;
    const QString offered = request->file != nullptr ? QString::fromWCharArray(request->file) : QString();
    QString folder = request->folder != nullptr ? QString::fromWCharArray(request->folder) : QString();
    if (folder.isEmpty() && offered.contains(QLatin1Char('/')))
        folder = QFileInfo(offered).path();
    if (folder.isEmpty())
        folder = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (folder.isEmpty() || !QFileInfo(folder).isDir())
        folder = QDir::homePath();
    QPointer<QWidget> parent(PluginDialogOwner(owner));
    QFileDialog dialog(parent, request->title != nullptr ? QString::fromWCharArray(request->title) : QString(), folder);
    dialog.setObjectName(QStringLiteral("pluginFileDialog"));
    dialog.setWindowModality(Qt::WindowModal);
    dialog.setAcceptMode(request->save != 0 ? QFileDialog::AcceptSave : QFileDialog::AcceptOpen);
    dialog.setFileMode(request->save != 0 ? QFileDialog::AnyFile : QFileDialog::ExistingFile);
    dialog.setOption(QFileDialog::DontConfirmOverwrite, request->askOverwrite == 0);
    dialog.setOption(QFileDialog::DontUseNativeDialog, Windowless() || request->panelProc != nullptr);
    QStringList filters;
    for (const wchar_t* at = request->filter; at != nullptr && *at != 0;)
    {
        QString name = QString::fromWCharArray(at);
        at += wcslen(at) + 1;
        const QString masks = QString::fromWCharArray(at).split(QLatin1Char(';'), Qt::SkipEmptyParts).join(QLatin1Char(' '));
        at += wcslen(at) + 1;
        if (const qsizetype paren = name.lastIndexOf(QLatin1Char('(')); paren > 0 && name.endsWith(QLatin1Char(')')))
            name = name.left(paren).trimmed();
        filters << name + QStringLiteral(" (") + (masks == QLatin1String("*.*") ? QStringLiteral("*") : masks) + QLatin1Char(')');
    }
    if (!filters.isEmpty())
    {
        dialog.setNameFilters(filters);
        dialog.selectNameFilter(filters.value(request->filterIndex - 1, filters.first()));
    }
    if (request->extension != nullptr && request->extension[0] != 0)
        dialog.setDefaultSuffix(QString::fromWCharArray(request->extension));
    if (!offered.isEmpty())
        dialog.selectFile(QFileInfo(offered).fileName());
    const auto panel = request->panelProc != nullptr ? AttachFileDialogPanel(dialog, *request) : nullptr;
    if (dialog.exec() != QFileDialog::Accepted || dialog.selectedFiles().isEmpty())
        return FALSE;
    if (panel)
        panel(dialog.selectedFiles().first().toStdWString());
    if (const qsizetype index = filters.indexOf(dialog.selectedNameFilter()); index >= 0)
        request->filterIndex = static_cast<int>(index) + 1;
    request->chosen(request->arg, dialog.selectedFiles().first().toStdWString().c_str());
    return TRUE;
}

uint32_t OwnMoveToTrash(void* owner, const wchar_t* path)
{
    if (path == nullptr || path[0] == 0)
        return ERROR_INVALID_PARAMETER;
#ifdef Q_OS_MACOS
    (void)owner;
    return QFile::moveToTrash(QString::fromWCharArray(path)) ? 0 : ERROR_ACCESS_DENIED;
#else
    const QWidget* window = PluginDialogOwner(owner);
    return QtPlatformRecycle(window != nullptr ? static_cast<std::uintptr_t>(window->window()->winId()) : 0, {path});
#endif
}

uint32_t OwnOpenExternal(void* owner, const wchar_t* target)
{
    if (target == nullptr || target[0] == 0)
        return ERROR_FILE_NOT_FOUND;
    const std::wstring text(target);
    const QWidget* window = PluginDialogOwner(owner);
    const std::uintptr_t id = window != nullptr ? static_cast<std::uintptr_t>(window->window()->winId()) : 0;
    if (text.find(L"://") != std::wstring::npos)
        return QtPlatformOpenWebAddress(id, text) ? 0 : ERROR_FILE_NOT_FOUND;
    const size_t slash = text.find_last_of(L'/');
    return slash == std::wstring::npos ? QtPlatformOpenFile(id, L"", text)
                                       : QtPlatformOpenFile(id, slash == 0 ? L"/" : text.substr(0, slash), text.substr(slash + 1));
}

int OwnDateTimeText(int time, const int32_t fields[6], wchar_t* text, int size)
{
    if (fields == nullptr)
        return 0;
    SYSTEMTIME at{};
    at.wYear = static_cast<WORD>(fields[0]), at.wMonth = static_cast<WORD>(fields[1]), at.wDay = static_cast<WORD>(fields[2]);
    at.wHour = static_cast<WORD>(fields[3]), at.wMinute = static_cast<WORD>(fields[4]), at.wSecond = static_cast<WORD>(fields[5]);
    const PaneCellFormats formats = QtPlatformCellFormats(L"", L"", Pictures());
    const std::wstring shown = time != 0 ? formats.time(at) : formats.date(at);
    if (text == nullptr || size <= 0)
        return static_cast<int>(shown.size());
    const size_t n = std::min(shown.size(), static_cast<size_t>(size) - 1);
    std::copy_n(shown.c_str(), n, text);
    text[n] = 0;
    return static_cast<int>(n);
}
}

namespace sally::qt
{
PluginDesktop& Desktop()
{
    static PluginDesktop desktop = [] {
        PluginDesktop made;
        made.pictureFolder = [] {
            const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
            return data.isEmpty() ? QString() : data + QStringLiteral("/Sally/PictView");
        };
        if (!pluginwindows::OwnWindowless())
            FillDesktop(made);
        return made;
    }();
    return desktop;
}

bool PickPluginFolder(void* owner, const wchar_t* title, const wchar_t* start, std::wstring& chosen)
{
    QPointer<QWidget> parent(PluginDialogOwner(owner));
    QFileDialog dialog(parent, title != nullptr ? QString::fromWCharArray(title) : QString(),
                       start != nullptr && start[0] != 0 ? QString::fromWCharArray(start) : QDir::homePath());
    dialog.setObjectName(QStringLiteral("pluginFolderDialog"));
    dialog.setWindowModality(Qt::WindowModal);
    dialog.setFileMode(QFileDialog::Directory);
    dialog.setOption(QFileDialog::ShowDirsOnly);
    dialog.setOption(QFileDialog::DontUseNativeDialog, pluginwindows::OwnWindowless());
    if (dialog.exec() != QFileDialog::Accepted || dialog.selectedFiles().isEmpty())
        return false;
    chosen = QDir::cleanPath(dialog.selectedFiles().first()).toStdWString();
    return true;
}
}
