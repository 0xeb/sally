// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

class QDragEnterEvent;
class QDragMoveEvent;
class QDropEvent;
class QMimeData;

#include "QtMainClientSpec.h"
#include "common/ui/AccessibleSpec.h"
#include "common/ui/MainFramePalette.h"
#include "common/ui/StatusLineLayout.h"
#include "common/ui/StatusLinePalette.h"
#include "QtMainToolBar.h"
#include "../platform/QtGdiText.h"

#include <QColor>
#include <QImage>
#include <QWidget>

#include <functional>
#include <memory>
#include <string>

class QPaintEvent;
class QResizeEvent;

namespace sally::qt
{
struct QtMenuFontSpec;

struct QtDirectoryLineColors
{
    QColor face;
    QColor frameShadow;
    QColor frameHighlight;
    StatusLineCaptionColors caption;
    bool captionShown = true;
    bool zoomShown = true;
    SalRgb hotPanel{};
    SalRgb buttonText;
    bool dark = false;
    QColor infoText;
    QImage driveIcon;
    QtToolBarColors toolBar;

    static QtDirectoryLineColors For(const MainFramePaletteColors& system, const MainFramePaletteColors& dark,
                                     const StatusLineCaptionColors& caption, SalRgb buttonText, bool darkTheme);
};

class QtDriveButton final : public QWidget
{
public:
    QtDriveButton(const QtDirectoryLineColors& colors, QWidget* parent);

    static int NeededWidth();
    int ToolBarWidth() const;
    void SetToolBar(MainToolBarKind kind, std::shared_ptr<const QtToolBarImages> images, std::vector<std::wstring> tooltips);
    void SetButtons(const std::wstring& buttons);
    const std::wstring& Buttons() const { return buttons_; }
    MainToolBarKind Kind() const { return kind_; }
    bool HasDrive() const;
    void SetCommand(std::function<void(int tbbe, unsigned id)> command) { command_ = std::move(command); }
    void SetItemDropDown(std::function<void(int tbbe, const QRect& global)> dropDown) { itemDropDown_ = std::move(dropDown); }
    void SetItemPressed(int item);
    void SetItemEnabled(int tbbe, bool enabled);
    void SetItemChecked(int tbbe, bool checked);
    void SetCustomizing(bool customizing);
    void SetCustomize(std::function<void()> customize) { customize_ = std::move(customize); }
    void SetDropDown(std::function<void(const QRect& global)> dropDown) { dropDown_ = std::move(dropDown); }
    void SetPressed(bool pressed);
    void SetIcon(const QImage& icon);
    bool Drop(const QRect& hidden = QRect());
    void SetToolTip(QtToolTip* toolTip, const std::wstring& text)
    {
        hover_.SetToolTip(toolTip);
        toolTipText_ = text;
    }

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    struct Item
    {
        int tbbe = -1;
        unsigned id = 0;
        int offset = 0, width = 0, height = 0;
        int iconX = 0, innerX = 0, outerX = 0;
        bool innerDrop = false, outerDrop = false;
        bool grayed = false;
        bool checked = false;
        bool drive = false;
    };
    void Layout();
    int ItemAt(const QPoint& p) const;
    void PublishStates();
    int DriveItem() const;
    std::wstring ItemToolTip(unsigned item) const;

    QtDirectoryLineColors colors_;
    QImage arrow_, arrowGrayed_;
    QtToolBarHover hover_;
    std::wstring toolTipText_;
    std::function<void(const QRect&)> dropDown_;
    bool pressed_ = false;
    MainToolBarKind kind_ = MainToolBarKind::Left;
    std::wstring buttons_;
    std::vector<Item> items_;
    std::shared_ptr<const QtToolBarImages> images_;
    std::vector<std::wstring> tooltips_;
    std::function<void(int, unsigned)> command_;
    std::function<void(int, const QRect&)> itemDropDown_;
    std::function<void()> customize_;
    int itemPressed_ = -1;
    bool customizing_ = false;
};

class QtInformationLine final : public QWidget, public SalAccessibleProvider
{
public:
    QtInformationLine(const QtDirectoryLineColors& colors, const QtMenuFontSpec& font, const std::wstring& name,
                      QWidget* parent);
    void SetText(const std::wstring& text, bool assigned,
                 const std::vector<sally::unicode::WideTextRange>& hotRanges = {});
    int NeededHeight() const;
    std::wstring HotText() const;

    SalAccessibleNode AccessibleSelf() const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    StatusLineItemsLayout Layout() const;
    int WidthBefore(int chars) const;
    void SetHot(int index);

    QtDirectoryLineColors colors_;
    QtGdiText text_;
    std::wstring name_;
    std::wstring textValue_;
    bool assigned_ = false;
    std::vector<int> textWidths_;
    int ellipsisWidth_ = 0;
    std::vector<sally::unicode::WideTextRange> hotRanges_;
    int hot_ = -1;
};

class QtDirectoryLine final : public QWidget, public SalAccessibleProvider
{
public:
    QtDirectoryLine(const QtDirectoryLineColors& colors, const QtMenuFontSpec& font, const QtAccessibleNames& names,
                    QWidget* parent);

    void SetContent(const QtDirectoryLineContent& recording);
    const QtDirectoryLineContent& Content() const { return recording_; }
    QtDriveButton* DriveButton() const { return driveButton_; }
    void ToolBarChanged();
    void SetActiveCaption(bool active);
    void SetZoomed(bool zoomed);
    void FlashText();
    void SetHidden(int files, int dirs);
    void SetHistory(bool shown, const std::wstring& tooltip);
    enum class Lock
    {
        None,
        Open,
        Closed
    };
    void SetLock(Lock lock, const std::wstring& tooltip);
    void SetLockClicked(std::function<void()> clicked) { lockClicked_ = std::move(clicked); }
    int StartBusy(const std::wstring& tooltip, int delay);
    bool StopBusy(int number);
    void ClearSigns();
    void SetHistoryClicked(std::function<void()> clicked) { historyClicked_ = std::move(clicked); }
    QRect HistoryAnchor() const;
    bool ActiveCaption() const { return activeCaption_; }
    int NeededHeight() const;
    const StatusLineItemsLayout& Items() const { return items_; }

    SalAccessibleNode AccessibleSelf() const override;
    int AccessibleChildCount() const override;
    SalAccessibleNode AccessibleChild(int index) const override;
    bool AccessibleDoDefaultAction(int index) override;
    void SetPressed(std::function<void()> pressed) { pressed_ = std::move(pressed); }
    void SetSegmentClicked(std::function<void(const std::wstring& path)> clicked) { segmentClicked_ = std::move(clicked); }
    void SetZoomClicked(std::function<void()> clicked) { zoomClicked_ = std::move(clicked); }
    void SetSizeClicked(std::function<void()> clicked) { sizeClicked_ = std::move(clicked); }
    void SetChangeDirectory(std::function<void()> change) { changeDirectory_ = std::move(change); }
    void SetHiddenClicked(std::function<void()> clicked) { hiddenClicked_ = std::move(clicked); }
    void SetDrop(std::function<bool(const QMimeData* data, bool drop)> drop)
    {
        drop_ = std::move(drop);
        setAcceptDrops(true);
    }
    QRect FilterAnchor() const;
    std::wstring HotTextAt(const QPoint& p) const;
    void SetToolTip(QtToolTip* toolTip) { toolTip_ = toolTip; }
    void SetDriveIcon(const QImage& icon);
    QColor Face() const { return colors_.face; }

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    std::function<bool(const QMimeData*, bool)> drop_;
    std::function<void()> pressed_;
    std::function<void(const std::wstring&)> segmentClicked_;
    std::function<void()> zoomClicked_;
    std::function<void()> sizeClicked_;
    std::function<void()> changeDirectory_;
    std::function<void()> historyClicked_;
    std::function<void()> hiddenClicked_;
    bool historyShown_ = false, hotHistory_ = false;
    std::wstring historyTooltip_;
    QImage historyArrow_, historyArrowHot_;
    QtToolTip* toolTip_ = nullptr;
    int hotItem_ = -1;
    bool flashText_ = false;
    unsigned flashGeneration_ = 0;
    bool hotSize_ = false, hotZoom_ = false, hotHidden_ = false, hotLock_ = false;
    Lock lock_ = Lock::None;
    std::wstring lockTooltip_, busyTooltip_;
    std::function<void()> lockClicked_;
    QImage lockGlyphs_, busyGlyphs_;
    class QTimer* busyTimer_ = nullptr;
    int busyNumber_ = -1, busyFrame_ = -1;
    bool ownsToolTip_ = false;
    void Hover(const QPoint& p, bool buttons);
    void Unhover();
    std::wstring ToolTipText(unsigned id) const;
    QPoint pressPoint_;
    bool leftDown_ = false;
    void Layout();
    std::vector<int> HotTrackItems() const;
    int SegmentAt(const QPoint& p) const;

    QtDirectoryLineColors colors_;
    QtGdiText text_;
    QtAccessibleNames names_;
    QtDriveButton* driveButton_ = nullptr;
    QtDirectoryLineContent recording_;
    std::vector<int> textWidths_;
    int ellipsisWidth_ = 0;
    int sizeWidth_ = 0;
    bool activeCaption_ = false;
    bool zoomed_ = false;
    StatusLineItemsLayout items_;
    QImage zoomGlyphs_;
    QImage filterGlyph_;
};
}
