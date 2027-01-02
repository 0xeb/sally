// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtCustomizeToolbarDialog.h"
#include "../platform/QtDpiImage.h"

#include "QtDialogListBox.h"
#include "../mainwindow/QtHeaderLine.h"
#include "../mainwindow/QtToolBarImages.h"
#include "common/ui/AccessibleSpec.h"
#include "common/ui/DialogPalette.h"
#include "lang/lang.rh"
#include "texts.rh2"

#include <QDateTime>
#include <QPainter>
#include <QStringList>

#include <algorithm>

namespace sally::qt
{
namespace
{
constexpr std::uint32_t HelpId = 9;

QColor Color(SalRgb c)
{
    return QColor(c.R, c.G, c.B);
}

const QCursor& AddCursor()
{
    static const QCursor cursor = QtCursorFromFile(QStringLiteral(":/sally/toolbar-add-cursor"), Qt::DragCopyCursor);
    return cursor;
}
const QCursor& MoveCursor()
{
    static const QCursor cursor = QtCursorFromFile(QStringLiteral(":/sally/toolbar-move-cursor"), Qt::DragMoveCursor);
    return cursor;
}
const QCursor& RemoveCursor()
{
    static const QCursor cursor = QtCursorFromFile(QStringLiteral(":/sally/toolbar-remove-cursor"), Qt::ForbiddenCursor);
    return cursor;
}
}

const SalLangDialog* QtCustomizeToolbarDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_CUSTOMIZETOOLBAR);
}

QtCustomizeToolbarDialog::QtCustomizeToolbarDialog(const CLanguageCatalog& catalog, QtCustomizeToolbarContext context,
                                                   const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner),
      context_(std::move(context)),
      model_(context_.kind, context_.toolBar)
{
    if (const std::wstring* text = catalog.FindStringPointer(IDS_SEPARATOR))
        separator_ = *text;
    available_ = ReplaceControl<QtDialogListBox>(IDL_CTB_AVAILABLE_ITEMS);
    current_ = ReplaceControl<QtDialogListBox>(IDL_CTB_CURRENT_ITEMS);
    const int iconSize = context_.images != nullptr ? context_.images->IconSize() : 16;
    const int rowHeight = std::max(Text().Metrics().height, std::max(16, iconSize)) + 2;
    for (QtDialogListBox* box : {available_, current_})
        if (box != nullptr)
        {
            box->FitWholeRows(16);
            box->SetItemHeight(rowHeight);
            box->SetBackground(painter.Colors().window);
        }
    if (available_ != nullptr)
        Wire(available_, model_.available);
    if (current_ != nullptr)
        Wire(current_, model_.current);
    model_.changed = [this] {
        if (context_.changed)
            context_.changed(model_.ToolBar());
    };
    model_.Init();
    EnableControls();
    SetFocusToId(IDL_CTB_AVAILABLE_ITEMS);
    Publish();
}

void QtCustomizeToolbarDialog::Wire(QtDialogListBox* box, ToolBarCustomizeListBox& list)
{
    list.sent = [this, box](const ToolBarCustomizeListMessage& message) {
        switch (message.kind)
        {
        case ToolBarCustomizeListMessage::Kind::ResetContent:
            box->ResetContent();
            break;
        case ToolBarCustomizeListMessage::Kind::Insert:
            box->InsertRow(message.index);
            break;
        case ToolBarCustomizeListMessage::Kind::Delete:
            box->DeleteRow(message.index);
            break;
        case ToolBarCustomizeListMessage::Kind::SetCurSel:
            box->SetCurSel(message.index);
            break;
        }
    };
    box->SetDrawRow([this, &list](QImage& image, const QRect& rect, int row, bool selected, bool listFocused) {
        DrawRow(image, rect, list.ItemData(row), selected, selected && listFocused);
    });
    box->SetSelChange([this, &list](int row) {
        model_.SelChange(list, row);
        EnableControls();
        Publish();
    });
    box->SetDoubleClick([this, &list] {
        model_.DoubleClicked(list);
        EnableControls();
        Publish();
    });
    box->SetDragList([this, &list](int row) { return model_.BeginDrag(list, row); },
                     [this](const QPoint& p) { Dragging(p); }, [this](const QPoint& p) { Dropped(p); });
}

void QtCustomizeToolbarDialog::Dragging(const QPoint& p)
{
    if (current_ == nullptr || available_ == nullptr)
        return;
    int index = current_->RowAt(p);
    const QRect list = current_->Rect();
    if (index == -1 && p.x() >= list.left() && p.x() < list.left() + list.width() && !list.contains(p))
    {
        static qint64 last = 0;
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (now - last >= 200)
        {
            last = now;
            current_->SetTopIndex(current_->TopIndex() + (p.y() < list.top() ? -1 : 1));
        }
    }
    const bool overAvailable = available_->Rect().contains(p);
    if (model_.Dragging() == ToolBarCustomizeModel::Drag::Available)
        setCursor(index != -1 ? (model_.DragIndex() == 0 ? AddCursor() : MoveCursor()) : RemoveCursor());
    else if (model_.Dragging() == ToolBarCustomizeModel::Drag::Current)
        setCursor(index != -1 || overAvailable ? MoveCursor() : RemoveCursor());
}

void QtCustomizeToolbarDialog::Dropped(const QPoint& p)
{
    unsetCursor();
    if (current_ == nullptr || available_ == nullptr)
        return;
    model_.Dropped(current_->RowAt(p), available_->Rect().contains(p));
    EnableControls();
    Publish();
}

void QtCustomizeToolbarDialog::DrawRow(QImage& image, const QRect& r, int data, bool selected, bool focused) const
{
    const QtControlColors& c = Painter().Colors();
    const bool dark = c.dark;
    const SalRgb highlight = dark ? DialogDarkHighlight : c.highlight;
    const SalRgb highlightText = dark ? SalRgb{255, 255, 255} : c.highlightText;
    const SalRgb inactive = DialogDarkInactiveSelection;
    const SalRgb input = c.window, inputText = c.windowText, disabled = c.grayText;
    const bool separator = data == 0 || data == -1;
    const SalRgb back = selected ? (focused || !dark ? highlight : inactive) : input;
    QPainter(&image).fillRect(r, Color(back));
    std::wstring text = separator_;
    const std::vector<MainToolBarItem>& items = model_.Items();
    const int iconSize = context_.images != nullptr ? context_.images->IconSize() : 16;
    const int imageWidth = std::max(16, iconSize) + 5;
    if (!separator && data > 0 && data < static_cast<int>(items.size()))
    {
        const int tbbe = items[static_cast<size_t>(data)].tbbe;
        text = static_cast<size_t>(tbbe) < context_.tooltips.size()
                   ? ToolTipFromResource(context_.tooltips[static_cast<size_t>(tbbe)], true)
                   : std::wstring();
        const int imageIndex = tbbe >= 0 && tbbe < TBBE_TERMINATOR ? MainToolBarButtons[tbbe].ImageIndex : 0xFFFF;
        if ((tbbe == TBBE_CHANGE_DRIVE_L || tbbe == TBBE_CHANGE_DRIVE_R) && context_.driveIcon)
        {
            const QImage icon = context_.driveIcon(Color(back));
            if (!icon.isNull())
                QPainter(&image).drawImage(r.left() + 2, r.top() + 1, icon);
        }
        else if (context_.images != nullptr && imageIndex != 0xFFFF)
            context_.images->Draw(image, imageIndex, r.left() + 2, r.top() + 1, true, true);
    }
    const SalRgb normal = data == -1 ? disabled : inputText;
    const SalRgb ink = selected && (focused || !dark) ? highlightText : normal;
    const QRect textRect(r.left() + imageWidth, r.top(), std::max(0, r.width() - imageWidth), r.height());
    const int textY = textRect.top() + textRect.height() / 2 - Text().Metrics().height / 2;
    if (textRect.width() > 0 && !text.empty())
    {
        QImage cell = CopyLogicalRect(image, textRect);
        Text().Draw(cell, 0, textY - textRect.top(), text, Color(ink), false);
        QPainter(&image).drawImage(textRect.topLeft(), cell);
    }
    if (selected && !focused)
    {
        QPainter p(&image);
        p.setPen(Qt::NoPen);
        const QColor frame = Color(highlight);
        p.fillRect(r.left(), r.top(), r.width(), 1, frame);
        p.fillRect(r.left(), r.top() + r.height() - 1, r.width(), 1, frame);
        p.fillRect(r.left(), r.top(), 1, r.height(), frame);
        p.fillRect(r.left() + r.width() - 1, r.top(), 1, r.height(), frame);
    }
    else if (focused)
        Painter().FocusRect(image, r);
}

void QtCustomizeToolbarDialog::EnableControls()
{
    const struct
    {
        std::uint32_t id;
        bool enabled;
    } buttons[] = {{IDB_CTB_REMOVE, model_.RemoveEnabled()}, {IDB_CTB_UP, model_.UpEnabled()}, {IDB_CTB_DOWN, model_.DownEnabled()}};
    for (const auto& b : buttons)
        if (QtDialogControl* control = Control(b.id))
        {
            if (control->Enabled() == b.enabled)
                continue;
            control->SetEnabled(b.enabled);
            if (!b.enabled && FocusedId() == b.id)
                SetFocusTo(-1, true);
        }
}

void QtCustomizeToolbarDialog::Command(std::uint32_t id)
{
    switch (id)
    {
    case IDB_CTB_UP:
        model_.OnUp();
        break;
    case IDB_CTB_DOWN:
        model_.OnDown();
        break;
    case IDB_CTB_ADD:
        model_.OnAdd();
        break;
    case IDB_CTB_REMOVE:
        model_.OnRemove();
        break;
    case IDB_CTB_RESET:
        model_.OnReset();
        Publish();
        return;
    case HelpId:
        return;
    default:
        QtDialogHost::Command(id);
        return;
    }
    EnableControls();
    Publish();
}

void QtCustomizeToolbarDialog::Publish()
{
    auto rows = [this](const ToolBarCustomizeListBox& list) {
        QStringList out;
        for (int data : list.data)
            out << (data == -1 ? QStringLiteral("end")
                    : data == 0 ? QStringLiteral("-1")
                                : QString::number(model_.Items()[static_cast<size_t>(data)].tbbe));
        return out.join(',');
    };
    setProperty("available", rows(model_.available));
    setProperty("availableSelected", model_.available.selected);
    setProperty("current", rows(model_.current));
    setProperty("currentSelected", model_.current.selected);
    setProperty("toolBar", QString::fromStdWString(MainToolBarSave(model_.ToolBar())));
    if (available_ != nullptr && current_ != nullptr)
    {
        setProperty("availableTop", available_->TopIndex());
        setProperty("currentTop", current_->TopIndex());
    }
}
}
