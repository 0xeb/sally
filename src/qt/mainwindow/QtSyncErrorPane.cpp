// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtSyncErrorPane.h"
#include "../controls/QtControlPainter.h"
#include "../platform/QtDpiImage.h"
#include "common/ui/AccessibleSpec.h"
#include "common/ui/SallyMessageBoxLayout.h"
#include "common/ui/SynchronizationErrorLayout.h"
#include "common/ui/TextWrap.h"
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>

namespace sally::qt
{
    namespace
    {
        QColor Color(SalRgb rgb) { return QColor(rgb.R, rgb.G, rgb.B); }
        QColor Background()
        {
            const auto& c = QtControls().Colors();
            return Color(c.dark ? c.face : c.window);
        }

        SalAccessibleRect WholeRect(const QWidget& w) { return {0, 0, w.width(), w.height()}; }

        std::wstring MnemonicShortcut(const std::wstring& text)
        {
            for (size_t i = 0; i + 1 < text.size(); i++)
                if (text[i] == L'&')
                {
                    if (text[i + 1] != L'&')
                        return L"Alt+" + std::wstring(1, text[i + 1]);
                    i++;
                }
            return {};
        }

        std::wstring Literal(const std::wstring& text)
        {
            std::wstring out;
            for (const wchar_t ch : text)
            {
                if (ch == L'&')
                    out += L'&';
                out += ch;
            }
            return out;
        }
    }

    class QtSyncErrorLabel final : public QWidget, public SalAccessibleProvider
    {
    public:
        QtSyncErrorLabel(QtGdiText& font, bool path, QWidget* parent) : QWidget(parent), font_(font), path_(path)
        {
            setAttribute(Qt::WA_TransparentForMouseEvents);
        }
        void SetText(std::wstring text)
        {
            text_ = std::move(text);
            update();
        }
        SalAccessibleNode AccessibleSelf() const override
        {
            SalAccessibleNode node;
            node.role = SalAccessibleRole::StaticText;
            node.name = text_;
            node.state.invisible = !isVisible();
            node.rect = WholeRect(*this);
            return node;
        }

    protected:
        void paintEvent(QPaintEvent*) override
        {
            auto image = MakePaintImage(size(), devicePixelRatioF());
            image.fill(Background());
            const auto& colors = QtControls().Colors();
            const auto ink = colors.dark ? QColor(235, 235, 235) : Color(colors.windowText);
            if (path_)
                font_.DrawPlain(image, 0, 0, font_.CompactPath(text_, width()), ink);
            else
            {
                int y = 0;
                for (const auto& line : WrapTextLines(text_, width(), [this](const auto& s)
                                                      { return font_.PlainWidth(s); }))
                {
                    font_.DrawPlain(image, 0, y, line, ink);
                    y += font_.Metrics().height;
                }
            }
            QPainter(this).drawImage(0, 0, image);
        }

    private:
        QtGdiText& font_;
        bool path_;
        std::wstring text_;
    };

    class QtSyncErrorButton final : public QWidget, public SalAccessibleProvider
    {
    public:
        QtSyncErrorButton(QtGdiText& font, QWidget* parent) : QWidget(parent), font_(font)
        {
            setFocusPolicy(Qt::StrongFocus);
            setMouseTracking(true);
            setAttribute(Qt::WA_Hover);
        }
        std::function<void()> clicked;
        void SetText(std::wstring text)
        {
            text_ = std::move(text);
            update();
        }
        void Click()
        {
            if (isEnabled() && clicked)
                clicked();
        }
        SalAccessibleNode AccessibleSelf() const override
        {
            SalAccessibleNode node;
            node.role = SalAccessibleRole::PushButton;
            node.name = SallyMessageBoxStripAmpersands(text_);
            node.keyboardShortcut = MnemonicShortcut(text_);
            node.description = toolTip().toStdWString();
            node.defaultAction = L"Press";
            node.state.focusable = true;
            node.state.focused = hasFocus();
            node.state.unavailable = !isEnabled();
            node.state.pressed = down_;
            node.state.invisible = !isVisible();
            node.rect = WholeRect(*this);
            return node;
        }

    protected:
        void paintEvent(QPaintEvent*) override
        {
            auto image = MakePaintImage(size(), devicePixelRatioF());
            const auto& controls = QtControls();
            const auto look = !isEnabled() ? QtButtonLook::Disabled : down_      ? QtButtonLook::Pressed
                                                                  : underMouse() ? QtButtonLook::Hot
                                                                                 : QtButtonLook::Normal;
            image.fill(Color(controls.Colors().systemFace));
            controls.PushButton(image, rect(), look, true);
            const auto content = controls.PushButtonContent(rect(), look);
            const auto lines = WrapTextLines(text_, content.width(), [this](const auto& s)
                                             { return font_.TextWidth(s); });
            const auto ht = font_.Metrics().height;
            int y = content.top() + (content.height() - static_cast<int>(lines.size()) * ht) / 2;
            for (const auto& line : lines)
            {
                font_.Draw(image, content.left() + (content.width() - font_.TextWidth(line)) / 2, y, line,
                           Color(controls.PushButtonTextColor(look)), false);
                y += ht;
            }
            if (hasFocus())
                controls.FocusRect(image, content);
            QPainter(this).drawImage(0, 0, image);
        }
        void mousePressEvent(QMouseEvent* event) override
        {
            if (event->button() != Qt::LeftButton || !isEnabled())
                return;
            setFocus(Qt::MouseFocusReason);
            pressing_ = down_ = true;
            update();
        }
        void mouseMoveEvent(QMouseEvent* event) override
        {
            if (pressing_ && down_ != rect().contains(event->position().toPoint()))
            {
                down_ = !down_;
                update();
            }
        }
        void mouseReleaseEvent(QMouseEvent* event) override
        {
            if (event->button() != Qt::LeftButton || !pressing_)
                return;
            const bool inside = down_;
            pressing_ = down_ = false;
            update();
            if (inside)
                Click();
        }
        void keyPressEvent(QKeyEvent* event) override
        {
            if (event->key() == Qt::Key_Space && !event->isAutoRepeat() && isEnabled())
            {
                down_ = true;
                update();
                return;
            }
            QWidget::keyPressEvent(event);
        }
        void keyReleaseEvent(QKeyEvent* event) override
        {
            if (event->key() == Qt::Key_Space && !event->isAutoRepeat() && down_ && !pressing_)
            {
                down_ = false;
                update();
                Click();
                return;
            }
            QWidget::keyReleaseEvent(event);
        }
        void focusOutEvent(QFocusEvent* event) override
        {
            if (down_ && !pressing_)
                down_ = false;
            update();
            QWidget::focusOutEvent(event);
        }
        void focusInEvent(QFocusEvent* event) override
        {
            update();
            QWidget::focusInEvent(event);
        }
        void changeEvent(QEvent* event) override
        {
            if (event->type() == QEvent::EnabledChange)
                pressing_ = down_ = false;
            QWidget::changeEvent(event);
        }
        bool event(QEvent* event) override
        {
            if (event->type() == QEvent::HoverEnter || event->type() == QEvent::HoverLeave)
                update();
            return QWidget::event(event);
        }

    private:
        QtGdiText& font_;
        std::wstring text_;
        bool down_ = false, pressing_ = false;
    };

    QtSyncErrorPane::QtSyncErrorPane(const QtMenuFontSpec& font, QWidget* parent)
        : QWidget(parent), font_(font), heading_(new QtSyncErrorLabel(font_, false, this)), path_(new QtSyncErrorLabel(font_, true, this)),
          reason_(new QtSyncErrorLabel(font_, false, this)), retry_(new QtSyncErrorButton(font_, this)), back_(new QtSyncErrorButton(font_, this))
    {
        setObjectName("syncError");
        heading_->setObjectName("heading");
        path_->setObjectName("path");
        reason_->setObjectName("reason");
        retry_->setObjectName("retry");
        back_->setObjectName("return");
        retry_->installEventFilter(this);
        back_->installEventFilter(this);
        retry_->clicked = [this]
        { if (recover) recover(true); };
        back_->clicked = [this]
        { if (recover) recover(false); };
    }

    void QtSyncErrorPane::Present(QtSyncErrorText text, bool canRetry)
    {
        text_ = std::move(text);
        heading_->SetText(text_.heading);
        path_->SetText(text_.path);
        reason_->SetText(text_.reason);
        retry_->SetText(text_.retry);
        back_->setToolTip(QString::fromStdWString(text_.backDescription));
        const bool moveFocus = !canRetry && retry_->hasFocus();
        retry_->setEnabled(canRetry);
        if (moveFocus)
            back_->setFocus();
        Layout();
    }

    void QtSyncErrorPane::Layout()
    {
        const int height = font_.Metrics().height;
        auto measure = [this](const std::wstring& s)
        { return font_.PlainWidth(s); };
        auto wrapped = [&](const std::wstring& s, int w)
        { return height * static_cast<int>(WrapTextLines(s, w, measure).size()); };
        const auto r = ui::LayoutSyncError(width(), this->height(), height, text_.heading, text_.reason, text_.retry, text_.back,
                                           text_.shortBack, measure, wrapped);
        auto place = [](QWidget* w, ui::SyncErrorRect pos)
        { w->setGeometry(pos.x, pos.y, pos.width, pos.height); };
        place(heading_, r.heading);
        place(path_, r.path);
        place(reason_, r.reason);
        place(retry_, r.retry);
        place(back_, r.back);
        back_->SetText(Literal(r.shortCaption ? text_.shortBack : text_.back));
    }

    void QtSyncErrorPane::FocusAction()
    {
        if (!back_->hasFocus() && !retry_->hasFocus())
            (retry_->isEnabled() ? retry_ : back_)->setFocus(Qt::OtherFocusReason);
    }

    bool QtSyncErrorPane::eventFilter(QObject* target, QEvent* event)
    {
        if (event->type() == QEvent::FocusIn && activated)
            activated();
        if (event->type() == QEvent::KeyPress)
        {
            const auto* key = static_cast<QKeyEvent*>(event);
            if ((key->key() == Qt::Key_Tab || key->key() == Qt::Key_Backtab) && !(key->modifiers() & Qt::ControlModifier))
            {
                (target == back_ && retry_->isEnabled() ? retry_ : back_)->setFocus(Qt::TabFocusReason);
                return true;
            }
            if (key->key() == Qt::Key_Enter || key->key() == Qt::Key_Return || key->key() == Qt::Key_Escape)
            {
                (key->key() != Qt::Key_Escape && target == retry_ ? retry_ : back_)->Click();
                return true;
            }
        }
        return QWidget::eventFilter(target, event);
    }

    void QtSyncErrorPane::paintEvent(QPaintEvent*) { QPainter(this).fillRect(rect(), Background()); }
    void QtSyncErrorPane::resizeEvent(QResizeEvent*) { Layout(); }
    void QtSyncErrorPane::mousePressEvent(QMouseEvent*) { FocusAction(); }
}
