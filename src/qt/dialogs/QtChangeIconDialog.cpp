// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtChangeIconDialog.h"
#include "QtDialogControls.h"
#include "QtMessageBox.h"
#include "../platform/QtDpiImage.h"
#include "../platform/QtPlatformServices.h"
#include "../platform/QtShellIcons.h"
#include "common/IFileSystem.h"
#include "common/ui/DialogPalette.h"
#include "common/PaneViewport.h"
#include "lang/lang.rh"
#include "texts.rh2"

#include <QPainter>
#include <QPointer>

#include <algorithm>
#include <vector>

namespace sally::qt
{
namespace
{
std::wstring String(const CLanguageCatalog& catalog, unsigned id)
{
    const auto* text = catalog.FindStringPointer(id);
    return text ? *text : std::wstring();
}

std::wstring WithName(std::wstring text, const std::wstring& name)
{
    if (const size_t at = text.find(L"%s"); at != std::wstring::npos)
        text.replace(at, 2, name);
    return text;
}

class IconGrid final : public QtDialogControl
{
public:
    static constexpr int Cell = 32 + 8, Rows = 4, Edge = 2;

    IconGrid(QtDialogHost& host, const DialogControlLayout& item) : QtDialogControl(host, item)
    {
        rect_.setHeight(Rows * Cell + 2 * Edge + host.ScrollWidth());
    }

    void SetIcons(std::vector<QImage> icons, int selected)
    {
        icons_ = std::move(icons);
        left_ = 0;
        selected_ = icons_.empty() ? -1 : std::clamp(selected, 0, Count() - 1);
        Show(selected_);
        host_.Repaint();
    }
    int Count() const { return static_cast<int>(icons_.size()); }
    int Selected() const { return selected_; }
    void SetDoubleClick(std::function<void()> doubleClick) { doubleClick_ = std::move(doubleClick); }

    void Paint(QImage& client, bool focused) const override
    {
        const QtControlPainter& painter = host_.Painter();
        const QtControlColors& c = painter.Colors();
        painter.ListViewFrame(client, rect_);
        const QRect inner = Cells();
        QImage cells = MakePaintImage(inner.size(), client.devicePixelRatio());
        cells.fill(QColor(c.window.R, c.window.G, c.window.B));
        const SalRgb highlight = c.dark ? DialogDarkHighlight : c.highlight;
        for (int i = left_ * Rows; i < Count(); i++)
        {
            const QRect r((i / Rows - left_) * Cell, i % Rows * Cell, Cell, Cell);
            if (r.left() >= inner.width())
                break;
            if (i == selected_)
                QPainter(&cells).fillRect(r, QColor(highlight.R, highlight.G, highlight.B));
            QPainter(&cells).drawImage(r.topLeft() + QPoint(4, 4), icons_[static_cast<size_t>(i)]);
            if (i == selected_ && focused)
                painter.FocusRect(cells, r);
        }
        QPainter(&client).drawImage(inner.topLeft(), cells);
        QtScrollBarLook look;
        look.vertical = false;
        look.window = true;
        look.parts = Parts();
        look.pressed = thumb_ ? ScrollBarHit::Thumb : ScrollBarHit::Nowhere;
        look.dragging = thumb_;
        painter.ScrollBar(client, Bar(), look);
    }
    void KeyWishes(DialogKeyControl& key) const override { key.wantsArrows = true; }
    bool KeyPress(int key, Qt::KeyboardModifiers, const std::wstring&) override
    {
        int to = std::max(0, selected_);
        switch (key)
        {
        case Qt::Key_Up: to--; break;
        case Qt::Key_Down: to++; break;
        case Qt::Key_Left: to -= Rows; break;
        case Qt::Key_Right: to += Rows; break;
        case Qt::Key_PageUp: to -= Rows * Page(); break;
        case Qt::Key_PageDown: to += Rows * Page(); break;
        case Qt::Key_Home: to = 0; break;
        case Qt::Key_End: to = Count() - 1; break;
        default: return false;
        }
        Select(std::clamp(to, 0, std::max(0, Count() - 1)));
        return true;
    }
    void MousePress(const QPoint& p, Qt::MouseButton button) override
    {
        if (button != Qt::LeftButton)
            return;
        host_.SetFocusToId(id_);
        const QRect bar = Bar();
        if (bar.contains(p))
        {
            if (Info().disabled)
                return;
            const ScrollBarParts parts = Parts();
            switch (ScrollBarHitTest(bar.width(), parts, p.x() - bar.x()))
            {
            case ScrollBarHit::TopArrow: ScrollTo(left_ - 1); break;
            case ScrollBarHit::BottomArrow: ScrollTo(left_ + 1); break;
            case ScrollBarHit::TopTrack: ScrollTo(left_ - Page()); break;
            case ScrollBarHit::BottomTrack: ScrollTo(left_ + Page()); break;
            case ScrollBarHit::Thumb:
                thumb_ = true;
                grab_ = p.x() - bar.x() - parts.thumbPos;
                host_.Repaint();
                break;
            default: break;
            }
            return;
        }
        if (const int at = At(p); at >= 0)
            Select(at);
    }
    void MouseDoubleClick(const QPoint& p, Qt::MouseButton button) override
    {
        MousePress(p, button);
        if (button == Qt::LeftButton && At(p) >= 0 && doubleClick_)
            doubleClick_();
    }
    void MouseMove(const QPoint& p, Qt::MouseButtons buttons) override
    {
        if (thumb_ && (buttons & Qt::LeftButton))
            ScrollTo(ScrollBarThumbValue(Bar().width(), host_.ScrollWidth(), ScrollBarMinThumb96, Info(), p.x() - Bar().x() - grab_));
    }
    void MouseRelease(const QPoint&, Qt::MouseButton) override
    {
        if (std::exchange(thumb_, false))
            host_.Repaint();
    }
    bool Wheel(const QPoint&, const QPoint& angleDelta) override
    {
        const int delta = angleDelta.y() != 0 ? angleDelta.y() : angleDelta.x();
        if (!Enabled() || delta == 0 || Info().disabled)
            return false;
        if (const int columns = PaneWheelLines(wheel_, delta, 1); columns != 0)
            ScrollTo(left_ - columns);
        return true;
    }
    SalAccessibleNode Accessible(bool focused) const override
    {
        SalAccessibleNode node = QtDialogControl::Accessible(focused);
        node.role = SalAccessibleRole::List;
        node.state.focusable = true;
        return node;
    }
    int AccessibleItemCount() const override { return Count(); }
    SalAccessibleNode AccessibleItem(int index) const override
    {
        SalAccessibleNode node;
        node.role = SalAccessibleRole::ListItem;
        node.name = std::to_wstring(index);
        const QRect r = QRect((index / Rows - left_) * Cell, index % Rows * Cell, Cell, Cell).translated(Cells().topLeft());
        node.rect = {r.left(), r.top(), r.right() + 1, r.bottom() + 1};
        node.state.selected = index == selected_;
        return node;
    }

private:
    QRect Cells() const { return QRect(rect_.left() + Edge, rect_.top() + Edge, rect_.width() - 2 * Edge, Rows * Cell); }
    QRect Bar() const { return QRect(Cells().left(), Cells().bottom() + 1, Cells().width(), host_.ScrollWidth()); }
    int Page() const { return std::max(1, Cells().width() / Cell); }
    int Columns() const { return (Count() + Rows - 1) / Rows; }
    ScrollBarInfo Info() const { return ScrollBarNormalized(0, std::max(0, Columns() - 1), Page(), left_, true); }
    ScrollBarParts Parts() const { return ScrollBarLayoutFor(Bar().width(), host_.ScrollWidth(), ScrollBarMinThumb96, Info()); }
    int At(const QPoint& p) const
    {
        const QRect inner = Cells();
        if (!inner.contains(p))
            return -1;
        const int i = (left_ + (p.x() - inner.left()) / Cell) * Rows + (p.y() - inner.top()) / Cell;
        return i < Count() ? i : -1;
    }
    void ScrollTo(int left)
    {
        left_ = std::clamp(left, 0, std::max(0, Columns() - Page()));
        host_.Repaint();
    }
    void Show(int index)
    {
        if (index < 0)
            return;
        const int column = index / Rows;
        if (column < left_)
            ScrollTo(column);
        else if (column >= left_ + Page())
            ScrollTo(column - Page() + 1);
    }
    void Select(int index)
    {
        if (index >= Count())
            return;
        selected_ = index;
        Show(index);
        host_.Repaint();
    }

    std::vector<QImage> icons_;
    int selected_ = -1, left_ = 0, grab_ = 0;
    int wheel_ = 0;
    bool thumb_ = false;
    std::function<void()> doubleClick_;
};
}

QImage QtIconPicture(const SalIconPixels& icon)
{
    if (!icon.IsValid())
        return {};
    QImage image(icon.size, icon.size, QImage::Format_ARGB32);
    const bool alpha = std::any_of(icon.argb.begin(), icon.argb.end(), [](std::uint32_t pixel) { return pixel >> 24 != 0; });
    for (int y = 0; y < icon.size; y++)
        for (int x = 0; x < icon.size; x++)
        {
            const size_t i = static_cast<size_t>(y) * icon.size + x;
            image.setPixel(x, y, alpha ? icon.argb[i] : icon.mask[i] ? 0u : icon.argb[i] | 0xFF000000u);
        }
    return image;
}

const SalLangDialog* QtChangeIconDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_CHANGEICON);
}

QtChangeIconDialog::QtChangeIconDialog(const CLanguageCatalog& catalog, const std::wstring& file, int index, Browse browse,
                                       const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner), catalog_(catalog), file_(file), index_(index), browse_(std::move(browse))
{
    setObjectName("changeIcon");
    if (auto* grid = ReplaceControl<IconGrid>(IDL_CHI_LIST))
        grid->SetDoubleClick([this] { Command(1); });
    SetFile(file);
    LoadIcons();
}

SalAccessibleNode QtChangeIconDialog::AccessibleSelf() const
{
    auto node = QtDialogHost::AccessibleSelf();
    node.name = windowTitle().toStdWString();
    return node;
}

void QtChangeIconDialog::SetFile(const std::wstring& file)
{
    setting_ = true;
    if (QtDialogControl* edit = Control(IDE_CHI_FILENAME))
        edit->SetText(file);
    setting_ = false;
    dirty_ = false;
}

void QtChangeIconDialog::LoadIcons()
{
    auto* grid = dynamic_cast<IconGrid*>(Control(IDL_CHI_LIST));
    const QtDialogControl* edit = Control(IDE_CHI_FILENAME);
    if (grid == nullptr || edit == nullptr)
        return;
    dirty_ = false;
    std::wstring file = edit->Text();
    const auto say = [this, &file](std::uint32_t id) {
        QtMessageBox::Start(String(catalog_, IDS_ERRORTITLE), WithName(String(catalog_, id), file), QtSystemIcon::Exclamation, Painter(), this);
    };
    int count = 0;
    for (int round = 0; round < 2 && count == 0; round++)
    {
        if (QtPlatformFileSystem().GetFileAttributes(file.c_str()) == INVALID_FILE_ATTRIBUTES)
        {
            if (!file.empty())
                say(IDS_CANNONTFINDFILE);
        }
        else if (count = QtFileIconCount(file); count == 0)
            say(IDS_NOICONS);
        if (count == 0)
        {
            file = QtPlatformStockIconFile();
            if (file.empty())
                break;
            SetFile(file);
        }
    }
    std::vector<QImage> icons;
    for (int i = 0; i < count; i++)
    {
        SalIconPixels icon;
        icons.push_back(QtFileOwnIcon(file, i, 32, icon) || QtFileOwnIcon(file, i, 16, icon) ? QtIconPicture(icon) : QImage());
    }
    grid->SetIcons(std::move(icons), index_ >= 0 && index_ < count ? index_ : 0);
}

void QtChangeIconDialog::EditUpdated(std::uint32_t id)
{
    if (id == IDE_CHI_FILENAME && !setting_)
        dirty_ = true;
}

void QtChangeIconDialog::FocusLeft(std::uint32_t id)
{
    if (id == IDE_CHI_FILENAME && dirty_)
        LoadIcons();
}

void QtChangeIconDialog::Command(std::uint32_t id)
{
    if (id == 1 && dirty_)
    {
        LoadIcons();
        return;
    }
    if (id == IDL_CHI_BROWSE)
    {
        if (browse_)
            browse_(this, Control(IDE_CHI_FILENAME)->Text(), [self = QPointer<QtChangeIconDialog>(this)](const std::wstring& file) {
                if (!self)
                    return;
                self->SetFile(file);
                self->LoadIcons();
            });
        return;
    }
    QtDialogHost::Command(id);
}

void QtChangeIconDialog::TransferFromControls()
{
    file_ = Control(IDE_CHI_FILENAME)->Text();
    const auto* grid = dynamic_cast<const IconGrid*>(Control(IDL_CHI_LIST));
    index_ = grid != nullptr ? std::max(0, grid->Selected()) : 0;
}
}
