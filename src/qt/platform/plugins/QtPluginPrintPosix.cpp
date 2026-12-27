// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtPluginWindowsPosix.h"

#include "QtPluginDesktop.h"
#include "QtPluginDialogsPosix.h"
#include "SalWin32Posix.h"
#include "SalWin32PosixDesktop.h"

#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QImage>
#include <QPageLayout>
#include <QPainter>
#include <QPointer>
#include <QPrinter>
#include <QPrinterInfo>
#include <QUrl>
#include <QWidget>

#include <cmath>
#include <memory>
#include <vector>

namespace sally::qt::pluginwindows
{
namespace
{
struct Printer
{
    std::unique_ptr<QPrinter> printer;
    std::unique_ptr<QPainter> painter;
    bool page = false;
    bool written = false;
};
std::vector<Printer>& Printers()
{
    static std::vector<Printer> printers;
    return printers;
}
Printer* Known(int number)
{
    return number > 0 && number <= static_cast<int>(Printers().size()) ? &Printers()[static_cast<size_t>(number) - 1] : nullptr;
}

bool IsPrintPreview(const QString& file) { return !file.isEmpty() && file == PrintPreviewFile(); }

std::unique_ptr<QPrinter> DefaultPrinter()
{
    if (Desktop().defaultPrinter)
        return Desktop().defaultPrinter();
    const QPrinterInfo info = QPrinterInfo::defaultPrinter();
    if (info.isNull())
        return nullptr;
    auto printer = std::make_unique<QPrinter>(info, QPrinter::HighResolution);
    if (printer->outputFormat() == QPrinter::NativeFormat && !printer->isValid())
        return nullptr;
    return printer;
}
std::unique_ptr<QPrinter> CopyOf(const QPrinter& from)
{
    auto copy = std::make_unique<QPrinter>(QPrinter::HighResolution);
    if (from.outputFormat() == QPrinter::NativeFormat)
        copy->setPrinterName(from.printerName());
    else
    {
        copy->setOutputFormat(from.outputFormat());
        copy->setOutputFileName(from.outputFileName());
    }
    copy->setPageLayout(from.pageLayout());
    copy->setCopyCount(from.copyCount());
    copy->setCollateCopies(from.collateCopies());
    copy->setColorMode(from.colorMode());
    copy->setDuplex(from.duplex());
    copy->setPaperSource(from.paperSource());
    copy->setResolution(from.resolution());
    return copy;
}
void UseWholePage(QPrinter& printer)
{
    QPageLayout layout = printer.pageLayout();
    const QMarginsF least = layout.minimumMargins();
    if (layout.margins() != least && layout.setMargins(least))
        printer.setPageLayout(layout);
    printer.setFullPage(false);
}
}

}

namespace sally::qt
{
QString PrintPreviewFile() { return QDir::tempPath() + QStringLiteral("/Sally print preview.pdf"); }
}

namespace sally::qt::pluginwindows
{
int OwnChoosePrinter(void* owner, int setup, int from, uint32_t* error, void (*named)(void*, const wchar_t*, const wchar_t*), void* arg)
{
    if (error != nullptr)
        *error = 0;
    const Printer* before = Known(from);
    std::unique_ptr<QPrinter> chosen = before != nullptr ? CopyOf(*before->printer) : DefaultPrinter();
    if (chosen == nullptr)
    {
        if (error != nullptr)
            *error = setup != 0 && QPrinterInfo::availablePrinterNames().isEmpty() ? PDERR_NODEVICES : PDERR_NODEFAULTPRN;
        return 0;
    }
    if (setup != 0)
    {
        const QPointer<QWidget> parent(PluginDialogOwner(owner));
        if (!Desktop().choosePrinter || !Desktop().choosePrinter(parent, *chosen))
            return 0;
    }
    UseWholePage(*chosen);
    if (named != nullptr)
    {
        const bool file = !chosen->outputFileName().isEmpty();
        const QPrinterInfo info(*chosen);
        const QString name = file ? chosen->outputFileName() : !info.description().isEmpty() ? info.description() : chosen->printerName();
        named(arg, name.toStdWString().c_str(), file ? L"" : info.location().toStdWString().c_str());
    }
    Printers().push_back({std::move(chosen), nullptr, false, setup == 0 && before != nullptr && before->written});
    return static_cast<int>(Printers().size());
}

int OwnPrinterCaps(int number, int32_t caps[8])
{
    const Printer* p = Known(number);
    if (p == nullptr || caps == nullptr)
        return FALSE;
    const int dpi = p->printer->resolution();
    const QPageLayout layout = p->printer->pageLayout();
    const QRect paper = layout.fullRectPixels(dpi), area = layout.paintRectPixels(dpi);
    caps[0] = caps[1] = dpi;
    caps[2] = area.width(), caps[3] = area.height();
    caps[4] = paper.width(), caps[5] = paper.height();
    caps[6] = area.x(), caps[7] = area.y();
    return TRUE;
}

int OwnPrintJob(int number, int operation, const wchar_t* name)
{
    Printer* p = Known(number);
    if (p == nullptr)
        return FALSE;
    const bool printing = p->painter != nullptr;
    switch (operation)
    {
    case 0:
        if (printing)
            return FALSE;
        if (const QString file = p->printer->outputFileName(); !file.isEmpty() && p->written)
        {
            const QString next = QFileDialog::getSaveFileName(QApplication::activeWindow(), QString(), file, QStringLiteral("PDF (*.pdf)"));
            p = Known(number);
            if (next.isEmpty())
                return -1;
            p->printer->setOutputFileName(next);
        }
        p->printer->setDocName(name != nullptr ? QString::fromWCharArray(name) : QString());
        p->page = false;
        p->painter = std::make_unique<QPainter>();
        if (!p->painter->begin(p->printer.get()))
        {
            p->painter.reset();
            return FALSE;
        }
        return TRUE;
    case 1:
        if (!printing || (p->page && !p->printer->newPage()))
            return FALSE;
        p->page = true;
        return TRUE;
    case 2: return printing && p->printer->printerState() != QPrinter::Error ? TRUE : FALSE;
    case 3:
    case 4:
    {
        if (!printing)
            return FALSE;
        if (operation == 4)
            p->printer->abort();
        const bool ended = p->painter->end();
        p->painter.reset();
        p->written = true;
        if (const QString file = p->printer->outputFileName(); operation == 3 && ended && IsPrintPreview(file))
        {
            p->written = false;
            QDesktopServices::openUrl(QUrl::fromLocalFile(file));
        }
        return operation == 4 || (ended && p->printer->printerState() != QPrinter::Error && p->printer->printerState() != QPrinter::Aborted);
    }
    default: return FALSE;
    }
}

int OwnPrintPixels(int number, const int32_t target[4], const void* pixels, int stride, int cx, int cy, const int32_t source[4])
{
    Printer* p = Known(number);
    if (p == nullptr || p->painter == nullptr || pixels == nullptr || cx <= 0 || cy <= 0 || stride < cx * 4)
        return FALSE;
    const QImage picture(static_cast<const uchar*>(pixels), cx, cy, stride, QImage::Format_RGB32);
    p->painter->setRenderHint(QPainter::SmoothPixmapTransform);
    p->painter->drawImage(QRectF(target[0], target[1], target[2], target[3]), picture, QRectF(source[0], source[1], source[2], source[3]));
    return TRUE;
}
}
