// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtDriveInfoDialog.h"
#include "QtDialogControls.h"

#include "lang/lang.rh"
#include "texts.rh2"

#include <QPainter>
#include <algorithm>
#include <cmath>

namespace sally::qt
{
namespace
{
void PaintSwatch(QImage& client, const QRect& r, const QColor& fill)
{
    QPainter p(&client);
    p.fillRect(r, fill);
    p.setPen(QColor(0, 0, 0));
    p.drawRect(r.adjusted(0, 0, -1, -1));
}

void PaintCapacityGraph(QImage& client, const QRect& r, double usedRatio, bool spaceShown)
{
    QPainter p(&client);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QColor usedLight(0, 0, 255);
    const QColor usedDark(0, 0, 128);
    const QColor freeLight(255, 0, 255);
    const QColor freeDark(128, 0, 128);
    const double ratio = spaceShown ? std::clamp(usedRatio, 0.0, 1.0) : 0.0;
    const int depth = (std::max)(4, r.height() / 5);
    const QRect topEllipse(r.left() + 1, r.top() + 1, (std::max)(4, r.width() - 2), (std::max)(4, r.height() - depth - 2));
    const QRect bottomEllipse = topEllipse.translated(0, depth);

    // 3D base rim (bottom ellipse)
    const int usedSpan16 = static_cast<int>(std::lround(ratio * 360.0 * 16.0));
    const int freeSpan16 = 360 * 16 - usedSpan16;
    p.setPen(QColor(0, 0, 0));
    if (freeSpan16 > 0)
    {
        p.setBrush(freeDark);
        p.drawPie(bottomEllipse, 0, freeSpan16);
    }
    if (usedSpan16 > 0)
    {
        p.setBrush(usedDark);
        p.drawPie(bottomEllipse, freeSpan16, usedSpan16);
    }
    // Top face
    if (freeSpan16 > 0)
    {
        p.setBrush(freeLight);
        p.drawPie(topEllipse, 0, freeSpan16);
    }
    if (usedSpan16 > 0)
    {
        p.setBrush(usedLight);
        p.drawPie(topEllipse, freeSpan16, usedSpan16);
    }
}
} // namespace

const SalLangDialog* QtDriveInfoDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_DRIVEINFO);
}

QtDriveInfoDialog::QtDriveInfoDialog(const CLanguageCatalog& catalog, const DriveInfoTexts& t,
                                     const QImage& driveIcon,
                                     std::function<std::uint32_t(const std::wstring&)> setLabel,
                                     std::function<void(const std::wstring&, const std::wstring&)> showError,
                                     std::function<std::wstring(std::uint32_t)> errorText, const QtControlPainter& painter,
                                     QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner), catalog_(catalog), oldName_(t.volumeName),
      setLabel_(std::move(setLabel)), showError_(std::move(showError)), errorText_(std::move(errorText))
{
    // Transfer, ttDataToWindow: every field's text, the caption "(<volume>) Drive Information"
    setWindowTitle(QString::fromStdWString(t.caption));
    auto set = [this](std::uint32_t id, const std::wstring& text) {
        if (QtDialogControl* c = Control(id))
            c->SetText(text);
    };
    set(IDE_VOLNAME, t.volumeName);
    set(IDT_MOUNTPOINT, t.mountPoint);
    set(IDT_GUIDPATH, t.guidPath);
    set(IDT_VOLSERNUM, t.serial);
    set(IDT_DRIVETYPE, t.type);
    set(IDT_LONGNAMES, t.longNames);
    set(IDT_FILESYSTEMFLAGS, t.flags);
    set(IDT_FILESYSTEMNAME, t.fileSystemName);
    set(IDT_SPC, t.sectorsPerCluster);
    set(IDT_BPS, t.bytesPerSector);
    set(IDT_NOC, t.clusters);
    set(IDT_BPC, t.bytesPerCluster);
    set(IDT_CAPACITY, t.capacity);
    set(IDT_CAPACITY_SHORT, t.capacityShort);
    set(IDT_FREESPACE, t.free);
    set(IDT_FREESPACE_SHORT, t.freeShort);
    set(IDT_USEDSPACE, t.used);
    set(IDT_USEDSPACE_SHORT, t.usedShort);

    if (!driveIcon.isNull())
        if (auto* icon = dynamic_cast<QtDialogIcon*>(Control(IDI_DI_DRIVE)))
            icon->SetImage(driveIcon);

    if (QtDialogControl* usedSwatch = Control(IDB_USEDSPACE))
        usedSwatch->SetSkin([r = usedSwatch->Rect()](QImage& client, bool) { PaintSwatch(client, r, QColor(0, 0, 255)); });
    if (QtDialogControl* freeSwatch = Control(IDB_FREESPACE))
        freeSwatch->SetSkin([r = freeSwatch->Rect()](QImage& client, bool) { PaintSwatch(client, r, QColor(255, 0, 255)); });
    if (QtDialogControl* graph = Control(IDB_GRAPH))
        graph->SetSkin([r = graph->Rect(), used = t.usedRatio, shown = t.spaceShown](QImage& client, bool) {
            PaintCapacityGraph(client, r, used, shown);
        });
}

bool QtDriveInfoDialog::Validate()
{
    // CDriveInfo::Validate: another name sets the volume's label; a failure said, the dialog stays
    const QtDialogControl* edit = Control(IDE_VOLNAME);
    if (edit == nullptr || edit->Text() == oldName_ || !setLabel_)
        return true;
    const std::uint32_t error = setLabel_(edit->Text());
    if (error == 0)
        return true;
    std::wstring format;
    catalog_.FindString(IDS_UNABLETOCHANGEDRIVELABEL, format);
    const size_t at = format.find(L"%s");
    if (at != std::wstring::npos)
        format.replace(at, 2, errorText_ ? errorText_(error) : std::wstring());
    std::wstring title;
    catalog_.FindString(IDS_ERRORTITLE, title);
    if (showError_)
        showError_(title, format);
    SetFocusToId(IDE_VOLNAME);
    return false;
}

void QtDriveInfoDialog::Command(std::uint32_t id)
{
    if (id == 9) // IDHELP: no help in the Qt build yet
        return;
    QtDialogHost::Command(id);
}
}
