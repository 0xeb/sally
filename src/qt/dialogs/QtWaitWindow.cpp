// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtWaitWindow.h"
#include "../platform/QtDpiImage.h"
#include "../controls/QtControlPainter.h"
#include "common/ui/DialogPalette.h"

#include "common/ui/CenterWindow.h"
#include "common/ui/TextWrap.h"
#include "common/ui/WaitWindowLayout.h"

#include <QCloseEvent>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QScreen>

#include <algorithm>

namespace sally::qt
{
    QtWaitWindow::QtWaitWindow(const std::wstring& text, const QtMenuFontSpec& envFont, QColor face, QColor ink,
                               QWidget* centreOn, std::function<void()> closePressed, int progressMax)
        : QWidget(centreOn != nullptr ? centreOn->window() : nullptr,
                  Qt::Tool | Qt::CustomizeWindowHint | Qt::WindowTitleHint | Qt::WindowCloseButtonHint),
          text_(envFont), face_(face), ink_(ink), progressMax_(progressMax), centreOn_(centreOn), closePressed_(std::move(closePressed))
    {
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_DeleteOnClose, false);
        setWindowFlag(Qt::WindowDoesNotAcceptFocus);
        setWindowTitle(QStringLiteral("Sally"));
        setObjectName(QStringLiteral("waitWindow"));
        SetText(text);
    }

    void QtWaitWindow::SetText(const std::wstring& text)
    {
        setProperty("text", QString::fromStdWString(text));
        wholeText_ = text;
        const auto width = [this](const std::wstring& s)
        { return text_.PlainWidth(s); };
        const int lineHeight = text_.Metrics().height;
        auto measure = [&](const std::vector<std::wstring>& lines)
        {
            WaitWindowSize size;
            for (const std::wstring& line : lines)
                size.cx = std::max(size.cx, width(line));
            size.cy = lineHeight * (static_cast<int>(lines.size()) + (progressMax_ >= 0 ? 1 : 0));
            return size;
        };
        const std::vector<std::wstring> oneLine = WrapTextLines(text, 1 << 30, width);
        QScreen* screen = centreOn_ != nullptr && centreOn_->screen() != nullptr ? centreOn_->screen() : QGuiApplication::primaryScreen();
        const QRect work = screen != nullptr ? screen->availableGeometry() : QRect(0, 0, 1280, 1024);
        std::vector<std::wstring> wrapped;
        const WaitWindowLayout layout = WaitWindowLayoutFor(measure(oneLine), work.width(), [&](int wrapWidth)
                                                            {
        wrapped = WrapTextLines(text, wrapWidth, width);
        return measure(wrapped); }, progressMax_ >= 0);
        if (progressMax_ >= 0)
        {
            setWindowFlag(Qt::WindowCloseButtonHint, false);
            progressRect_ = QRect(QPoint(layout.barLeft, layout.barTop), QPoint(layout.barRight, layout.barBottom));
        }
        lines_ = layout.wrap ? wrapped : oneLine;
        if (progressMax_ >= 0)
            lines_.emplace_back();
        textLeft_ = layout.textLeft;
        textTop_ = layout.textTop;
        setFixedSize(layout.clientWidth, layout.clientHeight);
        if (centreOn_ != nullptr)
        {
            const QWidget* top = centreOn_->window();
            const QRect by = top->frameGeometry();
            const int frameW = top->frameGeometry().width() - top->geometry().width();
            const int frameH = top->frameGeometry().height() - top->geometry().height();
            const CenterRect r = CenterRectInClip(layout.clientWidth + frameW, layout.clientHeight + frameH,
                                                  {work.left(), work.top(), work.right() + 1, work.bottom() + 1},
                                                  {by.left(), by.top(), by.right() + 1, by.bottom() + 1});
            move(r.left, r.top);
        }
        update();
    }

    void QtWaitWindow::SetProgress(const std::wstring& detail, int completed)
    {
        if (progressMax_ < 0)
            return;
        lines_.back() = detail;
        completed_ = completed;
        wholeText_ = lines_.front() + L"\n" + detail;
        setProperty("text", QString::fromStdWString(wholeText_));
        repaint();
    }

    SalAccessibleNode QtWaitWindow::AccessibleSelf() const
    {
        return AccessibleSurface(SalAccessibleRole::Client, windowTitle().toStdWString(), {0, 0, width(), height()});
    }

    SalAccessibleNode QtWaitWindow::AccessibleChild(int) const
    {
        const int lineHeight = text_.Metrics().height;
        int right = textLeft_;
        for (const std::wstring& line : lines_)
            right = std::max(right, textLeft_ + text_.PlainWidth(line));
        return AccessibleSurface(SalAccessibleRole::StaticText, wholeText_,
                                 {textLeft_, textTop_, right, textTop_ + lineHeight * static_cast<int>(lines_.size())});
    }

    void QtWaitWindow::paintEvent(QPaintEvent*)
    {
        QImage image = MakePaintImage(size(), devicePixelRatioF());
        image.fill(face_);
        const int lineHeight = text_.Metrics().height;
        for (size_t i = 0; i < lines_.size(); i++)
            text_.DrawPlain(image, textLeft_, textTop_ + static_cast<int>(i) * lineHeight, lines_[i], ink_);
        if (!progressRect_.isEmpty())
        {
            const auto& c = QtControls().Colors();
            const auto highlight = c.dark ? DialogDarkHighlight : c.highlight;
            const auto inner = progressRect_.adjusted(1, 1, -1, -1);
            const int done = progressMax_ > 0 ? inner.width() * completed_ / progressMax_ : 0;
            QPainter painter(&image);
            painter.fillRect(progressRect_, Qt::black);
            painter.fillRect(inner, QColor(c.window.R, c.window.G, c.window.B));
            painter.fillRect(inner.x(), inner.y(), done, inner.height(), QColor(highlight.R, highlight.G, highlight.B));
        }
        QPainter(this).drawImage(0, 0, image);
    }

    void QtWaitWindow::mousePressEvent(QMouseEvent*)
    {
        if (centreOn_ != nullptr)
            centreOn_->window()->activateWindow();
    }

    void QtWaitWindow::closeEvent(QCloseEvent* event)
    {
        event->ignore();
        if (closePressed_)
            closePressed_();
    }
}
