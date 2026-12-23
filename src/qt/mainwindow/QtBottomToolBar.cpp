// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtBottomToolBar.h"
#include "../platform/QtDpiImage.h"

#include "common/ui/ToolBarLayout.h"

#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>

#include <algorithm>

namespace sally::qt
{
namespace
{
QColor ToQColor(const SalRgb& rgb)
{
    return QColor(rgb.R, rgb.G, rgb.B);
}

const QColor Magenta(255, 0, 255);
}

QtBottomBarColors QtBottomBarColors::For(const MainFramePaletteColors& system, SalRgb buttonText, bool darkTheme)
{
    QtBottomBarColors colors;
    colors.frame = QtToolBarColors::For(system, buttonText, darkTheme);
    if (darkTheme)
    {
        colors.face = ToolBarDarkColors.Face;
        colors.text = ToolBarDarkColors.Text;
        colors.textShadow = ToolBarDarkColors.TextShadow;
        colors.textHilight = ToolBarDarkColors.TextHilight;
    }
    else
    {
        colors.face = system.Fill;
        colors.text = buttonText;
        colors.textShadow = system.LineDark;
        colors.textHilight = system.LineLight;
    }
    colors.dark = darkTheme;
    return colors;
}

QtBottomToolBar::QtBottomToolBar(const QtBottomBarSpec& spec, const QtBottomBarColors& colors,
                                 const QtMenuFontSpec& envFont, const QtAccessibleNames& names, QWidget* parent)
    : QWidget(parent),
      spec_(spec),
      colors_(colors),
      text_(envFont),
      names_(names)
{
    setMouseTracking(true);
    hover_.SetOwner(this);
    setAttribute(Qt::WA_OpaquePaintEvent);
    QtMenuFontSpec capFont = envFont;
    capFont.pixelSize = -BottomBarCapFontHeight(-envFont.pixelSize);
    capFont.weight = 400;
    capText_ = std::make_unique<QtGdiText>(capFont);
    cap_ = BottomBarKeyCapSize(capText_->PlainWidth(L"F12"), capText_->Metrics().height);
    labelGap_ = BottomBarLabelGap(text_.Metrics().height);
    MeasureKeys();
    grayedCaps_ = CapStrip(false);
    enabledCaps_ = CapStrip(true);
    qApp->installEventFilter(this);
    UpdateState();
}

QtBottomToolBar::~QtBottomToolBar()
{
    qApp->removeEventFilter(this);
}

QImage QtBottomToolBar::CapStrip(bool enabled) const
{
    const BottomBarCapColors c = BottomBarKeyCapColors(colors_.dark, enabled);
    QImage strip(cap_.cx * 12, cap_.cy, QImage::Format_RGB32);
    strip.fill(Magenta);
    for (int key = 0; key < 12; key++)
    {
        const BottomBarCapRect r = BottomBarKeyCapRect(key, cap_);
        {
            QPainter painter(&strip);
            painter.fillRect(r.left, r.top, r.right - r.left, r.bottom - r.top, ToQColor(c.Fill));
            const QColor edge = ToQColor(c.Edge);
            painter.fillRect(r.left, r.top, r.right - r.left, 1, edge);
            painter.fillRect(r.left, r.bottom - 1, r.right - r.left, 1, edge);
            painter.fillRect(r.left, r.top, 1, r.bottom - r.top, edge);
            painter.fillRect(r.right - 1, r.top, 1, r.bottom - r.top, edge);
        }
        const std::wstring keyText = L"F" + std::to_wstring(key + 1);
        const int x = (r.left + r.right - capText_->PlainWidth(keyText)) / 2;
        const int y = r.top + (r.bottom - r.top) / 2 - capText_->Metrics().height / 2;
        capText_->DrawPlain(strip, x, y, keyText, ToQColor(c.Text));
    }
    return strip;
}

int QtBottomToolBar::NeededHeight() const
{
    return ToolBarNeededHeight(true, text_.Metrics().height, true, cap_.cy, false, 0, 0);
}

void QtBottomToolBar::SetWindowActive(bool active)
{
    windowActive_ = active;
    if (active)
    {
        const Qt::KeyboardModifiers held = QGuiApplication::queryKeyboardModifiers();
        shift_ = held.testFlag(Qt::ShiftModifier);
        ctrl_ = held.testFlag(Qt::ControlModifier);
        alt_ = held.testFlag(Qt::AltModifier);
    }
    UpdateState();
}

bool QtBottomToolBar::eventFilter(QObject* watched, QEvent* event)
{
    if ((event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) && !modalMenu_)
    {
        const bool down = event->type() == QEvent::KeyPress;
        switch (static_cast<QKeyEvent*>(event)->key())
        {
        case Qt::Key_Control:
            ctrl_ = down;
            UpdateState();
            break;
        case Qt::Key_Shift:
            shift_ = down;
            UpdateState();
            break;
        case Qt::Key_Alt:
            alt_ = down;
            UpdateState();
            break;
        default:
            break;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void QtBottomToolBar::SetModalMenu(bool open)
{
    modalMenu_ = open;
    if (!open)
    {
        const Qt::KeyboardModifiers held = QGuiApplication::queryKeyboardModifiers();
        shift_ = held.testFlag(Qt::ShiftModifier);
        ctrl_ = held.testFlag(Qt::ControlModifier);
        alt_ = held.testFlag(Qt::AltModifier);
        UpdateState();
    }
}

void QtBottomToolBar::SetMenuLoop(bool open)
{
    menuLoop_ = open;
    UpdateState();
}

void QtBottomToolBar::UpdateState()
{
    const BottomBarState state = BottomBarStateFor(shift_, alt_, ctrl_, windowActive_, menuLoop_);
    if (state == state_ && !items_.empty())
        return;
    state_ = state;
    Layout();
    update();
}

const QtBottomToolBar::BindingHint* QtBottomToolBar::Hint(int row,int key) const
{
    const auto it=hints_.find({row,key});
    return it==hints_.end()?nullptr:&it->second;
}

void QtBottomToolBar::MeasureKeys()
{
    widths_.assign(12,0);
    for(int key=0;key<12;++key)
    {
        int widest=0;
        for(size_t row=0;row<spec_.rows.size();++row)
            if(key<static_cast<int>(spec_.rows[row].size()))
            {
                const auto* hint=Hint(static_cast<int>(row),key);
                widest=std::max(widest,text_.PlainWidth(hint?hint->label:spec_.rows[row][key]));
            }
        widths_[key]=BottomBarItemWidth(cap_.cx,labelGap_,widest);
    }
}

void QtBottomToolBar::SetBindingHints(BindingHints hints, std::function<bool(const BindingHint&)> enabled, std::function<void(const BindingHint&)> invoke)
{
    hover_.Dismiss();hints_=std::move(hints);namedEnabled_=std::move(enabled);namedCommand_=std::move(invoke);
    MeasureKeys();Layout();update();
}

void QtBottomToolBar::Layout()
{
    items_.assign(12, Item());
    ToolBarPaddingSpec padding;
    padding.iconLeft = BottomBarIconLeft;
    padding.buttonIconText = labelGap_;
    padding.textRight = BottomBarTextRight;
    const std::vector<std::wstring>* row =
        static_cast<size_t>(state_) < spec_.rows.size() ? &spec_.rows[static_cast<size_t>(state_)] : nullptr;
    int offset = 0;
    for (int key = 0; key < 12; key++)
    {
        Item& item = items_[static_cast<size_t>(key)];
        item.label = row != nullptr && key < static_cast<int>(row->size()) ? (*row)[static_cast<size_t>(key)] : L"";
        if(const auto* hint=Hint(static_cast<int>(state_),key)) item.label=hint->label;
        ToolBarItemSpec in;
        in.image = true;
        in.imageWidth = cap_.cx;
        in.imageHeight = cap_.cy;
        in.text = !item.label.empty();
        in.textWidth = in.text ? text_.PlainWidth(item.label) : 0;
        in.fontHeight = text_.Metrics().height;
        in.fixedWidth = true;
        const ToolBarItemLayout l = ComputeToolBarItem(in, padding);
        item.offset = offset;
        item.width = widths_[static_cast<size_t>(key)];
        item.height = l.height;
        item.iconX = l.iconX;
        item.textX = l.textX;
        for (const QtBottomBarSpec::Key& k : spec_.keys)
            if (!item.label.empty() && k.label == item.label)
                item.recording = &k;
        item.grayed = Grayed(key, item.label, item.recording);
        offset += item.width;
    }
}

bool QtBottomToolBar::Grayed(int key, const std::wstring& label, const QtBottomBarSpec::Key* recording) const
{
    if (label.empty())
        return true;
    if(const auto* hint=Hint(static_cast<int>(state_),key))
        return !namedEnabled_ || !namedEnabled_(*hint);
    if (!enabled_)
        return recording != nullptr && recording->unavailable;
    const int row = static_cast<int>(state_);
    const int tbbe = row >= 0 && row < 7 && key >= 0 && key < 12 ? BottomBarKeyButtons[row][key] : TBBE_TERMINATOR;
    const std::optional<bool> on = tbbe != TBBE_TERMINATOR ? enabled_(tbbe) : std::optional<bool>();
    return on.has_value() && !*on;
}

void QtBottomToolBar::RefreshEnabled()
{
    bool changed = false;
    for (size_t key = 0; key < items_.size(); key++)
    {
        Item& item = items_[key];
        const bool grayed = Grayed(static_cast<int>(key), item.label, item.recording);
        changed = changed || grayed != item.grayed;
        item.grayed = grayed;
    }
    if (changed)
        update();
}

int QtBottomToolBar::ItemAt(const QPoint& local) const
{
    if (local.y() < 0 || local.y() >= height())
        return -1;
    for (size_t i = 0; i < items_.size(); i++)
        if (local.x() >= items_[i].offset && local.x() < items_[i].offset + items_[i].width)
            return static_cast<int>(i);
    return -1;
}

void QtBottomToolBar::mouseMoveEvent(QMouseEvent* event)
{
    const int hit = ItemAt(mapFromGlobal(event->globalPosition().toPoint()));
    if (hover_.Move(this, hit, [this](unsigned i) {
            const size_t row = static_cast<size_t>(state_);
            if(const auto* hint=Hint(static_cast<int>(row),i))
                return hint->description+(hint->shortcut.empty()?L"":L" ("+hint->shortcut+L")");
            if (i >= 12 || row >= static_cast<size_t>(BottomBarState::Count))
                return std::wstring();
            const int tbbe = BottomBarKeyButtons[row][i];
            if (tbbe == TBBE_TERMINATOR || static_cast<size_t>(tbbe) >= spec_.tooltips.size())
                return std::wstring();
            return ToolTipFromResource(spec_.tooltips[static_cast<size_t>(tbbe)], true);
        }))
        update();
    QWidget::mouseMoveEvent(event);
}

void QtBottomToolBar::leaveEvent(QEvent* event)
{
    if (hover_.Leave())
        update();
    QWidget::leaveEvent(event);
}
int QtBottomToolBar::ButtonAt(const QPoint& global) const
{
    const int hit = ItemAt(mapFromGlobal(global));
    if(hit<0 || hit>=12 || state_==BottomBarState::Count) return -1;
    if(Hint(static_cast<int>(state_),hit)) return -1;
    return BottomBarKeyButtons[static_cast<size_t>(state_)][hit];
}

void QtBottomToolBar::mousePressEvent(QMouseEvent* event)
{
    const int hit = ItemAt(mapFromGlobal(event->globalPosition().toPoint()));
    if (event->button() == Qt::LeftButton && hit != -1 && !items_[static_cast<size_t>(hit)].grayed)
    {
        hover_.Press(hit);
        update();
        return;
    }
    hover_.Dismiss();
    QWidget::mousePressEvent(event);
}

void QtBottomToolBar::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && hover_.Down())
    {
        const int hit = ItemAt(mapFromGlobal(event->globalPosition().toPoint()));
        const int clicked = hover_.Release(hit);
        if (clicked >= 0 && clicked < 12 && state_!=BottomBarState::Count)
        {
            if (const auto* hint=Hint(static_cast<int>(state_),clicked))
            {
                if (namedEnabled_ && namedEnabled_(*hint) && namedCommand_)
                    namedCommand_(*hint);
            }
            else if(command_) command_(BottomBarKeyButtons[static_cast<size_t>(state_)][clicked]);
        }
        update();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void QtBottomToolBar::paintEvent(QPaintEvent* event)
{
    (void)event;
    const int w = width(), h = height();
    if (w <= 0 || h <= 0)
        return;
    const qreal dpr = devicePixelRatioF();
    QImage image = MakePaintImage(size(), dpr);
    image.fill(ToQColor(colors_.face));
    for (const Item& item : items_)
    {
        if (item.offset >= w)
            break;
        const int top = ToolBarItemTop(h, item.height);
        QImage cell = MakePaintImage(item.width, h, dpr);
        cell.fill(ToQColor(colors_.face));
        const QImage& caps = item.grayed ? grayedCaps_ : enabledCaps_;
        const int key = static_cast<int>(&item - items_.data());
        const ToolBarItemLook look = ToolBarItemLookFor(key == hover_.Hot(), false, hover_.Pressed(key), false, item.grayed, false, false);
        if (look.body != ToolBarFrame::None)
            QtDrawToolBarFrame(cell, 0, top, item.width, top + item.height, colors_.frame, look.body);
        const int down = look.bodyDown ? 1 : 0;
        const int capY = ToolBarImageY(top, item.height, cap_.cy, look.bodyDown);
        for (int y = 0; y < cap_.cy; y++)
        {
            if (capY + y < 0 || capY + y >= h)
                continue;
            for (int x = 0; x < cap_.cx && item.iconX + down + x < item.width; x++)
            {
                const QRgb p = caps.pixel(key * cap_.cx + x, y);
                if (QColor(p) != Magenta)
                    SetLogicalPixel(cell, item.iconX + down + x, capY + y, p);
            }
        }
        if (!item.label.empty())
        {
            const int y = top + down + item.height / 2 - text_.Metrics().height / 2;
            if (item.grayed)
            {
                text_.DrawPlain(cell, item.textX + 1, y + 1, item.label, ToQColor(colors_.textHilight));
                text_.DrawPlain(cell, item.textX, y, item.label, ToQColor(colors_.textShadow));
            }
            else
            {
                text_.DrawPlain(cell, item.textX + down, y, item.label, ToQColor(colors_.text));
            }
        }
        QPainter(&image).drawImage(item.offset, 0, cell);
    }
    QPainter(this).drawImage(0, 0, image);
}

int QtBottomToolBar::AccessibleItem(int index) const
{
    int found = -1;
    for (size_t i = 0; i < items_.size(); i++)
        if (!items_[i].label.empty() && ++found == index)
            return static_cast<int>(i);
    return -1;
}

SalAccessibleNode QtBottomToolBar::AccessibleSelf() const
{
    return AccessibleSurface(SalAccessibleRole::ToolBar, names_.bottomToolBar, {0, 0, width(), height()});
}

int QtBottomToolBar::AccessibleChildCount() const
{
    int count = 0;
    while (AccessibleItem(count) != -1)
        count++;
    return count;
}

SalAccessibleNode QtBottomToolBar::AccessibleChild(int index) const
{
    const int i = AccessibleItem(index);
    if (i < 0)
        return SalAccessibleNode();
    const Item& item = items_[static_cast<size_t>(i)];
    const int top = ToolBarItemTop(height(), item.height);
    SalAccessibleNode node = AccessibleToolBarButton(item.label, std::wstring(), names_.press, item.grayed,
                                                     {item.offset, top, item.offset + item.width, top + item.height});
    if(const auto* hint=Hint(static_cast<int>(state_),i))
    {
        node.description=hint->description;
        node.keyboardShortcut=hint->shortcut;
    }
    else if (item.recording != nullptr)
    {
        node.description = item.recording->description;
        node.keyboardShortcut = item.recording->shortcut;
    }
    return node;
}
}
