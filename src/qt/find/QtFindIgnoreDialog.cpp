// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtFindIgnoreDialog.h"
#include "../platform/QtDpiImage.h"
#include "dialogs/QtDialogControls.h"
#include "dialogs/QtDialogListBox.h"
#include "dialogs/QtMessageBox.h"
#include "platform/QtThemeParts.h"
#include "common/ConfigHotPaths.h"
#include "common/ui/DialogPalette.h"
#include "common/lang/LanguageCatalog.h"
#include "lang/lang.rh"
#include "texts.rh2"

#include <QPainter>

namespace sally::qt
{
namespace
{
QColor Color(SalRgb c) { return QColor(c.R, c.G, c.B); }
constexpr int IconSize = 16;
}

const SalLangDialog* QtFindIgnoreDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_FINDIGNORE);
}

QtFindIgnoreDialog::QtFindIgnoreDialog(const CLanguageCatalog& catalog, std::vector<sally::find::FindIgnoreEntry> list,
                                       wchar_t separator, const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner), catalog_(catalog), list_(std::move(list)), separator_(separator)
{
    setObjectName("findIgnoreDialog");
    box_ = ReplaceControl<QtDialogListBox>(IDC_FFI_NAMES);
    header_ = ReplaceControl<QtDialogToolbarHeader>(IDC_FFI_NAMESLABEL);
    if (box_ == nullptr)
        return;
    if (header_ != nullptr)
    {
        std::vector<std::wstring> tips;
        for (std::uint32_t tip : {IDS_EDTLB_MODIFY, IDS_EDTLB_NEW, IDS_EDTLB_DELETE, IDS_EDTLB_SORT, IDS_EDTLB_UP, IDS_EDTLB_DOWN})
            tips.push_back(String(tip));
        header_->Align(box_->Rect(),
                       ConfigHeaderModify | ConfigHeaderNew | ConfigHeaderDelete | ConfigHeaderUp | ConfigHeaderDown, tips);
        header_->SetOnButton([this](int button) {
            SetFocusToId(IDC_FFI_NAMES);
            if (button == 1)
                Edit(std::wstring());
            else if (button == 2)
            {
                box_->SetCurSel(static_cast<int>(list_.size()));
                Edit(std::wstring());
            }
            else if (button == 3)
                Remove();
            else if (button == 5 || button == 6)
                Move(button == 5);
            Repaint();
        });
    }
    box_->FitWholeRows(16);
    box_->SetItemHeight(std::max(Text().Metrics().height + 4, IconSize));
    box_->SetBackground(painter.Colors().window);
    box_->SetDrawRow([this](QImage& image, const QRect& r, int row, bool selected, bool focused) {
        DrawRow(image, r, row, selected, focused);
    });
    box_->SetRowName([this](int row) {
        return row >= 0 && static_cast<size_t>(row) < list_.size() ? list_[static_cast<size_t>(row)].path : std::wstring();
    });
    box_->SetOnPress([this](int row, const QPoint& p) {
        if (p.x() < IconSize + 2 && static_cast<size_t>(row) < list_.size())
        {
            box_->SetCurSel(row);
            Toggle(row);
            return true;
        }
        return false;
    });
    box_->SetSelChange([this](int) { EnableHeader(); });
    box_->SetOnKey([this](int key, Qt::KeyboardModifiers modifiers, const std::wstring& typed) {
        const int row = box_->Selected();
        if (key == Qt::Key_Space && modifiers == Qt::NoModifier && row >= 0 && static_cast<size_t>(row) < list_.size())
            Toggle(row);
        else if (key == Qt::Key_F2)
            Edit(std::wstring());
        else if (key == Qt::Key_Insert)
        {
            box_->SetCurSel(static_cast<int>(list_.size()));
            Edit(std::wstring());
        }
        else if (key == Qt::Key_Delete)
            Remove();
        else if ((modifiers & Qt::AltModifier) != 0 && (key == Qt::Key_Up || key == Qt::Key_Down))
            Move(key == Qt::Key_Up);
        else if (!typed.empty() && typed[0] > L' ' && (modifiers & (Qt::ControlModifier | Qt::AltModifier)) == 0)
            Edit(typed);
        else
            return false;
        Repaint();
        return true;
    });
    box_->SetDoubleClick([this] { Edit(std::wstring()); });
    box_->SetDragList(
        [this](int row) {
            dragFrom_ = row >= 0 && static_cast<size_t>(row) < list_.size() ? row : -1;
            return dragFrom_ >= 0;
        },
        [](const QPoint&) {},
        [this](const QPoint&) {
            const int last = static_cast<int>(list_.size()) - 1, to = box_->DropRow();
            MoveTo(dragFrom_, to < 0 || to > last ? last : to);
            dragFrom_ = -1;
        });
    box_->SetOnEndEdit([this](int row, const std::wstring* text) {
        if (text != nullptr && row >= 0)
        {
            if (static_cast<size_t>(row) >= list_.size())
                list_.push_back({true, *text});
            else
                list_[static_cast<size_t>(row)].path = *text;
            Fill(row);
        }
        EnableHeader();
    });
    Fill(0);
}

std::wstring QtFindIgnoreDialog::String(std::uint32_t id) const
{
    const std::wstring* text = catalog_.FindStringPointer(id);
    return text != nullptr ? *text : std::wstring();
}

void QtFindIgnoreDialog::Fill(int select)
{
    box_->ResetContent();
    for (size_t i = 0; i <= list_.size(); i++)
        box_->InsertRow(-1);
    box_->SetCurSel(std::clamp(select, 0, static_cast<int>(list_.size())));
    EnableHeader();
}

void QtFindIgnoreDialog::Toggle(int row)
{
    list_[static_cast<size_t>(row)].enabled = !list_[static_cast<size_t>(row)].enabled;
    Repaint();
}

void QtFindIgnoreDialog::Edit(const std::wstring& typed)
{
    const int row = box_->Selected();
    if (row < 0)
        return;
    const std::wstring text = !typed.empty() ? typed
                              : static_cast<size_t>(row) < list_.size() ? list_[static_cast<size_t>(row)].path : std::wstring();
    box_->EditRow(text, typed.empty() ? 0 : static_cast<int>(text.size()), -1);
}

void QtFindIgnoreDialog::Remove()
{
    const int row = box_->Selected();
    if (row < 0 || static_cast<size_t>(row) >= list_.size())
        return;
    list_.erase(list_.begin() + row);
    Fill(row);
}

void QtFindIgnoreDialog::Move(bool up)
{
    const int row = box_->Selected();
    const int to = up ? row - 1 : row + 1;
    if (row < 0 || to < 0 || static_cast<size_t>(row) >= list_.size() || static_cast<size_t>(to) >= list_.size())
        return;
    MoveTo(row, to);
}

void QtFindIgnoreDialog::MoveTo(int from, int to)
{
    const int count = static_cast<int>(list_.size());
    if (from < 0 || from >= count || to < 0 || to >= count || from == to)
        return;
    sally::find::FindIgnoreEntry moved = std::move(list_[static_cast<size_t>(from)]);
    list_.erase(list_.begin() + from);
    list_.insert(list_.begin() + to, std::move(moved));
    Fill(to);
    Repaint();
}

void QtFindIgnoreDialog::EnableHeader()
{
    if (header_ == nullptr || box_ == nullptr)
        return;
    const int row = box_->Selected();
    const bool item = row >= 0 && static_cast<size_t>(row) < list_.size();
    unsigned mask = ConfigHeaderModify | ConfigHeaderNew;
    if (item)
        mask |= ConfigHeaderDelete;
    if (item && row > 0)
        mask |= ConfigHeaderUp;
    if (item && static_cast<size_t>(row) + 1 < list_.size())
        mask |= ConfigHeaderDown;
    header_->EnableButtons(mask);
}

void QtFindIgnoreDialog::DrawRow(QImage& image, const QRect& r, int row, bool selected, bool focused) const
{
    const QtControlColors& c = Painter().Colors();
    const SalRgb highlight = c.dark ? DialogDarkHighlight : c.highlight;
    const SalRgb inactive = c.dark ? DialogDarkInactiveSelection : c.systemFace;
    const SalRgb fill = selected ? (focused ? highlight : inactive) : c.window;
    QPainter(&image).fillRect(r, Color(fill));
    if (row < 0)
        return;
    const QRect itemRect(r.left() + IconSize, r.top(), r.width() - IconSize, r.height());
    if (static_cast<size_t>(row) >= list_.size())
    {
        Painter().FocusRect(image, QRect(itemRect.left() + 4, itemRect.top() + 2,
                                         (itemRect.right() + 1) / 3 - (itemRect.left() + 4), itemRect.height() - 4));
    }
    else
    {
        const sally::find::FindIgnoreEntry& entry = list_[static_cast<size_t>(row)];
        QImage cellIcon = MakePaintImage(IconSize, IconSize, image.devicePixelRatio());
        cellIcon.fill(Color(c.systemWindow));
        QtCheckLook look;
        look.checked = entry.enabled;
        const QSize glyph = Painter().CheckGlyphSize(look);
        Painter().CheckGlyph(
            cellIcon, QRect((IconSize - glyph.width()) / 2, (IconSize - glyph.height()) / 2, glyph.width(), glyph.height()), look);
        QPainter(&image).drawImage(r.left() + 1, r.top() + 1, cellIcon);
        QImage cell = CopyLogicalRect(image, itemRect);
        const int y = itemRect.height() / 2 - Text().Metrics().height / 2;
        const SalRgb ink =
            selected && focused ? (c.dark ? SalRgb{255, 255, 255} : c.highlightText) : c.windowText;
        Text().Draw(cell, 4, y, entry.path, Color(ink), false);
        QPainter(&image).drawImage(itemRect.topLeft(), cell);
    }
    if (focused && selected)
        Painter().FocusRect(image, itemRect);
}

void QtFindIgnoreDialog::Command(std::uint32_t id)
{
    if (id == IDC_FFI_RESET)
    {
        QtMessageBox::Start(String(IDS_QUESTION), String(IDS_FINDIGNORE_RESET), QtSystemIcon::Exclamation, Painter(), this,
                            [this](int result) {
                                if (result == 1)
                                {
                                    list_ = sally::find::FindIgnoreDefaults();
                                    Fill(0);
                                }
                            },
                            QtMessageBoxButtons::OkCancel);
        return;
    }
    if (id == 1)
    {
        for (size_t i = 0; i < list_.size(); i++)
            if (list_[i].enabled && !sally::find::FindIgnorePathValid(list_[i].path, separator_))
            {
                QtMessageBox::Start(String(IDS_ERRORTITLE), String(IDS_ACBADDRIVE), QtSystemIcon::Exclamation, Painter(), this,
                                    [this, i](int) {
                                        box_->SetCurSel(static_cast<int>(i));
                                        Edit(std::wstring());
                                    });
                return;
            }
        if (unchanged_ && !unchanged_())
        {
            QtMessageBox::Start(String(IDS_ERRORTITLE), String(IDS_ACTION_FIND_IGNORE_CHANGED), QtSystemIcon::Exclamation, Painter(), this);
            return;
        }
    }
    QtDialogHost::Command(id);
}
}
