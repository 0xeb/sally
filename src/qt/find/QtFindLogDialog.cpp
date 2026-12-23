// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtFindLogDialog.h"
#include "dialogs/QtDialogControls.h"
#include "dialogs/QtMessageBox.h"
#include "platform/QtThemeParts.h"
#include "common/lang/LanguageCatalog.h"
#include "lang/lang.rh"
#include "texts.rh2"

namespace sally::qt
{
namespace
{
SalIconPixels SystemIcon16(QtSystemIcon icon, SalRgb background)
{
    QImage drawn;
    SalIconPixels out;
    if (!QtDrawImageListSystemIcon(icon, 16, background, drawn) || drawn.isNull())
        return out;
    const QImage image = drawn.convertToFormat(QImage::Format_ARGB32);
    out.size = 16;
    out.argb.resize(16 * 16);
    out.mask.assign(16 * 16, 0);
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++)
            out.argb[static_cast<size_t>(y) * 16 + x] = 0xFF000000u | (image.pixel(x, y) & 0xFFFFFFu);
    return out;
}
}

const SalLangDialog* QtFindLogDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_FIND_LOG);
}

QtFindLogDialog::QtFindLogDialog(const CLanguageCatalog& catalog, sally::find::FindLog log, QtFindLogContext context,
                                 const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner), catalog_(catalog), log_(std::move(log)), context_(std::move(context))
{
    setObjectName("findLogDialog");
    auto* list = ReplaceControl<QtDialogListView>(IDC_FINDLOG_LIST);
    if (list != nullptr)
    {
        const SalRgb background = painter.Colors().window;
        list->SetSmallImages({SystemIcon16(QtSystemIcon::Exclamation, background), SystemIcon16(QtSystemIcon::Asterisk, background)});
        for (std::uint32_t header : {IDS_FINDLOG_TYPE, IDS_FINDLOG_TEXT, IDS_FINDLOG_PATH})
            list->InsertColumn(String(header), false);
        const std::wstring error = String(IDS_FINDLOG_ERROR), info = String(IDS_FINDLOG_INFO);
        std::wstring skipping = String(IDS_FINDERRORS_SKIPPING);
        if (const size_t at = skipping.find(L"%d"); at != std::wstring::npos)
            skipping.replace(at, 2, std::to_wstring(log_.SkippedCount()));
        const int rows = log_.Count() + (log_.SkippedCount() > 0 ? 1 : 0);
        list->SetDisplayInfo(
            [this, error, info, skipping](int item, int column) -> std::wstring {
                if (item >= log_.Count())
                    return column == 0 ? info : column == 1 ? skipping : std::wstring();
                const sally::find::FindLogItem& entry = log_.Items()[static_cast<size_t>(item)];
                if (column == 0)
                    return (entry.flags & sally::find::FindLogError) ? error : info;
                return column == 1 ? entry.text : entry.path;
            },
            [this](int item) {
                return item < log_.Count() && (log_.Items()[static_cast<size_t>(item)].flags & sally::find::FindLogError) ? 0 : 1;
            });
        list->SetItemCount(rows);
        for (size_t column = 0; column < 3; column++)
            list->SetColumnWidth(column, -2);
        if (rows > 0)
            list->SetItemState(0, true, true);
        list->SetOnChanged([this] { EnableButtons(); });
    }
    EnableButtons();
}

std::wstring QtFindLogDialog::String(std::uint32_t id) const
{
    const std::wstring* text = catalog_.FindStringPointer(id);
    return text != nullptr ? *text : std::wstring();
}

const sally::find::FindLogItem* QtFindLogDialog::Current() const
{
    auto* list = dynamic_cast<QtDialogListView*>(Control(IDC_FINDLOG_LIST));
    const int item = list != nullptr ? list->FocusedItem() : -1;
    return item >= 0 && item < log_.Count() ? &log_.Items()[static_cast<size_t>(item)] : nullptr;
}

void QtFindLogDialog::EnableButtons()
{
    const sally::find::FindLogItem* item = Current();
    const bool path = item != nullptr && !item->path.empty();
    if (QtDialogControl* focus = Control(IDC_FINDLOG_FOCUS))
        focus->SetEnabled(path);
    if (QtDialogControl* ignore = Control(IDC_FINDLOG_IGNORE))
        ignore->SetEnabled(path && (item->flags & sally::find::FindLogIgnore) != 0);
    Repaint();
}

void QtFindLogDialog::Command(std::uint32_t id)
{
    const sally::find::FindLogItem* item = Current();
    if (id == IDC_FINDLOG_FOCUS && item != nullptr && !item->path.empty())
    {
        if (!FocusCurrent())
        {
            QtMessageBox::Start(String(IDS_ERRORTITLE), String(IDS_ACTION_STALE), QtSystemIcon::Exclamation, Painter(), this);
            return;
        }
        if (context_.focus)
            context_.focus(item->path);
        End(1);
        return;
    }
    if (id == IDC_FINDLOG_IGNORE && item != nullptr && (item->flags & sally::find::FindLogIgnore) != 0)
    {
        std::wstring question = String(IDS_FINDLOG_IGNORE);
        if (const size_t at = question.find(L"%s"); at != std::wstring::npos)
            question.replace(at, 2, item->path);
        const std::wstring path = item->path;
        QtMessageBox::Start(String(IDS_QUESTION), question, QtSystemIcon::Question, Painter(), this,
                            [this, path](int result) {
                                if (result == 6 && context_.ignore)
                                    context_.ignore(path);
                            },
                            QtMessageBoxButtons::YesNo);
        return;
    }
    QtDialogHost::Command(id);
}
}
