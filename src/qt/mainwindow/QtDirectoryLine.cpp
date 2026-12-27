// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtDirectoryLine.h"
#include "../platform/QtDpiImage.h"

#include <QApplication>
#include <QDrag>
#include <QDragEnterEvent>
#include <QMimeData>
#include <QDropEvent>

#include "QtMainFrameSpec.h"
#include "QtMenuPopup.h"
#include "QtPathText.h"
#include "QtSalSvg.h"
#include "QtToolTip.h"
#include "common/text/PluralExpander.h"
#include "common/ui/DriveBarSpec.h"
#include "common/ui/NameDisplayText.h"

#include <QCursor>
#include <QFile>
#include <QMouseEvent>
#include <QPainter>
#include <QTimer>
#include <QStringList>

#include <cstdlib>
#include <utility>

namespace sally::qt
{
namespace
{
QColor ToQColor(const SalRgb& rgb)
{
    return QColor(rgb.R, rgb.G, rgb.B);
}

QImage LoadResourceImage(const char* path)
{
    QImage image(QString::fromLatin1(path));
    return image;
}

QByteArray ReadQtResource(const char* path)
{
    QFile file(QString::fromLatin1(path));
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

void PaintSymbol(QImage& target, const QImage& glyphs, int xOffset, int width, int height, StatusLineRect cell,
                 const QColor& text, const QColor& background)
{
    int x = 0, y = 0;
    StatusLineSymbolOrigin(cell, width, height, x, y);
    const QSize bounds = LogicalImageSize(target);
    for (int row = 0; row < height; row++)
    {
        for (int col = 0; col < width; col++)
        {
            const int tx = x + col, ty = y + row;
            if (tx < 0 || ty < 0 || tx >= bounds.width() || ty >= bounds.height())
            {
                continue;
            }
            const bool one = qGray(glyphs.pixel(xOffset + col, row)) >= 128;
            SetLogicalPixel(target, tx, ty, (one ? background : text).rgb());
        }
    }
}

bool Within(const StatusLineRect& r, const QPoint& p)
{
    return p.x() >= r.left && p.x() < r.right && p.y() >= r.top && p.y() < r.bottom;
}

void FillArea(QImage& target, const StatusLineRect& r, const QColor& color)
{
    QPainter painter(&target);
    painter.fillRect(QRect(r.left, r.top, r.right - r.left, r.bottom - r.top), color);
}

void SunkenFrame(QImage& target, const StatusLineRect& r, const QColor& shadow, const QColor& highlight)
{
    QPainter painter(&target);
    const int w = r.right - r.left, h = r.bottom - r.top;
    if (w <= 0 || h <= 0)
    {
        return;
    }
    painter.fillRect(QRect(r.left, r.top, w, 1), shadow);
    painter.fillRect(QRect(r.left, r.top, 1, h), shadow);
    painter.fillRect(QRect(r.left, r.bottom - 1, w, 1), highlight);
    painter.fillRect(QRect(r.right - 1, r.top, 1, h), highlight);
}
}

QtDirectoryLineColors QtDirectoryLineColors::For(const MainFramePaletteColors& system, const MainFramePaletteColors& dark,
                                                 const StatusLineCaptionColors& caption, SalRgb buttonText, bool darkTheme)
{
    QtDirectoryLineColors colors;
    colors.face = ToQColor(darkTheme ? dark.Fill : system.Fill);
    colors.frameShadow = ToQColor(darkTheme ? dark.LineDark : system.LineDark);
    colors.frameHighlight = ToQColor(darkTheme ? dark.Border : system.LineLight);
    colors.caption = caption;
    colors.buttonText = buttonText;
    colors.infoText = ToQColor(darkTheme ? StatusLineDarkInfoText : buttonText);
    colors.dark = darkTheme;
    return colors;
}

QtDriveButton::QtDriveButton(const QtDirectoryLineColors& colors, QWidget* parent)
    : QWidget(parent),
      colors_(colors)
{
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMouseTracking(true);
    hover_.SetOwner(this);
    arrow_ = QtSalSvg::Rasterize(ReadQtResource(":/sally/arrow-down"), colors.buttonText);
    arrowGrayed_ = QtSalSvg::Rasterize(ReadQtResource(":/sally/arrow-down"), colors.toolBar.arrowGrayed);
    buttons_ = MainToolBarDefaultLeft;
    Layout();
}

int QtDriveButton::NeededWidth()
{
    return 1 + 2 + StatusLineDriveIconSize + 2 + 7 + 4 + 1;
}

void QtDriveButton::SetToolBar(MainToolBarKind kind, std::shared_ptr<const QtToolBarImages> images,
                               std::vector<std::wstring> tooltips)
{
    kind_ = kind;
    images_ = std::move(images);
    tooltips_ = std::move(tooltips);
    Layout();
    update();
}

void QtDriveButton::SetButtons(const std::wstring& buttons)
{
    buttons_ = buttons;
    hover_.Leave();
    itemPressed_ = -1;
    Layout();
    update();
}

void QtDriveButton::SetCustomizing(bool customizing)
{
    if (customizing_ != customizing)
    {
        customizing_ = customizing;
        setProperty("customizing", customizing);
        update();
    }
}

void QtDriveButton::Layout()
{
    items_.clear();
    const int iconSize = images_ != nullptr ? images_->IconSize() : StatusLineDriveIconSize;
    int offset = 0;
    QStringList shown;
    for (const MainToolBarItem& loaded : MainToolBarLoad(kind_, buttons_))
    {
        Item item;
        item.tbbe = loaded.separator ? -1 : loaded.tbbe;
        item.id = loaded.id;
        item.offset = offset;
        if (loaded.separator)
        {
            item.width = ToolBarSeparatorWidth;
            item.height = height();
        }
        else
        {
            const MainToolBarButtonLook& look = MainToolBarButtons[item.tbbe];
            ToolBarItemSpec in;
            in.image = true;
            in.imageWidth = iconSize;
            in.imageHeight = iconSize;
            in.innerDropDown = look.WholeDropDown;
            in.outerDropDown = look.DropDown;
            in.dropDownWidth = arrow_.width();
            const ToolBarItemLayout l = ComputeToolBarItem(in, ToolBarPaddingSpec());
            item.width = l.width;
            item.height = l.height;
            item.iconX = l.iconX;
            item.innerX = l.innerX;
            item.outerX = l.outerX;
            item.innerDrop = in.innerDropDown;
            item.outerDrop = in.outerDropDown;
            item.drive = item.tbbe == TBBE_CHANGE_DRIVE_L || item.tbbe == TBBE_CHANGE_DRIVE_R;
            item.grayed = item.id == 0;
        }
        offset += item.width;
        items_.push_back(item);
        shown << QString::number(item.tbbe);
    }
    setProperty("buttons", shown.join(','));
    PublishStates();
}

int QtDriveButton::ToolBarWidth() const
{
    return items_.empty() ? 0 : items_.back().offset + items_.back().width;
}

bool QtDriveButton::HasDrive() const
{
    return DriveItem() != -1;
}

int QtDriveButton::DriveItem() const
{
    for (size_t i = 0; i < items_.size(); i++)
        if (items_[i].drive)
            return static_cast<int>(i);
    return -1;
}

int QtDriveButton::ItemAt(const QPoint& p) const
{
    for (size_t i = 0; i < items_.size(); i++)
    {
        const Item& item = items_[i];
        if (ToolBarItemHit(false, width(), height(), item.offset, item.width, item.height, item.tbbe == -1, p.x(), p.y()))
            return static_cast<int>(i);
    }
    return -1;
}

std::wstring QtDriveButton::ItemToolTip(unsigned item) const
{
    if (item >= items_.size())
        return std::wstring();
    const Item& it = items_[item];
    if (it.drive)
        return toolTipText_;
    return it.tbbe >= 0 && static_cast<size_t>(it.tbbe) < tooltips_.size() ? ToolTipFromResource(tooltips_[static_cast<size_t>(it.tbbe)], false)
                                                                             : std::wstring();
}

void QtDriveButton::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    Layout();
}

void QtDriveButton::SetPressed(bool pressed)
{
    if (pressed_ != pressed)
    {
        pressed_ = pressed;
        if (!pressed)
            hover_.Rehover(ItemAt(mapFromGlobal(QCursor::pos())));
        update();
    }
}

void QtDriveButton::SetItemPressed(int item)
{
    itemPressed_ = item;
    if (item == -1)
        hover_.Rehover(ItemAt(mapFromGlobal(QCursor::pos())));
    update();
}

void QtDriveButton::mouseMoveEvent(QMouseEvent* event)
{
    const int hit = ItemAt(mapFromGlobal(event->globalPosition().toPoint()));
    if (hover_.Move(this, hit, [this](unsigned item) { return ItemToolTip(item); }))
        update();
    QWidget::mouseMoveEvent(event);
}

void QtDriveButton::leaveEvent(QEvent* event)
{
    if (hover_.Leave())
        update();
    QWidget::leaveEvent(event);
}

void QtDriveButton::mousePressEvent(QMouseEvent* event)
{
    hover_.Dismiss();
    if (event->button() != Qt::LeftButton || QtMenuPopup::SwallowedPress(event))
        return;
    const QPoint p = mapFromGlobal(event->globalPosition().toPoint());
    const int hit = ItemAt(p);
    if (hit < 0 || items_[static_cast<size_t>(hit)].tbbe == -1)
        return;
    const Item& item = items_[static_cast<size_t>(hit)];
    if (item.drive)
    {
        Drop();
        return;
    }
    if (item.grayed)
        return;
    if (item.outerDrop && p.x() >= item.offset + item.width - (2 + arrow_.width() + 2))
    {
        if (itemDropDown_)
        {
            SetItemPressed(hit);
            const int top = ToolBarItemTop(height(), item.height);
            itemDropDown_(item.tbbe, QRect(mapToGlobal(QPoint(item.offset, top)), QSize(item.width, item.height)));
        }
        return;
    }
    hover_.Press(hit);
    update();
}

void QtDriveButton::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && ItemAt(mapFromGlobal(event->globalPosition().toPoint())) == -1)
    {
        hover_.Dismiss();
        if (customize_)
            customize_();
        return;
    }
    mousePressEvent(event);
}

void QtDriveButton::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && hover_.Down())
    {
        const int clicked = hover_.Release(ItemAt(mapFromGlobal(event->globalPosition().toPoint())));
        update();
        if (clicked >= 0 && command_ && !items_[static_cast<size_t>(clicked)].grayed)
            command_(items_[static_cast<size_t>(clicked)].tbbe, items_[static_cast<size_t>(clicked)].id);
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

bool QtDriveButton::Drop(const QRect& hidden)
{
    if (!dropDown_ || (!isVisible() && hidden.isNull()))
        return false;
    if (!isVisible())
    {
        dropDown_(hidden);
        return true;
    }
    SetPressed(true);
    dropDown_(QRect(mapToGlobal(QPoint(0, 0)), QSize(height(), height())));
    return true;
}

void QtDriveButton::SetItemEnabled(int tbbe, bool enabled)
{
    bool changed = false;
    for (Item& item : items_)
        if (item.tbbe == tbbe && item.id != 0 && item.grayed == enabled)
        {
            item.grayed = !enabled;
            changed = true;
        }
    if (changed)
    {
        PublishStates();
        update();
    }
}

void QtDriveButton::SetItemChecked(int tbbe, bool checked)
{
    bool changed = false;
    for (Item& item : items_)
        if (item.tbbe == tbbe && item.checked != checked)
        {
            item.checked = checked;
            changed = true;
        }
    if (changed)
    {
        PublishStates();
        update();
    }
}

void QtDriveButton::PublishStates()
{
    QStringList checked, grayed;
    for (const Item& item : items_)
    {
        if (item.checked)
            checked << QString::number(item.tbbe);
        if (item.grayed && item.tbbe != -1)
            grayed << QString::number(item.tbbe);
    }
    setProperty("checkedButtons", checked.join(','));
    setProperty("grayedButtons", grayed.join(','));
}

void QtDriveButton::paintEvent(QPaintEvent* event)
{
    (void)event;
    QImage image(size(), QImage::Format_RGB32);
    image.fill(colors_.face);
    const int iconSize = images_ != nullptr ? images_->IconSize() : StatusLineDriveIconSize;
    for (size_t index = 0; index < items_.size(); index++)
    {
        const Item& item = items_[index];
        if (item.offset >= width())
            break;
        QImage cell(item.width, height(), QImage::Format_RGB32);
        cell.fill(colors_.face);
        const int top = ToolBarItemTop(height(), item.height);
        if (item.tbbe == -1)
        {
            QPainter painter(&cell);
            const int x = ToolBarSeparatorX(item.width);
            painter.fillRect(x, 1, 1, height() - 2, ToQColor(colors_.toolBar.separatorDark));
            if (!colors_.toolBar.dark)
                painter.fillRect(x + 1, 1, 1, height() - 2, ToQColor(colors_.toolBar.separatorLight));
        }
        else
        {
            const bool grayed = item.grayed && !customizing_;
            const int i = static_cast<int>(index);
            const bool pressed = item.drive ? pressed_ : (i == itemPressed_ || hover_.Pressed(i));
            const ToolBarItemLook look =
                ToolBarItemLookFor(hover_.Hot() == i, item.checked, pressed, false, grayed, customizing_, item.outerDrop);
            const QImage& arrow = grayed ? arrowGrayed_ : arrow_;
            if (look.body != ToolBarFrame::None)
            {
                const int bodyRight = item.outerDrop ? item.width - (2 + arrow.width() + 2) : item.width;
                if (look.dither)
                    for (int y = top + 1; y < top + item.height - 1; y++)
                        for (int x = 1; x < bodyRight - 1; x++)
                            cell.setPixel(x, y, ToQColor(ToolBarDitherIsHighlight(x, y, top) ? colors_.toolBar.ditherHighlight
                                                                                             : colors_.toolBar.ditherFace)
                                                    .rgb());
                QtDrawToolBarFrame(cell, 0, top, bodyRight, top + item.height, colors_.toolBar, look.body);
                if (look.dropDown != ToolBarFrame::None)
                    QtDrawToolBarFrame(cell, bodyRight, top, item.width, top + item.height, colors_.toolBar, look.dropDown);
            }
            const int down = look.bodyDown ? 1 : 0;
            const int y = ToolBarDropDownY(top, item.height, arrow.height());
            if (item.innerDrop)
                QtSalSvg::Blend(cell, item.innerX + down, y + down, arrow);
            if (item.outerDrop)
                QtSalSvg::Blend(cell, item.outerX, y + (look.dropDownDown ? 1 : 0), arrow);
            if (item.drive)
            {
                if (!colors_.driveIcon.isNull())
                    QPainter(&cell).drawImage(item.iconX + down, ToolBarImageY(top, item.height, StatusLineDriveIconSize, look.bodyDown),
                                              colors_.driveIcon);
            }
            else if (images_ != nullptr)
                images_->Draw(cell, MainToolBarButtons[item.tbbe].ImageIndex, item.iconX + down,
                              ToolBarImageY(top, item.height, iconSize, look.bodyDown), grayed, look.checked);
        }
        QPainter(&image).drawImage(item.offset, 0, cell);
    }
    QPainter(this).drawImage(0, 0, image);
}

QtDirectoryLine::QtDirectoryLine(const QtDirectoryLineColors& colors, const QtMenuFontSpec& font,
                                 const QtAccessibleNames& names, QWidget* parent)
    : QWidget(parent),
      colors_(colors),
      text_(font),
      names_(names)
{
    setAttribute(Qt::WA_OpaquePaintEvent);
    driveButton_ = new QtDriveButton(colors, this);
    driveButton_->setObjectName("driveButton");
    zoomGlyphs_ = LoadResourceImage(":/sally/zoom");
    filterGlyph_ = LoadResourceImage(":/sally/filter");
    lockGlyphs_ = LoadResourceImage(":/sally/lock");
    busyGlyphs_ = LoadResourceImage(":/sally/busy");
    historyArrow_ = QtSalSvg::Rasterize(ReadQtResource(":/sally/arrow-down"), colors.buttonText);
    historyArrowHot_ = historyArrow_;
    ellipsisWidth_ = text_.PlainWidth(L"...");
    setMouseTracking(true);
}

void QtDirectoryLine::SetContent(const QtDirectoryLineContent& recording)
{
    recording_ = recording;
    hotItem_ = -1;
    textWidths_ = text_.CumulativeWidths(recording_.text, true);
    sizeWidth_ = recording_.size.empty() ? 0 : text_.PlainWidth(recording_.size);
    Layout();
    update();
}

void QtDirectoryLine::SetActiveCaption(bool active)
{
    if (activeCaption_ != active)
    {
        activeCaption_ = active;
        setProperty("activeCaption", active);
        update();
    }
}

void QtDirectoryLine::SetZoomed(bool zoomed)
{
    if (zoomed_ != zoomed)
    {
        zoomed_ = zoomed;
        update();
    }
}

void QtDirectoryLine::SetHidden(int files, int dirs)
{
    if (recording_.hiddenFiles != files || recording_.hiddenDirs != dirs)
    {
        recording_.hiddenFiles = files;
        recording_.hiddenDirs = dirs;
        setProperty("hiddenFiles", files);
        setProperty("hiddenDirs", dirs);
        Layout();
        update();
    }
}

void QtDirectoryLine::SetHistory(bool shown, const std::wstring& tooltip)
{
    historyTooltip_ = tooltip;
    if (historyShown_ == shown)
        return;
    historyShown_ = shown;
    setProperty("historyShown", shown);
    Layout();
    update();
}

QRect QtDirectoryLine::HistoryAnchor() const
{
    return QRect(mapToGlobal(QPoint(0, 2)), QSize(width(), height() - 4));
}

QRect QtDirectoryLine::FilterAnchor() const
{
    const StatusLineRect& r = items_.hidden;
    if (r.left >= r.right)
        return HistoryAnchor();
    return QRect(mapToGlobal(QPoint(r.left, r.top)), QSize(r.right - r.left, r.bottom - r.top));
}

int QtDirectoryLine::NeededHeight() const
{
    return StatusLineNeededHeight(text_.Metrics().height, true, false);
}

void QtDriveButton::SetIcon(const QImage& icon)
{
    colors_.driveIcon = icon;
    update();
}

void QtDirectoryLine::SetDriveIcon(const QImage& icon)
{
    if (!icon.isNull())
        driveButton_->SetIcon(icon);
}

void QtDirectoryLine::mousePressEvent(QMouseEvent* event)
{
    if (QtMenuPopup::SwallowedPress(event))
        return;
    if (toolTip_ != nullptr && ownsToolTip_)
        toolTip_->SetCurrent(nullptr, 0, {});
    ownsToolTip_ = false;
    if (event->button() == Qt::LeftButton && pressed_)
        pressed_();
    if (event->button() == Qt::LeftButton && historyClicked_ && historyShown_ &&
        event->position().x() >= items_.history.left && event->position().x() < items_.history.right &&
        event->position().y() >= items_.history.top && event->position().y() < items_.history.bottom)
    {
        leftDown_ = false;
        historyClicked_();
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton && lockClicked_ && Within(items_.security, event->position().toPoint()))
    {
        leftDown_ = false;
        event->accept();
        lockClicked_();
        return;
    }
    if (event->button() == Qt::LeftButton && hiddenClicked_ && items_.hidden.left < items_.hidden.right &&
        event->position().x() >= items_.hidden.left && event->position().x() < items_.hidden.right &&
        event->position().y() >= items_.hidden.top && event->position().y() < items_.hidden.bottom)
    {
        leftDown_ = false;
        hiddenClicked_();
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton)
    {
        leftDown_ = true;
        pressPoint_ = event->position().toPoint();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void QtDirectoryLine::mouseReleaseEvent(QMouseEvent* event)
{
    const bool down = leftDown_;
    leftDown_ = false;
    const QPoint at = event->position().toPoint();
    if (event->button() == Qt::LeftButton && down && segmentClicked_ && std::abs(at.x() - pressPoint_.x()) <= 4 &&
        std::abs(at.y() - pressPoint_.y()) <= 4)
    {
        const int hit = SegmentAt(at);
        const std::vector<int> hot = HotTrackItems();
        if (hit >= 0 && hit + 1 < static_cast<int>(hot.size()))
        {
            segmentClicked_(recording_.text.substr(0, static_cast<size_t>(hot[static_cast<size_t>(hit)])));
            return;
        }
        if (hit >= 0 && hit + 1 == static_cast<int>(hot.size()) && changeDirectory_)
        {
            changeDirectory_();
            return;
        }
    }
    if (event->button() == Qt::LeftButton && down && zoomClicked_ && std::abs(at.x() - pressPoint_.x()) <= 4 &&
        std::abs(at.y() - pressPoint_.y()) <= 4 && hotZoom_)
    {
        zoomClicked_();
        return;
    }
    if (event->button() == Qt::LeftButton && down && sizeClicked_ && std::abs(at.x() - pressPoint_.x()) <= 4 &&
        std::abs(at.y() - pressPoint_.y()) <= 4 && hotSize_)
    {
        sizeClicked_();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

namespace
{
}

void QtDirectoryLine::mouseMoveEvent(QMouseEvent* event)
{
    const QPoint at = event->position().toPoint();
    const int distance = QApplication::startDragDistance();
    const int hit = leftDown_ ? SegmentAt(pressPoint_) : -1;
    const std::vector<int> hot = hit >= 0 ? HotTrackItems() : std::vector<int>();
    if ((event->buttons() & Qt::LeftButton) && hit >= 0 && hit < static_cast<int>(hot.size()) &&
        (std::abs(at.x() - pressPoint_.x()) > distance || std::abs(at.y() - pressPoint_.y()) > distance))
    {
        const std::wstring path = recording_.text.substr(0, static_cast<size_t>(hot[static_cast<size_t>(hit)]));
        leftDown_ = false;
        auto* data = new QMimeData;
        data->setText(QString::fromStdWString(path));
        auto* drag = new QDrag(this);
        drag->setMimeData(data);
        drag->exec(Qt::CopyAction);
        Hover(QPoint(-1, -1), false);
        return;
    }
    Hover(at, event->buttons() != Qt::NoButton);
    QWidget::mouseMoveEvent(event);
}

void QtDirectoryLine::leaveEvent(QEvent* event)
{
    Unhover();
    QWidget::leaveEvent(event);
}

void QtDirectoryLine::Hover(const QPoint& p, bool buttons)
{
    const StatusLineItemsLayout& l = items_;
    const bool inText = recording_.textAssigned && Within(l.text, p);
    const bool inSize = Within(l.size, p), inZoom = Within(l.zoom, p), inHidden = Within(l.hidden, p);
    const bool inHistory = historyShown_ && Within(l.history, p), inLock = Within(l.security, p);
    unsigned id = inText ? 4 : 0;
    if (inLock)
        id = 8;
    if (Within(l.throbber, p))
        id = 9;
    if (inHistory)
        id = 5;
    if (inSize)
        id = 6;
    if (inZoom)
        id = 7;
    if (inHidden)
        id = 3;
    if (buttons)
        id = 0;
    if (toolTip_ != nullptr && (id != 0 || ownsToolTip_))
    {
        toolTip_->SetCurrent(id != 0 ? this : nullptr, id, [this](unsigned which) { return ToolTipText(which); });
        ownsToolTip_ = id != 0;
    }
    const int newItem = inText ? SegmentAt(p) : -1;
    if (newItem != hotItem_ || inSize != hotSize_ || inZoom != hotZoom_ || inHidden != hotHidden_ || inHistory != hotHistory_ ||
        inLock != hotLock_)
    {
        hotItem_ = newItem;
        hotSize_ = inSize;
        hotZoom_ = inZoom;
        hotHidden_ = inHidden;
        hotLock_ = inLock;
        hotHistory_ = inHistory;
        setProperty("hotItem", hotItem_);
        setProperty("hot", QString(hotHistory_ ? "history" : hotSize_ ? "size" : hotZoom_ ? "zoom" : hotHidden_ ? "hidden" : hotItem_ >= 0 ? "path" : ""));
        update();
    }
}

void QtDirectoryLine::Unhover()
{
    if (toolTip_ != nullptr && ownsToolTip_)
        toolTip_->SetCurrent(nullptr, 0, {});
    ownsToolTip_ = false;
    if (hotItem_ != -1 || hotSize_ || hotZoom_ || hotHidden_ || hotHistory_ || hotLock_)
    {
        hotItem_ = -1;
        hotSize_ = hotZoom_ = hotHidden_ = hotHistory_ = hotLock_ = false;
        setProperty("hotItem", -1);
        setProperty("hot", QString());
        update();
    }
}

std::wstring QtDirectoryLine::ToolTipText(unsigned id) const
{
    switch (id)
    {
    case 3:
        return ExpandPluralCountsW(recording_.hiddenFiles, recording_.hiddenDirs, names_.hiddenFiles.c_str(),
                                   names_.hiddenDirs.c_str(), names_.hiddenBoth.c_str());
    case 4:
        return items_.wholeTextVisible ? names_.trimDragPath : recording_.text;
    case 5:
        return historyTooltip_;
    case 6:
        return names_.freeSpaceTooltip;
    case 7:
        return names_.zoomTooltip;
    case 8:
        return lockTooltip_;
    case 9:
        return busyTooltip_;
    default:
        return std::wstring();
    }
}

void QtDirectoryLine::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && pressed_)
        pressed_();
    const QPoint at = event->position().toPoint();
    const bool onSymbol = Within(items_.size, at) || Within(items_.zoom, at) || Within(items_.hidden, at) ||
                          (historyShown_ && Within(items_.history, at));
    if (event->button() == Qt::LeftButton && changeDirectory_ && !onSymbol)
    {
        leftDown_ = false;
        changeDirectory_();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

void QtDirectoryLine::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    driveButton_->setGeometry(0, 0, driveButton_->ToolBarWidth(), height());
    Layout();
}

void QtDirectoryLine::ToolBarChanged()
{
    driveButton_->setGeometry(0, 0, driveButton_->ToolBarWidth(), height());
    Layout();
    update();
}

namespace
{
constexpr int LockWidth = 8, LockHeight = 13;
constexpr int BusySize = 12, BusyFrames = 36, BusyFrameMs = 30;

void PaintSign(QImage& target, const QImage& glyphs, int frame, int width, int height, const StatusLineRect& cell, int lift, const QColor& ink)
{
    const int columns = std::max(1, glyphs.width() / width);
    const QImage source = glyphs.copy(frame % columns * width, frame / columns * height, width, height).convertToFormat(QImage::Format_ARGB32);
    QImage sign(width, height, QImage::Format_ARGB32);
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++)
            sign.setPixel(x, y, qRgba(ink.red(), ink.green(), ink.blue(), 255 - qBlue(source.pixel(x, y))));
    QPainter(&target).drawImage((cell.left + cell.right) / 2 - width / 2, (cell.top + cell.bottom) / 2 - height / 2 - lift, sign);
}
}

void QtDirectoryLine::SetLock(Lock lock, const std::wstring& tooltip)
{
    lock_ = lock;
    lockTooltip_ = tooltip;
    setProperty("lockTooltip", QString::fromStdWString(tooltip));
    setProperty("lock", QString(lock == Lock::Closed ? "closed" : lock == Lock::Open ? "open" : ""));
    Layout();
    update();
}

int QtDirectoryLine::StartBusy(const std::wstring& tooltip, int delay)
{
    static int numbers = 0;
    if (busyTimer_ == nullptr)
    {
        busyTimer_ = new QTimer(this);
        connect(busyTimer_, &QTimer::timeout, this, [this] {
            const bool first = busyFrame_ < 0;
            busyFrame_ = (busyFrame_ + 1) % BusyFrames;
            busyTimer_->start(BusyFrameMs);
            if (first)
            {
                setProperty("busy", true);
                Layout();
            }
            update();
        });
    }
    busyTooltip_ = tooltip;
    if (busyFrame_ < 0)
        busyTimer_->start(std::max(0, delay));
    return busyNumber_ = numbers++;
}

bool QtDirectoryLine::StopBusy(int number)
{
    if (busyNumber_ == -1 || number != busyNumber_)
        return false;
    busyTimer_->stop();
    busyNumber_ = busyFrame_ = -1;
    setProperty("busy", false);
    Layout();
    update();
    return true;
}

void QtDirectoryLine::ClearSigns()
{
    StopBusy(busyNumber_);
    if (lock_ != Lock::None)
        SetLock(Lock::None, {});
}

void QtDirectoryLine::Layout()
{
    StatusLineItemsInput in;
    in.area = {driveButton_->ToolBarWidth() + 1, 0, width(), height()};
    in.directoryLine = true;
    in.captionShown = colors_.captionShown;
    in.fontHeight = text_.Metrics().height;
    in.zoom = colors_.zoomShown;
    in.history = historyShown_;
    in.historyWidth = historyArrow_.width();
    in.hidden = recording_.hiddenFiles != 0 || recording_.hiddenDirs != 0;
    in.throbber = busyFrame_ >= 0;
    in.throbberWidth = BusySize;
    in.security = lock_ != Lock::None;
    in.lockWidth = LockWidth;
    in.size = !recording_.size.empty();
    in.sizeWidth = sizeWidth_;
    in.textAssigned = recording_.textAssigned;
    in.textLength = static_cast<int>(recording_.text.size());
    in.textWidthBefore = [this](int chars) {
        if (chars <= 0 || textWidths_.empty())
            return 0;
        return textWidths_[static_cast<size_t>(std::min<int>(chars, static_cast<int>(textWidths_.size())) - 1)];
    };
    in.ellipsisWidth = ellipsisWidth_;
    const std::vector<int> hot = HotTrackItems();
    in.hotTrackItems = static_cast<int>(hot.size());
    if (!hot.empty())
    {
        in.rootChars = hot.front();
        in.rootPixels = in.textWidthBefore(hot.front());
    }
    items_ = ComputeStatusLineItems(in);
    const StatusLineRect& hidden = items_.hidden;
    setProperty("hiddenRect", hidden.left < hidden.right
                                  ? QString("%1,%2,%3,%4").arg(hidden.left).arg(hidden.top).arg(hidden.right).arg(hidden.bottom)
                                  : QString());
    const StatusLineRect& lock = items_.security;
    setProperty("lockRect", lock.left < lock.right ? QString("%1,%2,%3,%4").arg(lock.left).arg(lock.top).arg(lock.right).arg(lock.bottom) : QString());
    QStringList segments;
    for (size_t i = 0; i < hot.size(); i++)
    {
        int from = -1, to = -1;
        for (int x = items_.text.left; x < items_.text.right; x++)
            if (SegmentAt(QPoint(x, (items_.text.top + items_.text.bottom) / 2)) == static_cast<int>(i))
            {
                if (from == -1)
                    from = x;
                to = x + 1;
            }
        segments << QString("%1,%2").arg(from).arg(to);
    }
    setProperty("segments", segments.join(QLatin1Char(';')));
    const bool cutAfterRoot = !items_.truncateEnd && items_.ellipsedChars > 0 && !hot.empty();
    const int dots = items_.text.left + in.textWidthBefore(in.rootChars);
    setProperty("ellipsis", cutAfterRoot ? QString("%1,%2").arg(dots).arg(dots + ellipsisWidth_) : QString());
}

std::vector<int> QtDirectoryLine::HotTrackItems() const
{
    if (!recording_.textAssigned)
        return {};
    if (!recording_.parts.empty())
        return recording_.parts;
    const int length = static_cast<int>(recording_.text.size());
    const int pathLen = recording_.pathChars >= 0 ? std::min(recording_.pathChars, length) : length;
    return DirectoryLineDiskHotTrackItems(recording_.text, pathLen, recording_.rootChars, recording_.flavor);
}

int QtDirectoryLine::SegmentAt(const QPoint& p) const
{
    const StatusLineItemsLayout& l = items_;
    if (!recording_.textAssigned || p.x() < l.text.left || p.x() >= l.text.right || p.y() < l.text.top ||
        p.y() >= l.text.bottom)
        return -1;
    std::vector<StatusLineHotTrackItem> items;
    for (int end : HotTrackItems())
    {
        const int pixels = end <= 0 || textWidths_.empty()
                               ? 0
                               : textWidths_[static_cast<size_t>(std::min<int>(end, static_cast<int>(textWidths_.size())) - 1)];
        items.push_back({0, pixels});
    }
    return StatusLineHotTrackItemAt(items, p.x() - l.text.left, l.ellipsedWidth, ellipsisWidth_);
}

std::wstring QtDirectoryLine::HotTextAt(const QPoint& p) const
{
    const int hit = SegmentAt(p);
    const std::vector<int> hot = HotTrackItems();
    if (hit < 0 || hit >= static_cast<int>(hot.size()))
        return std::wstring();
    return recording_.text.substr(0, static_cast<size_t>(hot[static_cast<size_t>(hit)]));
}

void QtDirectoryLine::FlashText()
{
    const unsigned generation = ++flashGeneration_;
    flashText_ = true;
    setProperty("flashing", true);
    update();
    QTimer::singleShot(100, this, [this, generation] {
        if (generation != flashGeneration_)
            return;
        flashText_ = false;
        setProperty("flashing", false);
        update();
    });
}

void QtDirectoryLine::dragEnterEvent(QDragEnterEvent* event)
{
    if (event->source() != this && drop_ && drop_(event->mimeData(), false))
    {
        event->setDropAction(Qt::CopyAction);
        event->accept();
    }
    else
        event->ignore();
}

void QtDirectoryLine::dragMoveEvent(QDragMoveEvent* event)
{
    if (drop_ && drop_(event->mimeData(), false))
    {
        event->setDropAction(Qt::CopyAction);
        event->accept();
    }
    else
        event->ignore();
}

void QtDirectoryLine::dropEvent(QDropEvent* event)
{
    if (drop_ && drop_(event->mimeData(), true))
    {
        event->setDropAction(Qt::CopyAction);
        event->accept();
    }
    else
        event->ignore();
}

void QtDirectoryLine::paintEvent(QPaintEvent* event)
{
    (void)event;
    QImage image = MakePaintImage(size(), devicePixelRatioF());
    image.fill(colors_.face);
    const DirectoryLineCaption caption =
        ComputeDirectoryLineCaption({driveButton_->ToolBarWidth() + 1, 0, width(), height()});
    if (colors_.captionShown)
        SunkenFrame(image, caption.frame, colors_.frameShadow, colors_.frameHighlight);
    const QColor background = ToQColor(activeCaption_ ? colors_.caption.ActiveBk : colors_.caption.InactiveBk);
    const QColor text = ToQColor(activeCaption_ ? colors_.caption.ActiveText : colors_.caption.InactiveText);
    const QColor hotText = ToQColor(colors_.captionShown || colors_.dark ? StatusLineHotText(colors_.caption, activeCaption_, colors_.dark)
                                                                        : colors_.hotPanel);
    if (colors_.captionShown)
        FillArea(image, caption.fill, background);

    if (recording_.textAssigned)
    {
        const StatusLineItemsLayout& l = items_;
        const int textLength = static_cast<int>(recording_.text.size());
        auto before = [this](int chars) {
            if (chars <= 0 || textWidths_.empty())
                return 0;
            return textWidths_[static_cast<size_t>(std::min<int>(chars, static_cast<int>(textWidths_.size())) - 1)];
        };
        if (l.text.right > l.text.left)
        {
            const std::vector<int> hot = HotTrackItems();
            const int rootChars = hot.empty() ? 0 : hot.front();
            const auto pieces = PathTextRuns(
                StatusLineTextPieces(l, textLength, rootChars, nullptr, before, ellipsisWidth_), recording_.text, before);
            auto drawPath = [&](QImage& target, const QColor& ink) {
                QtDrawPathText(text_, target, l.text.left, l.textY, recording_.text, pieces, ink);
            };
            const bool hasHotItem = hotItem_ >= 0 && hotItem_ < static_cast<int>(hot.size());
            QImage highlighted;
            if (hasHotItem)
            {
                highlighted = image.copy();
                drawPath(highlighted, hotText);
            }
            drawPath(image, flashText_ ? hotText : text);
            if (hasHotItem && hot[static_cast<size_t>(hotItem_)] >= textLength)
            {
                image = std::move(highlighted);
            }
            else if (hasHotItem)
            {
                const StatusLineHotItem hotItem{0, hot[static_cast<size_t>(hotItem_)], 0};
                QPainter painter(&image);
                for (const StatusLineTextPiece& piece :
                     StatusLineTextPieces(l, textLength, rootChars, &hotItem, before, ellipsisWidth_))
                {
                    if (!piece.hot)
                        continue;
                    const int span = piece.ellipsis ? ellipsisWidth_ : before(piece.from + piece.count) - before(piece.from);
                    const int left = piece.x == 0 ? caption.fill.left : l.text.left + piece.x;
                    const QRect area(left, l.text.top, l.text.left + piece.x + span - left, l.text.bottom - l.text.top);
                    const QRect clipped = area.intersected(QRect(caption.fill.left, l.text.top,
                                                               l.text.right - caption.fill.left, l.text.bottom - l.text.top));
                    BlitLogicalImage(painter, clipped, highlighted, clipped);
                }
            }
        }
        if (l.zoom.left < l.zoom.right)
        {
            PaintSymbol(image, zoomGlyphs_, zoomed_ ? StatusLineZoomWidth : 0, StatusLineZoomWidth,
                        StatusLineZoomHeight, l.zoom, hotZoom_ ? hotText : text, background);
        }
        if (l.size.left < l.size.right)
        {
            text_.DrawPlain(image, l.size.left, l.textY, recording_.size, hotSize_ ? hotText : text);
        }
        if (l.history.left < l.history.right)
            QtSalSvg::Blend(image, l.history.left, l.history.top + (l.history.bottom - l.history.top - historyArrow_.height()) / 2,
                            hotHistory_ ? historyArrowHot_ : historyArrow_);
        if (l.security.left < l.security.right)
            PaintSign(image, lockGlyphs_, lock_ == Lock::Closed ? 1 : 0, LockWidth, LockHeight, l.security, 1, hotLock_ ? hotText : text);
        if (l.throbber.left < l.throbber.right)
            PaintSign(image, busyGlyphs_, std::max(0, busyFrame_), BusySize, BusySize, l.throbber, 0, text);
        if (l.hidden.left < l.hidden.right)
        {
            PaintSymbol(image, filterGlyph_, 0, StatusLineFilterWidth, 8, l.hidden, hotHidden_ ? hotText : text, background);
        }
    }
    QPainter(this).drawImage(0, 0, image);
}

SalAccessibleNode QtDirectoryLine::AccessibleSelf() const
{
    return AccessibleDirectoryLine(names_.directoryLine, recording_.textAssigned ? recording_.text : std::wstring(),
                                   {0, 0, width(), height()});
}

int QtDirectoryLine::AccessibleChildCount() const
{
    return (items_.size.left < items_.size.right ? 1 : 0) + (items_.zoom.left < items_.zoom.right ? 1 : 0) + (items_.history.left < items_.history.right ? 1 : 0);
}

SalAccessibleNode QtDirectoryLine::AccessibleChild(int index) const
{
    auto rect = [](const StatusLineRect& r) { return SalAccessibleRect{r.left, r.top, r.right, r.bottom}; };
    if (index == 0 && items_.size.left < items_.size.right)
        return AccessibleTooltipButton(names_.freeSpaceTooltip, recording_.size, names_.press, rect(items_.size));
    if (items_.size.left < items_.size.right)
        --index;
    if (index == 0 && items_.history.left < items_.history.right)
        return AccessibleTooltipButton(historyTooltip_, std::wstring(), names_.press, rect(items_.history));
    return AccessibleTooltipButton(names_.zoomTooltip, std::wstring(), names_.press, rect(items_.zoom));
}

bool QtDirectoryLine::AccessibleDoDefaultAction(int index)
{
    if (items_.size.left < items_.size.right)
        --index;
    if (index == 0 && items_.history.left < items_.history.right && historyClicked_)
    {
        if (pressed_)
            pressed_();
        historyClicked_();
        return true;
    }
    return false;
}

QtInformationLine::QtInformationLine(const QtDirectoryLineColors& colors, const QtMenuFontSpec& font,
                                     const std::wstring& name, QWidget* parent)
    : QWidget(parent),
      colors_(colors),
      text_(font),
      name_(name)
{
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMouseTracking(true);
    setProperty("hot", QString());
    ellipsisWidth_ = text_.PlainWidth(L"...");
}

void QtInformationLine::SetText(const std::wstring& text, bool assigned,
                                const std::vector<sally::unicode::WideTextRange>& hotRanges)
{
    hotRanges_ = assigned ? hotRanges : std::vector<sally::unicode::WideTextRange>();
    hot_ = -1;
    setProperty("hot", QString());
    const std::wstring shown = NameDisplayText(text, text_.IsValid() && text_.MissingGlyphs(NameControlPictures()) == 0);
    setProperty("text", QString::fromStdWString(assigned ? shown : std::wstring()));
    textValue_ = shown;
    assigned_ = assigned;
    textWidths_ = text_.CumulativeWidths(shown, true);
    update();
}

int QtInformationLine::NeededHeight() const
{
    return StatusLineNeededHeight(text_.Metrics().height, false, true);
}

void QtInformationLine::paintEvent(QPaintEvent* event)
{
    (void)event;
    const int w = width(), h = height();
    if (w <= 0 || h <= 0)
        return;
    const qreal dpr = devicePixelRatioF();
    QImage image = MakePaintImage(size(), dpr);
    image.fill(colors_.face);
    {
        QPainter painter(&image);
        painter.fillRect(0, 0, 1, h, colors_.frameShadow);
        painter.fillRect(w - 1, 0, 1, h, colors_.frameHighlight);
        painter.fillRect(0, h - 1, w, 1, colors_.frameHighlight);
    }
    QImage content = MakePaintImage(w, h, dpr);
    content.fill(colors_.face);
    if (assigned_)
    {
        const StatusLineItemsLayout l = Layout();
        if (l.text.right > l.text.left)
        {
            text_.DrawPlain(content, l.text.left, l.textY, textValue_.substr(0, static_cast<size_t>(l.visibleChars)),
                            colors_.infoText);
            if (l.visibleChars < static_cast<int>(textValue_.size()))
                text_.DrawPlain(content, l.text.left + WidthBefore(l.visibleChars), l.textY, L"...", colors_.infoText);
        }
    }
    const StatusLineContentCopy copy = ComputeStatusLineContentCopy(w, h, true, 0);
    if (copy.width > 0 && copy.height > 0)
    {
        QPainter painter(&image);
        BlitLogicalImage(painter, QRect(copy.destinationX, 0, copy.width, copy.height), content,
                         QRect(copy.sourceX, 0, copy.width, copy.height));
    }
    QPainter(this).drawImage(0, 0, image);
}

int QtInformationLine::WidthBefore(int chars) const
{
    if (chars <= 0 || textWidths_.empty())
        return 0;
    return textWidths_[static_cast<size_t>(std::min<int>(chars, static_cast<int>(textWidths_.size())) - 1)];
}

StatusLineItemsLayout QtInformationLine::Layout() const
{
    StatusLineItemsInput in;
    in.area = {0, 0, width(), height() - 1};
    in.directoryLine = false;
    in.captionShown = true;
    in.fontHeight = text_.Metrics().height;
    in.textAssigned = true;
    in.textLength = static_cast<int>(textValue_.size());
    in.textWidthBefore = [this](int chars) { return WidthBefore(chars); };
    in.ellipsisWidth = ellipsisWidth_;
    return ComputeStatusLineItems(in);
}

void QtInformationLine::SetHot(int index)
{
    if (index == hot_)
        return;
    hot_ = index;
    setProperty("hot", QString::fromStdWString(HotText()));
}

std::wstring QtInformationLine::HotText() const
{
    if (hot_ < 0 || hot_ >= static_cast<int>(hotRanges_.size()))
        return std::wstring();
    const auto& r = hotRanges_[static_cast<size_t>(hot_)];
    if (r.Offset > textValue_.size())
        return std::wstring();
    return textValue_.substr(r.Offset, r.Length);
}

void QtInformationLine::mouseMoveEvent(QMouseEvent* event)
{
    int index = -1;
    if (assigned_)
    {
        const StatusLineItemsLayout l = Layout();
        const int x = event->position().toPoint().x() - l.text.left;
        for (size_t i = 0; i < hotRanges_.size() && index < 0; ++i)
        {
            const int offset = static_cast<int>(hotRanges_[i].Offset);
            const int end = offset + static_cast<int>(hotRanges_[i].Length);
            if (end > l.visibleChars)
                continue;
            if (x >= WidthBefore(offset) && x < WidthBefore(end))
                index = static_cast<int>(i);
        }
    }
    SetHot(index);
    QWidget::mouseMoveEvent(event);
}

void QtInformationLine::leaveEvent(QEvent* event)
{
    SetHot(-1);
    QWidget::leaveEvent(event);
}

SalAccessibleNode QtInformationLine::AccessibleSelf() const
{
    return AccessibleInformationLine(name_, assigned_ ? textValue_ : std::wstring(), {0, 0, width(), height()});
}
}
