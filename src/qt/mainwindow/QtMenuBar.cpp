// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtMenuBar.h"
#include "../platform/QtDpiImage.h"
#include "../dialogs/QtModality.h"

#include "../platform/QtShellIcons.h"

#include "texts.rh2"

#include <QColor>
#include <QImage>
#include <QApplication>
#include <QGuiApplication>
#include <QWindow>
#include <QScreen>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QTimer>
#include <QPainter>
#include <QPointer>

#include <cstring>
#include <utility>

namespace sally::qt
{
namespace
{
QColor ToQColor(const SalRgb& rgb)
{
    return QColor(rgb.R, rgb.G, rgb.B);
}
}

const std::vector<std::uint32_t>& QtMenuBar::TopLevelLabelIds()
{
    static const std::vector<std::uint32_t> ids = {IDS_MENU_LEFT, IDS_MENU_FILES, IDS_MENU_EDIT,  IDS_MENU_CMD,
                                                   IDS_MENU_PLG,  IDS_MENU_OPT,   IDS_MENU_RIGHT, IDS_MENU_HELP};
    return ids;
}

QtMenuBar::QtMenuBar(const std::vector<std::wstring>& labels, const QtMenuFontSpec& font, bool keyboardCues,
                     const MenuBarPaletteColors& palette, QWidget* parent)
    : QWidget(parent),
      text_(font),
      font_(font),
      keyboardCues_(keyboardCues),
      palette_(palette)
{
    setAttribute(Qt::WA_OpaquePaintEvent);
    qApp->installEventFilter(this);
    QObject::connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        QtMenuTrace(QString("application state %1 (loop %2, popup %3)").arg(state).arg(loop_).arg(popup_ != nullptr));
        if (!window()->isVisible())
            return;
        if (state != Qt::ApplicationActive && !foreignWindow_ && (loop_ || popup_ != nullptr))
            ExitLoop();
    });
    menuEndingWatch_ = QtWatchMenuEndingMessages([this](const char* message, unsigned long long wParam) {
        QtMenuTrace(QString("%1 %2").arg(message).arg(wParam));
        const bool cancel = std::strcmp(message, "WM_CANCELMODE") == 0 ||
                            (!foreignWindow_ && std::strcmp(message, "WM_ACTIVATEAPP") == 0 && wParam == 0);
        if (cancel && (loop_ || popup_ != nullptr))
            QTimer::singleShot(0, this, [this] {
                if ((loop_ || popup_ != nullptr) && window()->isVisible())
                    ExitLoop();
            });
    });
    QObject::connect(qApp, &QGuiApplication::focusWindowChanged, this, [this](QWindow* focus) {
        QtMenuTrace(QString("focus window %1").arg(focus != nullptr ? focus->objectName() + " " + focus->title() : "none"));
        if (!window()->isVisible())
            return;
        if (focus == nullptr && !foreignWindow_ && (loop_ || popup_ != nullptr))
            ExitLoop();
    });
    for (const std::wstring& label : labels)
    {
        Item item;
        const size_t tab = label.find(L'\t');
        item.label = tab == std::wstring::npos ? label : label.substr(0, tab);
        item.textWidth = text_.TextWidth(item.label);
        items_.push_back(item);
    }
}

QtMenuBar::~QtMenuBar() = default;

int QtMenuBar::NeededHeight() const
{
    return MenuBarHeight(text_.Metrics().height);
}

int QtMenuBar::NeededHeight(const QtMenuFontSpec& font) { return MenuBarHeight(QtGdiText(font).Metrics().height); }

std::vector<QRect> QtMenuBar::ItemRects(const QtMenuFontSpec& font, const std::vector<std::wstring>& labels)
{
    const QtGdiText text(font);
    const int height = MenuBarHeight(text.Metrics().height);
    std::vector<QRect> rects;
    int x = 0;
    for (const std::wstring& label : labels)
    {
        const int w = MenuBarItemWidth(text.TextWidth(label.substr(0, label.find(L'\t'))));
        rects.emplace_back(x, 1, w, height - 2);
        x += w;
    }
    return rects;
}

SalAccessibleNode QtMenuBar::AccessibleSelf() const
{
    return AccessibleMenuBar(accessibleName_, {0, 0, width(), height()});
}

int QtMenuBar::AccessibleChildCount() const
{
    return static_cast<int>(items_.size());
}

SalAccessibleNode QtMenuBar::AccessibleChild(int index) const
{
    const QRect r = ItemRects()[static_cast<size_t>(index)];
    return AccessibleMenuItem(items_[static_cast<size_t>(index)].label, openAction_,
                              {r.left(), r.top(), r.left() + r.width(), r.top() + r.height()},
                              hot_ == index && popup_ == nullptr, hot_ == index && popup_ != nullptr);
}

std::vector<QRect> QtMenuBar::ItemRects() const
{
    std::vector<QRect> rects;
    int x = 0;
    for (const Item& item : items_)
    {
        const int w = MenuBarItemWidth(item.textWidth);
        rects.emplace_back(x, 1, w, height() - 2);
        x += w;
    }
    return rects;
}

void QtMenuBar::paintEvent(QPaintEvent* event)
{
    (void)event;
    QImage bar = MakePaintImage(size(), devicePixelRatioF());
    bar.fill(ToQColor(palette_.Fill));
    int x = 0;
    for (size_t i = 0; i < items_.size(); i++)
    {
        const Item& item = items_[i];
        const bool hot = hot_ == static_cast<int>(i);
        if (hot)
            QPainter(&bar).fillRect(x, 1, MenuBarItemWidth(item.textWidth), height() - 2, ToQColor(palette_.HotFill));
        text_.Draw(bar, x + MenuBarHorizontalMargin, 1 + MenuBarVerticalMargin - 1, item.label,
                   ToQColor(hot ? palette_.HotText : palette_.Text), !CuesShown());
        x += MenuBarItemWidth(item.textWidth);
    }
    QPainter painter(this);
    painter.drawImage(0, 0, bar);
}

void QtMenuBar::SetPopups(const std::vector<std::vector<QtMenuPopupRow>>& popups, const QtMenuPopupColors& colors,
                          std::shared_ptr<const QtToolBarImages> images, const QImage& arrow,
                          const std::wstring& executeAction)
{
    popups_ = popups;
    popupColors_ = colors;
    images_ = std::move(images);
    arrow_ = arrow;
    executeAction_ = executeAction;
}

void QtMenuBar::OpenPopup(int index, bool selectFirst)
{
    if (opening_ || index < 0 || index >= static_cast<int>(items_.size()) || index >= static_cast<int>(popups_.size()))
        return;
    std::vector<QtMenuPopupRow> rows;
    if (popupSource_)
    {
        const QPointer<QtMenuBar> self(this);
        opening_ = true, openingEnded_ = false;
        auto asked = popupSource_(index);
        if (self.isNull())
            return;
        opening_ = false;
        if (!whenOpened_.empty())
            QTimer::singleShot(0, this, [this] {
                for (auto& call : std::exchange(whenOpened_, {}))
                    WhenOpened(std::move(call));
            });
        if (!asked)
            ExitLoop();
        if (!asked || openingEnded_)
            return;
        rows = std::move(*asked);
    }
    else
        rows = popups_[static_cast<size_t>(index)];
    if (popup_ != nullptr)
        popup_->CloseFor("another label opened");
    const QRect r = ItemRects()[static_cast<size_t>(index)];
    if (preparePopups_)
        preparePopups_(rows);
    if (commandEnabled_)
    {
        auto prepare = [this](auto&& self, std::vector<QtMenuPopupRow>& items) -> void {
            for (auto& row : items)
            {
                row.unavailable = !commandEnabled_(row.id, !row.unavailable);
                self(self, row.children);
            }
        };
        prepare(prepare, rows);
    }
    popup_ = new QtMenuPopup(items_[static_cast<size_t>(index)].label, rows, font_,
                             !CuesShown(), popupColors_, images_, arrow_, openAction_, executeAction_, this);
    popup_->setObjectName("menuPopup");
    if (chosen_)
        popup_->SetChosen(chosen_);
    QtMenuTrace(QString("open label %1").arg(index));
    if (popupListener_)
        popupListener_(true);
    QtMenuPopup* opened = popup_;
    QObject::connect(popup_, &QObject::destroyed, this, [this, opened] {
        if (popup_ != opened)
            return;
        popup_ = nullptr;
        if (popupListener_)
            popupListener_(false);
        if (escapeBack_)
        {
            escapeBack_ = false;
            update();
        }
        else
            ExitLoop();
    });
    if (!loop_)
        EnterLoop(index);
    hot_ = index;
    update();
    popup_->move(mapToGlobal(QPoint(r.left(), r.top() + r.height())));
    popup_->SetSwitchLabel([this, index](int step) {
        if (step == 0)
        {
            escapeBack_ = true;
            return;
        }
        const int count = static_cast<int>(items_.size());
        const int next = (index + step + count) % count;
        QTimer::singleShot(0, this, [this, next] { OpenPopup(next, true); });
    });
    if (selectFirst)
        popup_->SelectFirst();
    popup_->SetExclude(QRect(mapToGlobal(r.topLeft()), r.size()));
    popup_->show();
}

void QtMenuBar::WhenOpened(std::function<void()> call)
{
    if (opening_)
        whenOpened_.push_back(std::move(call));
    else
        call();
}

void QtMenuBar::mousePressEvent(QMouseEvent* event)
{
    if (QtMenuPopup::SwallowedPress(event))
        return;
    const QPoint p = mapFromGlobal(event->globalPosition().toPoint());
    const std::vector<QRect> rects = ItemRects();
    for (size_t i = 0; i < rects.size(); i++)
        if (rects[i].contains(p))
        {
            OpenPopup(static_cast<int>(i));
            return;
        }
    QWidget::mousePressEvent(event);
}

void QtMenuBar::SetDropDownContext(std::function<std::function<void()>(unsigned id, const QPoint& global)> context)
{
    if (popup_ != nullptr)
        popup_->SetContext(std::move(context));
}

void QtMenuBar::OpenDropDown(const std::vector<QtMenuPopupRow>& rows, const QRect& global, const std::wstring& name,
                             std::function<void()> closed, bool threeColumns, int select,
                             std::function<void(unsigned id)> chosen, int minWidth, bool constrainToScreen)
{
    if (popup_ != nullptr)
        ExitLoop();
    popup_ = new QtMenuPopup(name, rows, font_, false, popupColors_, images_, arrow_, openAction_, executeAction_, this);
    popup_->setObjectName("menuPopup");
    QtMenuTrace("open drop-down " + QString::fromStdWString(name));
    if (popupListener_)
        popupListener_(true);
    QtMenuPopup* opened = popup_;
    QObject::connect(popup_, &QObject::destroyed, this, [this, opened, closed] {
        if (popup_ == opened)
        {
            popup_ = nullptr;
            if (popupListener_)
                popupListener_(false);
        }
        escapeBack_ = false;
        if (closed)
            closed();
    });
    if (chosen)
        popup_->SetChosen(std::move(chosen));
    if (threeColumns)
        popup_->SetThreeColumns();
    if (minWidth > 0)
        popup_->SetMinWidth(minWidth);
    if (select >= 0)
        popup_->Select(select);
    popup_->SetExclude(global);
    QPoint position(global.left(), global.top() + global.height());
    if (constrainToScreen)
    {
        if (QScreen* screen = QGuiApplication::screenAt(global.topLeft()))
        {
            const QRect work = screen->availableGeometry();
            popup_->LimitHeight(work.height());
            position.setX(qBound(work.left(), position.x(), qMax(work.left(), work.right() + 1 - popup_->width())));
            position.setY(qBound(work.top(), position.y(), qMax(work.top(), work.bottom() + 1 - popup_->height())));
        }
    }
    popup_->move(position);
    popup_->show();
}

void QtMenuBar::OpenCentered(const std::vector<QtMenuPopupRow>& rows, const QPoint& center, bool threeColumns,
                             std::function<void(unsigned id)> chosen)
{
    OpenDropDown(rows, QRect(center, QSize(0, 0)), std::wstring(), {}, threeColumns, -1, std::move(chosen));
    if (popup_ != nullptr)
        popup_->move(center.x() - popup_->width() / 2, center.y() - popup_->height() / 2);
}

std::vector<QtMenuPopupRow> QtMenuBar::SubmenuRows(unsigned id)
{
    std::vector<QtMenuPopupRow> found;
    auto find = [&](auto&& self, const std::vector<QtMenuPopupRow>& items) -> bool {
        for (const QtMenuPopupRow& row : items)
        {
            if (row.submenu && row.id == id)
            {
                found = row.children;
                return true;
            }
            if (self(self, row.children))
                return true;
        }
        return false;
    };
    for (const auto& popup : popups_)
        if (find(find, popup))
            break;
    if (preparePopups_)
        preparePopups_(found);
    if (commandEnabled_)
    {
        auto prepare = [this](auto&& self, std::vector<QtMenuPopupRow>& items) -> void {
            for (auto& row : items)
            {
                row.unavailable = !commandEnabled_(row.id, !row.unavailable);
                self(self, row.children);
            }
        };
        prepare(prepare, found);
    }
    return found;
}

void QtMenuBar::EnterLoop(int hot)
{
    loop_ = true;
    hot_ = hot;
    update();
    if (menuLoopListener_)
        menuLoopListener_(true);
}

int QtMenuBar::LabelAt(const QPoint& global) const
{
    const QPoint p = mapFromGlobal(global);
    const std::vector<QRect> rects = ItemRects();
    for (size_t i = 0; i < rects.size(); i++)
        if (rects[i].contains(p))
            return static_cast<int>(i);
    return -1;
}

void QtMenuBar::ForceCues(bool force)
{
    if (keyboardCues_ || forceCues_ == force)
        return;
    forceCues_ = force;
    update();
}

void QtMenuBar::ExitLoop()
{
    openingEnded_ = true;
    if (popup_ != nullptr)
        popup_->CloseFor("the menu loop ended");
    ForceCues(false);
    const bool was = loop_;
    loop_ = false;
    hot_ = LabelAt(pointer_);
    update();
    if (was && menuLoopListener_)
        menuLoopListener_(false);
}

int QtMenuBar::MnemonicIndex(int key) const
{
    for (size_t i = 0; i < items_.size(); i++)
    {
        const std::wstring shortcut = AccessibleLabelShortcut(items_[i].label);
        if (!shortcut.empty() && key >= Qt::Key_A && key <= Qt::Key_Z && shortcut.back() == static_cast<wchar_t>(key))
            return static_cast<int>(i);
    }
    return -1;
}

bool QtMenuBar::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::Leave && (watched == this || watched == windowHandle()) && !loop_ && popup_ == nullptr)
    {
        pointer_ = QPoint(-1, -1);
        if (hot_ != -1)
        {
            hot_ = -1;
            update();
        }
        return false;
    }
    if (event->type() == QEvent::MouseMove || event->type() == QEvent::MouseButtonPress)
    {
        const QPoint previous = pointer_;
        pointer_ = static_cast<QMouseEvent*>(event)->globalPosition().toPoint();
        if (event->type() == QEvent::MouseMove && pointer_ == previous)
            return false;
        if (!loop_ && popup_ == nullptr)
        {
            const int hot = LabelAt(pointer_);
            if (hot != hot_)
            {
                hot_ = hot;
                update();
            }
        }
        else if (loop_ && popup_ != nullptr && event->type() == QEvent::MouseMove)
        {
            const int hot = LabelAt(pointer_);
            if (hot >= 0 && hot != hot_)
                OpenPopup(hot, false);
        }
        return false;
    }
    if (event->type() == QEvent::Wheel)
    {
        altPending_ = false;
        return false;
    }
    if (event->type() != QEvent::KeyPress && event->type() != QEvent::KeyRelease)
        return false;
    {
        const QWidget* top = nullptr;
        if (const auto* widget = qobject_cast<const QWidget*>(watched))
            top = widget->window();
        else if (const auto* handle = qobject_cast<const QWindow*>(watched))
        {
            for (QWidget* w : QApplication::topLevelWidgets())
                if (w->windowHandle() == handle)
                {
                    top = w;
                    break;
                }
        }
        auto ours = [this](const QWidget* w) {
            for (; w != nullptr; w = w->parentWidget())
                if (w == this)
                    return true;
            return false;
        };
        if (top != nullptr && top != window() && top->windowType() != Qt::ToolTip &&
            !(top->windowType() == Qt::Popup && ours(top)))
            return false;
    }
    if (!foreignWindow_ && QtModalOver(window()) != nullptr)
    {
        altPending_ = false;
        return false;
    }
    const QKeyEvent* k = static_cast<QKeyEvent*>(event);
    const std::pair<quint64, int> id{k->timestamp(), k->key() * 2 + (event->type() == QEvent::KeyPress ? 1 : 0)};
    if (id == handledKey_)
        return true;
    auto handled = [&] {
        handledKey_ = id;
        return true;
    };
    const int key = k->key();
    if (event->type() == QEvent::KeyRelease)
    {
        if (key == Qt::Key_Alt && altPending_ && id != passedKey_)
        {
            altPending_ = false;
            if (loop_)
                ExitLoop();
            else
                EnterLoop(0);
            passedKey_ = id;
            return false;
        }
        if (key != Qt::Key_Alt)
            altPending_ = false;
        return false;
    }
    if (key == Qt::Key_Alt)
    {
        if (!k->isAutoRepeat())
        {
            altPending_ = true;
            ForceCues(true);
        }
        if (popup_ != nullptr)
        {
            ExitLoop();
            altPending_ = false;
            return handled();
        }
        return false;
    }
    altPending_ = false;
    const bool plain = (k->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier)) == 0;
    if (key == Qt::Key_F10 && plain)
    {
        if (!loop_)
            ForceCues(true);
        if (loop_)
            ExitLoop();
        else
            EnterLoop(0);
        return handled();
    }
    if ((k->modifiers() & Qt::AltModifier) != 0 && MnemonicIndex(key) != -1 && popup_ == nullptr &&
        !(altCharactersSkipped_ && !loop_ && (k->modifiers() & Qt::ControlModifier) == 0))
    {
        OpenPopup(MnemonicIndex(key), true);
        return handled();
    }
    if (!loop_ || popup_ != nullptr)
        return false;
    const int count = static_cast<int>(items_.size());
    switch (key)
    {
    case Qt::Key_Left:
    case Qt::Key_Right:
        hot_ = ((hot_ < 0 ? 0 : hot_) + (key == Qt::Key_Left ? -1 : 1) + count) % count;
        update();
        return handled();
    case Qt::Key_Up:
    case Qt::Key_Down:
    case Qt::Key_Return:
        if (hot_ >= 0)
            OpenPopup(hot_, true);
        return handled();
    case Qt::Key_Escape:
        ExitLoop();
        return handled();
    default:
        if (MnemonicIndex(key) != -1)
        {
            OpenPopup(MnemonicIndex(key), true);
            return handled();
        }
        return false;
    }
}
}
