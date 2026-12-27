// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtDialogControls.h"
#include "QtActionKeys.h"
#include <QTextBoundaryFinder>
#include "QtMonthCalendarPopup.h"
#include "common/ui/EditLineWrap.h"
#include "../controls/QtListPopup.h"
#include "common/ui/CommandLineSpec.h"
#include "common/SalTimeConvert.h"
#include "common/PaneViewport.h"
#include "common/ui/ComboListItem.h"
#include "common/ui/DialogPalette.h"
#include "common/ui/DriveBarSpec.h"
#include "common/ui/MainFramePalette.h"
#include "common/ui/ProgressDialogText.h"
#include "common/ui/DialogLayout.h"
#include "common/ui/TextWrap.h"
#include "common/ui/ThemedButtonLayout.h"
#include "common/ui/DarkCheckRadioLayout.h"
#include "common/ui/DrawTextEllipsis.h"

#include "../mainwindow/QtSalSvg.h"
#include "../mainwindow/QtMainFrameSpec.h"
#include "../platform/QtDpiImage.h"
#include "../platform/QtThemeParts.h"
#include "../mainwindow/QtMainToolBar.h"
#include "../mainwindow/QtToolBarImages.h"

#include <QClipboard>
#include <QFile>
#include <QCursor>
#include <QGuiApplication>
#include <QPainter>
#include <QStyleHints>
#include <QTimer>

#include <algorithm>
#include <map>
#include <tuple>
#include <utility>
#include <cwctype>

namespace sally::qt
{
namespace
{
QColor Color(SalRgb c)
{
    return QColor(c.R, c.G, c.B);
}

void Fill(QImage& image, const QRect& r, SalRgb c)
{
    if (r.isEmpty())
        return;
    QPainter painter(&image);
    painter.fillRect(r, Color(c));
}

template <class Draw>
void DrawClipped(QImage& client, const QRect& rect, Draw draw)
{
    const QRect r = rect.intersected(LogicalImageRect(client));
    if (r.isEmpty())
        return;
    QImage cell = CopyLogicalRect(client, r);
    draw(cell, rect.left() - r.left(), rect.top() - r.top());
    QPainter(&client).drawImage(r.topLeft(), cell);
}

SalRgb StaticText(const QtControlColors& c)
{
    return c.dark ? c.text : c.windowText;
}

std::wstring StripPrefix(const std::wstring& text)
{
    std::wstring out;
    for (size_t i = 0; i < text.size(); i++)
    {
        if (text[i] == L'&' && i + 1 < text.size())
            i++;
        else if (text[i] == L'&')
            continue;
        out += text[i];
    }
    return out;
}

std::wstring Shortcut(const std::wstring& text)
{
    for (size_t i = 0; i + 1 < text.size(); i++)
    {
        if (text[i] != L'&')
            continue;
        if (text[i + 1] == L'&')
        {
            i++;
            continue;
        }
        return L"Alt+" + std::wstring(1, text[i + 1]);
    }
    return std::wstring();
}

SalAccessibleRect ToRect(const QRect& r)
{
    return {r.left(), r.top(), r.left() + r.width(), r.top() + r.height()};
}
}

QtDialogControl::QtDialogControl(QtDialogHost& host, const DialogControlLayout& item)
    : host_(host),
      control_(*item.control),
      id_(item.control->Id),
      style_(item.style),
      rect_(item.rect.x, item.rect.y, item.rect.cx, item.rect.cy),
      text_(item.control->Text)
{
}

void QtDialogControl::SetEnabled(bool enabled)
{
    style_ = enabled ? (style_ & ~0x08000000u) : (style_ | 0x08000000u);
    host_.Repaint();
}

void QtDialogControl::SetVisible(bool visible)
{
    style_ = visible ? (style_ | 0x10000000u) : (style_ & ~0x10000000u);
    host_.Repaint();
}

void QtDialogControl::SetText(const std::wstring& text)
{
    text_ = text;
    host_.Repaint();
}

SalAccessibleNode QtDialogControl::Accessible(bool focused) const
{
    SalAccessibleNode node;
    node.role = SalAccessibleRole::Client;
    node.name = StripPrefix(text_);
    node.rect = ToRect(rect_);
    node.state.focused = focused;
    node.state.unavailable = !Enabled();
    return node;
}

void QtDialogProgressBar::SetProgress(int permille)
{
    if (permille == progress_)
        return;
    progress_ = permille;
    host_.Repaint();
}

void QtDialogProgressBar::Paint(QImage& client, bool) const
{
    const QtControlColors& c = host_.Painter().Colors();
    const SalRgb fgNormal = c.dark ? SalRgb{232, 232, 232} : c.systemWindowText;
    const SalRgb fgSelected = c.dark ? SalRgb{255, 255, 255} : c.highlightText;
    const SalRgb bkNormal = c.dark ? SalRgb{30, 30, 30} : c.systemWindow;
    const SalRgb bkSelected = c.dark ? SalRgb{62, 125, 231} : c.highlight;
    const int width = rect_.width(), height = rect_.height();
    const std::wstring percent = ProgressBarText(progress_);
    const QtGdiText& text = TextFont();
    const int x = (width - text.PlainWidth(percent)) / 2, y = (height - text.Metrics().height) / 2;
    const int split = 1 + (width - 2) * progress_ / 1000;
    auto part = [&](int from, int to, SalRgb bk, SalRgb fg) {
        const QRect r(rect_.left() + from, rect_.top() + 1, to - from, height - 2);
        if (r.width() <= 0 || r.height() <= 0)
            return;
        Fill(client, r, bk);
        DrawClipped(client, r, [&](QImage& cell, int ox, int oy) {
            text.Draw(cell, ox + rect_.left() + x - r.left(), oy + rect_.top() + y - r.top(), percent, Color(fg), false);
        });
    };
    part(1, split, bkSelected, fgSelected);
    part(split, width - 1, bkNormal, fgNormal);
    const SalRgb shadow{166, 166, 166};
    Fill(client, QRect(rect_.left(), rect_.top(), width, 1), shadow);
    Fill(client, QRect(rect_.left(), rect_.top() + height - 1, width, 1), shadow);
    Fill(client, QRect(rect_.left(), rect_.top(), 1, height), shadow);
    Fill(client, QRect(rect_.left() + width - 1, rect_.top(), 1, height), shadow);
}

SalAccessibleNode QtDialogProgressBar::Accessible(bool) const
{
    SalAccessibleNode node;
    node.role = SalAccessibleRole::ProgressBar;
    node.value = ProgressBarText(progress_);
    node.rect = ToRect(rect_);
    return node;
}

void QtDialogStatic::Paint(QImage& client, bool) const
{
    const QtControlColors& c = host_.Painter().Colors();
    if ((style_ & 0x1F) == 0x10)
    {
        const SalRgb shadow{166, 166, 166};
        const SalRgb light = c.systemHighlight;
        Fill(client, rect_, c.face);
        if (rect_.height() == 1)
        {
            Fill(client, rect_, light);
            return;
        }
        if (rect_.height() >= 1 && rect_.width() >= 1)
        {
            Fill(client, QRect(rect_.left(), rect_.top(), rect_.width() - 1, 1), shadow);
            Fill(client, QRect(rect_.right(), rect_.top(), 1, 1), light);
        }
        if (rect_.height() >= 2)
            Fill(client, QRect(rect_.left(), rect_.top() + 1, rect_.width(), 1), light);
        return;
    }
    const bool onWindow = host_.StaticOnWindow(id_) && !c.dark;
    Fill(client, rect_, onWindow ? c.window : c.face);
    const std::wstring& shown = shown_.empty() ? text_ : shown_;
    if (shown.empty())
        return;
    const QtGdiText& text = TextFont();
    const std::uint32_t align = style_ & 0x3;
    const bool noPrefix = (style_ & 0x80) != 0;
    SalRgb own{};
    const QColor ink = Color(!Enabled() ? c.grayText : host_.StaticTextColor(id_, own) ? own : StaticText(c));
    if (sallyText_)
    {
        const int width = std::min(shown_.empty() ? text.PlainWidth(shown) + 1 : text.PlainWidth(shown), rect_.width());
        const int x = align == 2 ? rect_.width() - width : align == 1 ? (rect_.width() - width) / 2 : 0;
        DrawClipped(client, rect_, [&](QImage& cell, int ox, int oy) { text.DrawPlain(cell, ox + x, oy, shown, ink); });
        return;
    }
    const bool noWrap = (style_ & 0x1f) == 0x0c;
    const std::vector<std::wstring> lines =
        WrapTextLines(shown, rect_.width(), [&](const std::wstring& s)
                      { return noWrap ? 0 : noPrefix ? text.PlainWidth(s)
                                                     : text.TextWidth(s); });
    const int lineHeight = text.Metrics().height;
    for (size_t i = 0; i < lines.size(); i++)
    {
        std::wstring shown = lines[i];
        if (i + 1 < lines.size())
            while (!shown.empty() && shown.back() == L' ')
                shown.pop_back();
        const int width = noPrefix ? text.PlainWidth(shown) : text.TextWidth(shown);
        const int x = align == 2 ? rect_.width() - width : align == 1 ? (rect_.width() - width) / 2 : 0;
        const int y = static_cast<int>(i) * lineHeight;
        DrawClipped(client, rect_, [&](QImage& cell, int ox, int oy) {
            if (noPrefix)
                text.DrawPlain(cell, ox + x, oy + y, shown, ink);
            else
                text.Draw(cell, ox + x, oy + y, shown, ink, !host_.KeyboardCues());
        });
    }
}

QSize QtDialogStatic::WrapPlainText(int width)
{
    const auto& font = TextFont();
    const auto measure = [&font](const std::wstring& line)
    { return font.PlainWidth(line); };
    const auto lines = WrapTextLines(Text(), width, measure);
    std::vector<std::wstring> wrapped;
    int widest = 0;
    for (const auto& line : lines)
    {
        const auto value = QString::fromStdWString(line);
        QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, value);
        qsizetype start = 0, last = 0;
        while (finder.toNextBoundary() >= 0)
        {
            if (last > start && measure(value.mid(start, finder.position() - start).toStdWString()) > width)
            {
                wrapped.push_back(value.mid(start, last - start).toStdWString());
                start = last;
            }
            last = finder.position();
        }
        wrapped.push_back(value.mid(start).toStdWString());
    }
    shown_.clear();
    for (size_t i = 0; i < wrapped.size(); ++i)
    {
        if (i)
            shown_ += L'\n';
        shown_ += wrapped[i];
        widest = std::max(widest, measure(wrapped[i]));
    }
    return {std::min(width, widest), static_cast<int>(wrapped.size()) * font.Metrics().height};
}

SalAccessibleNode QtDialogStatic::Accessible(bool focused) const
{
    SalAccessibleNode node = QtDialogControl::Accessible(focused);
    node.role = SalAccessibleRole::StaticText;
    if ((Style() & 0x80) == 0)
        node.keyboardShortcut = Shortcut(Text());
    return node;
}

void QtDialogIcon::SetImage(const QImage& image)
{
    image_ = image;
    host_.Repaint();
}

void QtDialogIcon::Paint(QImage& client, bool) const
{
    QPainter painter(&client);
    const QtControlColors& c = host_.Painter().Colors();
    painter.fillRect(rect_, Color(host_.StaticOnWindow(id_) && !c.dark ? c.window : c.face));
    if (!image_.isNull())
        painter.drawImage(rect_.topLeft(), image_);
}

QtButtonLook QtDialogPushButton::Look(bool focused) const
{
    if (!Enabled())
        return QtButtonLook::Disabled;
    if (pushed_)
        return QtButtonLook::Pressed;
    if (hot_)
        return QtButtonLook::Hot;
    if (focused || host_.IsShownDefault(this))
        return QtButtonLook::Default;
    return QtButtonLook::Normal;
}

void QtDialogPushButton::SetSallyButton(std::uint32_t flags, const SalIconPixels* icon)
{
    sally_ = true;
    sallyFlags_ = flags;
    if (icon != nullptr)
        icon_ = *icon;
    host_.Repaint();
}

void QtDialogPushButton::SetColorSample(SalRgb text, SalRgb background)
{
    sampleText_ = text;
    sampleBack_ = background;
    host_.Repaint();
}

void QtDialogPushButton::SetChecked(bool checked)
{
    checked_ = checked;
    host_.Repaint();
}

namespace
{
const QImage& ButtonSprite(const char* resource, bool enabled, bool dark = false)
{
    static std::map<std::tuple<std::string, bool, bool>, QImage> sprites;
    auto& sprite = sprites[{resource, enabled, dark}];
    if (sprite.isNull())
    {
        QFile file(QString::fromLatin1(resource));
        const SalRgb ink = dark ? (enabled ? DialogDarkText : DialogDarkDisabledText)
                                : (enabled ? SalRgb{0, 0, 0} : SalRgb{166, 166, 166});
        if (file.open(QIODevice::ReadOnly))
            sprite = QtSalSvg::Rasterize(file.readAll(), ink);
    }
    return sprite;
}

void DrawIconPixels(QImage& image, int x, int y, const SalIconPixels& icon, const QRect& clip)
{
    for (int iy = 0; iy < icon.size; iy++)
        for (int ix = 0; ix < icon.size; ix++)
        {
            const QPoint at(x + ix, y + iy);
            if (!clip.contains(at))
                continue;
            const std::size_t i = static_cast<std::size_t>(iy) * icon.size + ix;
            const std::uint32_t argb = icon.argb[i];
            const bool masked = i < icon.mask.size() && icon.mask[i] != 0;
            if (icon.HasAlpha())
            {
                const int a = static_cast<int>(argb >> 24);
                if (a == 0)
                    continue;
                const QRgb under = LogicalPixel(image, at.x(), at.y());
                auto mix = [a](int s, int d) { return (s * a + d * (255 - a) + 127) / 255; };
                SetLogicalPixel(image, at.x(), at.y(),
                                qRgb(mix((argb >> 16) & 0xFF, qRed(under)), mix((argb >> 8) & 0xFF, qGreen(under)),
                                     mix(argb & 0xFF, qBlue(under))));
            }
            else if (!masked)
                SetLogicalPixel(image, at.x(), at.y(), 0xFF000000u | (argb & 0xFFFFFFu));
        }
}
}

void QtDialogPushButton::PaintSally(QImage& client, bool focused) const
{
    const QtControlColors& c = host_.Painter().Colors();
    const bool enabled = Enabled();
    const bool down = enabled && (pushed_ || dropPressed_);
    const bool checked = enabled && (sallyFlags_ & SallyCheckBox) != 0 && checked_;
    QtButtonLook look = QtButtonLook::Disabled;
    if (enabled)
    {
        look = hot_ ? QtButtonLook::Hot : QtButtonLook::Normal;
        if (down || checked)
            look = checked && hot_ && !down ? QtButtonLook::Hot : QtButtonLook::Pressed;
        else if (focused)
            look = hot_ ? QtButtonLook::Hot : QtButtonLook::Default;
    }
    SalRgb brush{};
    const bool ownBrush = host_.ButtonBrush(brush);
    Fill(client, rect_, ownBrush ? brush : host_.ThemedTabPage() && !c.dark ? c.window : c.face);
    if (c.dark)
        host_.Painter().PushButton(client, rect_, look, ownBrush);
    else
    {
        QtControlColors system = c;
        system.text = c.systemText;
        system.window = c.systemWindow;
        system.windowText = c.systemWindowText;
        QtSallyControlPainter(system).PushButton(client, rect_, look, ownBrush);
    }

    QRect r = rect_.adjusted(4, 4, -4, -4);
    const QImage& right = ButtonSprite(":/sally/arrow-right", enabled, c.dark);
    const QImage& more = ButtonSprite(checked_ ? ":/sally/arrow-less" : ":/sally/arrow-more", enabled, c.dark);
    int faceRight = r.left() + r.width();
    if ((sallyFlags_ & SallyRightArrow) != 0)
        faceRight -= static_cast<int>(right.width() * 1.5);
    if ((sallyFlags_ & SallyDropDown) != 0)
    {
        const QImage& down = ButtonSprite(":/sally/arrow-down", enabled, c.dark);
        const int partLeft = rect_.left() + rect_.width() - DropPartWidth() - 3, partWidth = DropPartWidth() + 3;
        const int lineTop = rect_.top() + 4, lineHeight = rect_.height() - 8;
        Fill(client, QRect(partLeft + 1, lineTop, 1, lineHeight), c.dark ? MainFrameDarkPalette.Border : c.grayText);
        Fill(client, QRect(partLeft + 2, lineTop, 1, lineHeight), c.dark ? c.face : c.systemHighlight);
        QtSalSvg::Blend(client, partLeft + (partWidth - down.width()) / 2, rect_.top() + (rect_.height() - down.height()) / 2, down);
        faceRight -= DropPartWidth();
    }
    if ((sallyFlags_ & SallyMore) != 0)
        faceRight -= static_cast<int>(ButtonSprite(":/sally/arrow-more", enabled).width() * 1.3);
    const int faceWidth = faceRight - r.left();
    if ((sallyFlags_ & (SallyColorArrow | SallyColor)) != 0)
    {
        static std::map<std::pair<bool, bool>, QImage> arrowSprites;
        QImage& arrowSprite = arrowSprites[{enabled, c.dark}];
        if (arrowSprite.isNull())
        {
            QFile file(QStringLiteral(":/sally/arrow-right"));
            const SalRgb ink = c.dark ? (enabled ? DialogDarkText : DialogDarkDisabledText)
                                      : (enabled ? SalRgb{0, 0, 0} : SalRgb{166, 166, 166});
            if (file.open(QIODevice::ReadOnly))
                arrowSprite = QtSalSvg::RasterizeHeight(file.readAll(), ink, 16 * 10 / 25);
        }
        const int faceLeft = r.left(), faceTop = r.top(), faceEnd = r.left() + r.width(), faceBottom = r.top() + r.height();
        const bool arrow = (sallyFlags_ & SallyColorArrow) != 0;
        const int sampleRight = arrow ? faceEnd - static_cast<int>(arrowSprite.width() * 2.5) : faceEnd;
        const QRect sample(faceLeft, faceTop, std::max(0, sampleRight - faceLeft), r.height());
        Fill(client, sample, c.windowFrame);
        Fill(client, sample.adjusted(1, 1, -1, -1), sampleBack_);
        if (sampleFont_ == nullptr)
        {
            QtMenuFontSpec font = QtDialogFont(L"MS Shell Dlg", 8, 400, false);
            font.pixelSize -= 1;
            sampleFont_ = std::make_unique<QtGdiText>(font);
        }
        const int w = sampleFont_->TextWidth(L"ABC"), h = sampleFont_->Metrics().height;
        DrawClipped(client, sample, [&](QImage& cell, int ox, int oy) {
            sampleFont_->Draw(cell, ox + (sample.width() - w) / 2, oy + (sample.height() - h) / 2, L"ABC", Color(sampleText_), false);
        });
        if (arrow)
            QtSalSvg::Blend(client, sampleRight + (faceEnd - sampleRight - static_cast<int>(arrowSprite.width() * 0.6)) / 2,
                            faceTop + (faceBottom - faceTop - arrowSprite.height()) / 2, arrowSprite);
        if (focused)
            host_.Painter().FocusRect(client, rect_.adjusted(3, 3, -3, -3), rect_.topLeft());
        return;
    }
    if (icon_.IsValid())
        DrawIconPixels(client, r.left() + (faceWidth - icon_.size) / 2, r.top() + (r.height() - icon_.size) / 2, icon_, rect_);
    else if (!text_.empty())
    {
        const QtGdiText& text = TextFont();
        const int w = text.TextWidth(text_), h = text.Metrics().height;
        const int top = r.top() - 1, height = r.height() + 1;
        const SalRgb ink = c.dark ? (enabled ? c.text : c.grayText) : (enabled ? c.systemText : c.grayText);
        const QRect face(r.left(), top, faceWidth, height);
        const int localLeft = r.left() - rect_.left();
        const int dx = (2 * localLeft + faceWidth - w) / 2 - localLeft;
        DrawClipped(client, face, [&](QImage& cell, int ox, int oy) {
            text.Draw(cell, ox + dx, oy + height / 2 - h / 2, text_, Color(ink), !host_.KeyboardCues());
        });
    }
    if ((sallyFlags_ & SallyRightArrow) != 0)
    {
        const bool empty = !icon_.IsValid() && text_.empty();
        int left = empty ? rect_.adjusted(4, 4, -4, -4).left() + static_cast<int>(right.width() * 0.3) : faceRight;
        const int width = empty ? r.right() + 1 - left : right.width();
        QtSalSvg::Blend(client, left + (width - right.width()) / 2, r.top() + (r.height() - right.height()) / 2, right);
    }
    if ((sallyFlags_ & SallyMore) != 0)
        QtSalSvg::Blend(client, faceRight, r.top() + (r.height() - more.height()) / 2, more);
    if (focused)
        host_.Painter().FocusRect(client, rect_.adjusted(3, 3, -3, -3), rect_.topLeft());
}

int QtDialogPushButton::DropPartWidth() const
{
    return static_cast<int>(ButtonSprite(":/sally/arrow-down", true).width() * 1.6);
}

void QtDialogPushButton::Paint(QImage& client, bool focused) const
{
    if (sally_)
    {
        PaintSally(client, focused);
        return;
    }
    PaintPushButton(client, focused, Look(focused));
}

void QtDialogControl::PaintPushButton(QImage& client, bool focused, QtButtonLook look) const
{
    const QtControlPainter& painter = host_.Painter();
    SalRgb brush{};
    const bool ownBrush = host_.ButtonBrush(brush);
    if (ownBrush)
        Fill(client, rect_, brush);
    painter.PushButton(client, rect_, look, ownBrush);
    const QRect content = painter.PushButtonContent(rect_, look);
    if (!text_.empty())
    {
        const QtGdiText& text = TextFont();
        const int w = text.TextWidth(text_), h = text.Metrics().height;
        const int x = content.left() + (content.width() - w) / 2;
        const int y = content.top() + (content.height() - h) / 2;
        DrawClipped(client, rect_, [&](QImage& cell, int ox, int oy) {
            text.Draw(cell, ox + x - rect_.left(), oy + y - rect_.top(), text_, Color(painter.PushButtonTextColor(look)),
                      !host_.KeyboardCues());
        });
    }
    if (focused)
        painter.FocusRect(client, content, rect_.topLeft());
}

void QtDialogPushButton::SetDropPressed(bool pressed)
{
    dropPressed_ = pressed;
    host_.Repaint();
}

void QtDialogPushButton::KeyWishes(DialogKeyControl& key) const
{
    key.ownerDraw = sally_;
    if ((sallyFlags_ & SallyDropDown) != 0 && dropped_)
        key.wantsArrows = true;
}

bool QtDialogPushButton::KeyPress(int key, Qt::KeyboardModifiers, const std::wstring&)
{
    if ((sallyFlags_ & SallyDropDown) != 0 && dropped_ && (key == Qt::Key_Up || key == Qt::Key_Down))
    {
        dropped_(rect_, true);
        return true;
    }
    if (key != Qt::Key_Space)
        return false;
    spaceDown_ = true;
    pushed_ = true;
    host_.Repaint();
    return true;
}

void QtDialogPushButton::KeyRelease(int key)
{
    if (key != Qt::Key_Space || !spaceDown_)
        return;
    spaceDown_ = false;
    pushed_ = false;
    host_.Repaint();
    Click();
}

void QtDialogPushButton::MousePress(const QPoint& p, Qt::MouseButton button)
{
    if (button != Qt::LeftButton || !Enabled())
        return;
    host_.SetFocusToId(id_, true);
    if ((sallyFlags_ & SallyDropDown) != 0 && dropped_ && rect_.contains(p) &&
        p.x() >= rect_.left() + rect_.width() - DropPartWidth() - 1)
    {
        dropped_(rect_, false);
        return;
    }
    mouseDown_ = true;
    pushed_ = rect_.contains(p);
    host_.Repaint();
}

void QtDialogPushButton::MouseMove(const QPoint& p, Qt::MouseButtons)
{
    const bool inside = rect_.contains(p);
    bool changed = false;
    if (mouseDown_ && pushed_ != inside)
    {
        pushed_ = inside;
        changed = true;
    }
    if (hot_ != inside)
    {
        hot_ = inside;
        changed = true;
    }
    if (changed)
        host_.Repaint();
}

void QtDialogPushButton::MouseRelease(const QPoint& p, Qt::MouseButton button)
{
    if (button != Qt::LeftButton || !mouseDown_)
        return;
    mouseDown_ = false;
    const bool click = pushed_ && rect_.contains(p);
    pushed_ = false;
    host_.Repaint();
    if (click)
        Click();
}

void QtDialogPushButton::MouseLeave()
{
    if (hot_ || (pushed_ && mouseDown_))
    {
        hot_ = false;
        if (mouseDown_)
            pushed_ = false;
        host_.Repaint();
    }
}

void QtDialogPushButton::FocusChanged(bool focused)
{
    if (!focused && (pushed_ || spaceDown_))
    {
        pushed_ = spaceDown_ = false;
        host_.Repaint();
    }
}

void QtDialogPushButton::Click()
{
    if (!Enabled())
        return;
    if (sally_ && (sallyFlags_ & SallyCheckBox) != 0)
        checked_ = !checked_;
    host_.Command(id_);
}

SalAccessibleNode QtDialogPushButton::Accessible(bool focused) const
{
    SalAccessibleNode node = QtDialogControl::Accessible(focused);
    node.role = SalAccessibleRole::PushButton;
    node.keyboardShortcut = Shortcut(text_);
    node.defaultAction = L"Press";
    node.state.defaultButton = host_.IsShownDefault(this);
    node.state.pressed = pushed_ || (sally_ && (sallyFlags_ & SallyCheckBox) != 0 && checked_);
    node.state.focusable = true;
    return node;
}

namespace
{
ButtonLayoutRect LayoutRect(const QRect& r)
{
    return {r.left(), r.top(), r.right() + 1, r.bottom() + 1};
}
QRect ToQRect(const ButtonLayoutRect& r, const QPoint& origin)
{
    return QRect(origin.x() + r.left, origin.y() + r.top, r.Width(), r.Height());
}
SalRgb ThemedTextColor(bool named, SalRgb color, const QtControlColors& colors, bool enabled)
{
    if (named)
        return color;
    return enabled ? StaticText(colors) : colors.grayText;
}
}

void QtDialogCheck::SetChecked(bool checked)
{
    if (checked_ == checked && !mixed_)
        return;
    checked_ = checked;
    mixed_ = false;
    host_.Repaint();
}

void QtDialogCheck::SetCheckState(int state)
{
    checked_ = state == 1;
    mixed_ = state == 2 && ThreeState();
    host_.Repaint();
}

void QtDialogCheck::Paint(QImage& client, bool focused) const
{
    const QtControlPainter& painter = host_.Painter();
    const QtGdiText& text = TextFont();
    QtCheckLook look;
    look.radio = Radio();
    look.checked = checked_;
    look.mixed = mixed_;
    look.state = !Enabled() ? QtButtonLook::Disabled : pushed_ ? QtButtonLook::Pressed : hot_ ? QtButtonLook::Hot : QtButtonLook::Normal;
    if (style_ & 0x1000)
    {
        PaintPushButton(client, focused, checked_ && Enabled() ? QtButtonLook::Pressed : look.state);
        return;
    }
    Fill(client, rect_, host_.ThemedTabPage() && !painter.Colors().dark ? painter.Colors().window : painter.Colors().face);
    const QRect local(0, 0, rect_.width(), rect_.height());
    const QSize box = painter.CheckGlyphSize(look);
    if (painter.Colors().dark)
    {
        const QtGdiTextMetrics& m = text.Metrics();
        const ButtonLayoutRect clientBox = LayoutRect(local);
        const DarkCheckRadioLayout d = DarkCheckRadioLayoutFor(style_, clientBox, box.width(), box.height(), m.height, m.aveCharWidth);
        painter.CheckGlyph(client, ToQRect(d.glyph, rect_.topLeft()), look);
        if (!text_.empty() && d.text.right > d.text.left && d.text.bottom > d.text.top)
        {
            const QRect textRect = ToQRect(d.text, rect_.topLeft());
            const SalRgb ink = Enabled() ? painter.Colors().text : painter.Colors().grayText;
            if((style_&0x2000u)!=0)
            {
                const auto lines=WrapTextLines(text_,textRect.width(),[&text](const auto& s){return text.TextWidth(s);});
                DrawClipped(client,textRect,[&](QImage& cell,int ox,int oy){
                    for(size_t i=0;i<lines.size();++i)
                        text.Draw(cell,ox,oy+static_cast<int>(i)*m.height,lines[i],Color(ink),!host_.KeyboardCues());
                });
            }
            else
            {
            const std::wstring shown =
                DrawTextEndEllipsis(text_, textRect.width(), [&text](const std::wstring& s) { return text.PlainWidth(s); });
            DrawClipped(client, textRect, [&](QImage& cell, int ox, int oy) {
                text.Draw(cell, ox, oy + textRect.height() / 2 - m.height / 2, shown, Color(ink), !host_.KeyboardCues());
            });
            }
        }
        const ButtonLayoutRect focus = DarkCheckRadioFocus(d, clientBox);
        if (focused && focus.right > focus.left)
            painter.FocusRect(client, ToQRect(focus, rect_.topLeft()), rect_.topLeft());
        return;
    }
    const ThemedCheckLayout l = ThemedCheckButtonLayout(style_, false, LayoutRect(painter.CheckContent(local, look)), box.width(),
                                                        box.height(), text.PlainWidth(L"0"), text.TextWidth(text_),
                                                        text.Metrics().height);
    painter.CheckGlyph(client, ToQRect(l.box, rect_.topLeft()), look);
    SalRgb named;
    const bool hasColor = painter.CheckTextColor(look, named);
    if (!text_.empty())
        DrawClipped(client, rect_, [&](QImage& cell, int ox, int oy) {
            text.Draw(cell, ox + l.text.left, oy + l.text.top, text_, Color(ThemedTextColor(hasColor, named, painter.Colors(), Enabled())),
                      !host_.KeyboardCues());
        });
    if (focused)
        painter.FocusRect(client, ToQRect(l.focus, rect_.topLeft()), rect_.topLeft());
}

bool QtDialogCheck::KeyPress(int key, Qt::KeyboardModifiers, const std::wstring&)
{
    if (key != Qt::Key_Space)
        return false;
    spaceDown_ = true;
    pushed_ = true;
    host_.Repaint();
    return true;
}

void QtDialogCheck::KeyRelease(int key)
{
    if (key != Qt::Key_Space || !spaceDown_)
        return;
    spaceDown_ = false;
    pushed_ = false;
    Click();
}

void QtDialogCheck::MousePress(const QPoint& p, Qt::MouseButton button)
{
    if (button != Qt::LeftButton || !Enabled())
        return;
    host_.SetFocusToId(id_);
    mouseDown_ = true;
    pushed_ = rect_.contains(p);
    host_.Repaint();
}

void QtDialogCheck::MouseMove(const QPoint& p, Qt::MouseButtons)
{
    const bool inside = rect_.contains(p);
    if ((mouseDown_ && pushed_ != inside) || hot_ != inside)
    {
        if (mouseDown_)
            pushed_ = inside;
        hot_ = inside;
        host_.Repaint();
    }
}

void QtDialogCheck::MouseRelease(const QPoint& p, Qt::MouseButton button)
{
    if (button != Qt::LeftButton || !mouseDown_)
        return;
    mouseDown_ = false;
    const bool click = pushed_ && rect_.contains(p);
    pushed_ = false;
    host_.Repaint();
    if (click)
        Click();
}

void QtDialogCheck::MouseLeave()
{
    if (hot_)
    {
        hot_ = false;
        host_.Repaint();
    }
}

void QtDialogCheck::Click()
{
    if (!Enabled())
        return;
    if (!Automatic())
    {
        host_.Clicked(id_);
        return;
    }
    if (Radio())
        host_.CheckRadio(this);
    else if (ThreeState())
        SetCheckState((CheckState() + 1) % 3);
    else
        SetChecked(!checked_);
    host_.Clicked(id_);
}

SalAccessibleNode QtDialogCheck::Accessible(bool focused) const
{
    SalAccessibleNode node = QtDialogControl::Accessible(focused);
    node.role = Radio() ? SalAccessibleRole::RadioButton : SalAccessibleRole::CheckButton;
    node.keyboardShortcut = Shortcut(text_);
    node.defaultAction = Radio() ? L"Check" : (checked_ ? L"Uncheck" : L"Check");
    node.state.checked = checked_;
    node.state.mixed = CheckState() == 2;
    node.state.pressed = pushed_;
    node.state.focusable = true;
    return node;
}

QtDialogDateTime::QtDialogDateTime(QtDialogHost& host, const DialogControlLayout& item) : QtDialogControl(host, item)
{
    SalGetLocalTime(&value_);
}

QRect QtDialogDateTime::ClientRect() const
{
    return rect_.adjusted(2, 2, -2, -2);
}

QRect QtDialogDateTime::CheckRect() const
{
    const QRect c = ClientRect();
    const QSize glyph = host_.Painter().CheckGlyphSize(QtCheckLook{});
    return QRect(c.left() + 2, c.top() + (c.height() - glyph.height() + 1) / 2, glyph.width(), glyph.height());
}

QRect QtDialogDateTime::ButtonRect() const
{
    const QRect c = ClientRect();
    return TimeFormat() ? QRect(c.right() + 1 - 14, c.top(), 15, c.height()) : QRect(c.right() + 1 - 15, c.top(), 15, c.height());
}

void QtDialogDateTime::SetValue(const SYSTEMTIME& value, bool valid)
{
    if (valid || !ShowNone())
        value_ = value;
    valid_ = valid || !ShowNone();
    host_.Repaint();
}

bool QtDialogDateTime::Value(SYSTEMTIME& value) const
{
    value = value_;
    return valid_;
}

std::wstring QtDialogDateTime::Text() const
{
    return format_ ? format_(value_) : std::wstring();
}

namespace
{
DateTimeFieldValue FieldValue(const SYSTEMTIME& st)
{
    return DateTimeFieldValue{st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond};
}
}

std::vector<DateTimeField> QtDialogDateTime::Fields() const
{
    if (!format_)
        return {};
    const DateTimeFieldValue p = DateTimeFieldProbe();
    SYSTEMTIME probe{};
    probe.wYear = static_cast<WORD>(p.year);
    probe.wMonth = static_cast<WORD>(p.month);
    probe.wDay = static_cast<WORD>(p.day);
    probe.wDayOfWeek = 2;
    probe.wHour = static_cast<WORD>(p.hour);
    probe.wMinute = static_cast<WORD>(p.minute);
    probe.wSecond = static_cast<WORD>(p.second);
    const DateTimeFieldValue m = DateTimeFieldMonthProbe();
    SYSTEMTIME monthProbe = probe;
    monthProbe.wMonth = static_cast<WORD>(m.month);
    monthProbe.wDay = static_cast<WORD>(m.day);
    return DateTimeFieldsOf(format_(value_), format_(probe), TimeFormat(), format_(monthProbe));
}

std::vector<QRect> QtDialogDateTime::FieldRects(const std::vector<DateTimeField>& fields) const
{
    const QtGdiText& text = TextFont();
    const QRect inner = ClientRect();
    std::vector<QRect> rects;
    int left = inner.left() + (ShowNone() ? 18 : 2);
    for (const DateTimeField& field : fields)
    {
        const int width = text.PlainWidth(field.text);
        rects.emplace_back(left, inner.top(), width, inner.height());
        left += width;
    }
    return rects;
}

void QtDialogDateTime::Paint(QImage& client, bool focused) const
{
    const QtControlPainter& painter = host_.Painter();
    const QtControlColors& c = painter.Colors();
    painter.EditFrame(client, rect_, true, false);
    const QRect inner = ClientRect();
    Fill(client, inner, !Enabled() && !c.dark ? c.face : c.window);
    if (ShowNone())
    {
        QtCheckLook look;
        look.checked = valid_;
        painter.CheckGlyph(client, CheckRect(), look);
    }
#if defined(_WIN32)
    const bool drawn = valid_;
#else
    const bool drawn = true;
#endif
    if (drawn && format_)
    {
        const QtGdiText& text = TextFont();
        std::vector<DateTimeField> fields = Fields();
        const bool hasSelection = focused && valid_ && Enabled() && select_ >= 0 && select_ < static_cast<int>(fields.size());
        if (hasSelection && !entered_.empty())
            fields[static_cast<size_t>(select_)].text = entered_;
        const std::vector<QRect> rects = FieldRects(fields);
        const int height = text.Metrics().height;
        const int y = inner.top() + (inner.height() - height) / 2;
        const int end = ButtonRect().left();
        for (size_t i = 0; i < fields.size(); i++)
        {
            const QRect& r = rects[i];
            if (r.left() >= end)
                break;
            const bool selected = hasSelection && static_cast<int>(i) == select_;
            const QRect area(r.left(), r.top(), (std::min)(r.width(), end - r.left()), r.height());
            SalRgb ink = !Enabled() || !valid_ ? c.systemGrayText : c.windowText;
            if (selected)
            {
                Fill(client, QRect(area.left(), y, area.width(), height), SalRgb{50, 150, 250});
                ink = c.systemWindow;
            }
            DrawClipped(client, area, [&](QImage& cell, int ox, int oy) {
                text.Draw(cell, ox, oy + y - area.top(), fields[i].text, Color(ink), true);
            });
        }
    }
    if (TimeFormat())
    {
        const QRect b = ButtonRect();
        Fill(client, b, c.window);
        const int half = b.height() / 2;
        painter.UpDownArrow(client, QRect(b.left(), b.top(), b.width(), half), true, QtButtonLook::Normal);
        painter.UpDownArrow(client, QRect(b.left(), b.top() + half, b.width(), b.height() - half), false, QtButtonLook::Normal);
    }
    else
        painter.DropDownButton(client, ButtonRect(), Enabled() ? QtButtonLook::Normal : QtButtonLook::Disabled);
}

void QtDialogDateTime::Changed()
{
    host_.Repaint();
    host_.Clicked(id_);
}

void QtDialogDateTime::ApplyEntered()
{
    const std::vector<DateTimeField> fields = Fields();
    const std::wstring entered = entered_;
    entered_.clear();
    if (select_ < 0 || select_ >= static_cast<int>(fields.size()) || entered.empty())
        return;
    DateTimeFieldValue v = FieldValue(value_);
    if (!DateTimeFieldApply(fields[static_cast<size_t>(select_)].kind, entered, v))
        return;
    value_.wYear = static_cast<WORD>(v.year);
    value_.wMonth = static_cast<WORD>(v.month);
    value_.wDay = static_cast<WORD>(v.day);
    value_.wHour = static_cast<WORD>(v.hour);
    value_.wMinute = static_cast<WORD>(v.minute);
    value_.wSecond = static_cast<WORD>(v.second);
    valid_ = true;
    Changed();
}

void QtDialogDateTime::Select(int field)
{
    ApplyEntered();
    select_ = field;
    entered_.clear();
    host_.Repaint();
}

void QtDialogDateTime::Step(int delta)
{
    const std::vector<DateTimeField> fields = Fields();
    if (select_ < 0 || select_ >= static_cast<int>(fields.size()))
        return;
    entered_.clear();
    DateTimeFieldValue v = FieldValue(value_);
    DateTimeFieldStep(fields[static_cast<size_t>(select_)].kind, delta, v);
    value_.wYear = static_cast<WORD>(v.year);
    value_.wMonth = static_cast<WORD>(v.month);
    value_.wDay = static_cast<WORD>(v.day);
    value_.wHour = static_cast<WORD>(v.hour);
    value_.wMinute = static_cast<WORD>(v.minute);
    value_.wSecond = static_cast<WORD>(v.second);
    Changed();
}

void QtDialogDateTime::FocusChanged(bool focused)
{
    if (!focused)
        Select(-1);
}

void QtDialogDateTime::KeyWishes(DialogKeyControl& key) const
{
    key.wantsArrows = true;
    key.wantsChars = true;
}

bool QtDialogDateTime::KeyPress(int key, Qt::KeyboardModifiers modifiers, const std::wstring& text)
{
    if (!Enabled())
        return false;
    if (key == Qt::Key_Space && ShowNone())
    {
        valid_ = !valid_;
        Changed();
        return true;
    }
    if (!TimeFormat() &&
        ((key == Qt::Key_Down && (modifiers & Qt::AltModifier) != 0) || key == Qt::Key_F4))
    {
        OpenCalendar();
        return true;
    }
    if (key == Qt::Key_Up || key == Qt::Key_Down || key == Qt::Key_Plus || key == Qt::Key_Minus)
    {
        Step(key == Qt::Key_Up || key == Qt::Key_Plus ? 1 : -1);
        return true;
    }
    if (key == Qt::Key_Left || key == Qt::Key_Right)
    {
        const int next = DateTimeFieldMove(Fields(), select_, key == Qt::Key_Right ? 1 : -1);
        if (next != select_)
            Select(next);
        return true;
    }
    if ((modifiers & (Qt::ControlModifier | Qt::AltModifier)) != 0)
        return false;
    std::wstring typed = text;
    if (typed.empty() && key >= Qt::Key_0 && key <= Qt::Key_9)
        typed = std::wstring(1, static_cast<wchar_t>(L'0' + (key - Qt::Key_0)));
    else if (typed.empty() && (key == Qt::Key_A || key == Qt::Key_P))
        typed = key == Qt::Key_A ? L"a" : L"p";
    if (typed.size() != 1)
        return false;
    const std::vector<DateTimeField> fields = Fields();
    if (select_ < 0 || select_ >= static_cast<int>(fields.size()))
        return typed[0] >= L'0' && typed[0] <= L'9';
    const DateTimeFieldKind kind = fields[static_cast<size_t>(select_)].kind;
    if (kind == DateTimeFieldKind::AmPm)
    {
        entered_ = typed;
        ApplyEntered();
        host_.Repaint();
        return true;
    }
    if (typed[0] < L'0' || typed[0] > L'9')
        return false;
    entered_ += typed;
    if (static_cast<int>(entered_.size()) >= DateTimeFieldMaxChars(kind, entered_))
        ApplyEntered();
    host_.Repaint();
    return true;
}

void QtDialogDateTime::MousePress(const QPoint& p, Qt::MouseButton button)
{
    if (button != Qt::LeftButton || !Enabled())
        return;
    host_.SetFocusToId(id_);
    if (ShowNone() && QRect(ClientRect().left(), ClientRect().top(), 18, ClientRect().height()).contains(p))
    {
        valid_ = !valid_;
        Changed();
        return;
    }
    if (ButtonRect().contains(p))
    {
        if (TimeFormat())
            Step(p.y() < ButtonRect().top() + ButtonRect().height() / 2 ? 1 : -1);
        else
            OpenCalendar();
        host_.Repaint();
        return;
    }
    const std::vector<DateTimeField> fields = Fields();
    const std::vector<QRect> rects = FieldRects(fields);
    int hit = static_cast<int>(fields.size()) - 1;
    for (size_t i = 0; i < rects.size(); i++)
        if (rects[i].contains(p))
        {
            hit = static_cast<int>(i);
            while (hit >= 0 && fields[static_cast<size_t>(hit)].kind == DateTimeFieldKind::Literal)
                hit--;
            if (hit < 0)
            {
                host_.Repaint();
                return;
            }
            break;
        }
    Select(hit);
}

void QtDialogDateTime::OpenCalendar()
{
    if (TimeFormat() || !Enabled())
        return;
    ApplyEntered();
    const QDate initial(value_.wYear ? value_.wYear : QDate::currentDate().year(),
                        value_.wMonth ? value_.wMonth : QDate::currentDate().month(),
                        value_.wDay ? value_.wDay : QDate::currentDate().day());
    auto* popup = new QtMonthCalendarPopup(
        initial,
        host_.Painter().Colors(),
        TextFont(),
        [this](const QDate& picked) {
            if (!picked.isValid())
                return;
            value_.wYear = static_cast<WORD>(picked.year());
            value_.wMonth = static_cast<WORD>(picked.month());
            value_.wDay = static_cast<WORD>(picked.day());
            value_.wDayOfWeek = static_cast<WORD>(picked.dayOfWeek() % 7);
            valid_ = true;
            Changed();
            host_.Repaint();
        },
        &host_);
    popup->ShowUnder(host_.mapToGlobal(QPoint(rect_.left(), rect_.bottom() + 1)));
}

SalAccessibleNode QtDialogDateTime::Accessible(bool focused) const
{
    SalAccessibleNode node = QtDialogControl::Accessible(focused);
    node.role = SalAccessibleRole::Client;
    node.name.clear();
    node.value = Text();
    node.state.checked = ShowNone() && valid_;
    node.state.focusable = true;
    return node;
}

namespace
{
constexpr std::uint16_t HotKeyShift = 0x0100, HotKeyControl = 0x0200, HotKeyAlt = 0x0400, HotKeyExtended = 0x0800;
std::uint16_t HotKeyModifiers(Qt::KeyboardModifiers m)
{
    return static_cast<std::uint16_t>((m & Qt::ShiftModifier ? HotKeyShift : 0) | (m & Qt::ControlModifier ? HotKeyControl : 0) |
                                      (m & Qt::AltModifier ? HotKeyAlt : 0));
}
std::uint16_t HotKeyModifier(int key)
{
    return key == Qt::Key_Shift ? HotKeyShift : key == Qt::Key_Control ? HotKeyControl : key == Qt::Key_Alt ? HotKeyAlt : std::uint16_t{0};
}
}

std::wstring QtDialogHotKey::Text() const
{
    const std::uint16_t key = hotKey_ != 0 ? hotKey_ : held_;
    std::wstring text;
    if ((key & HotKeyControl) != 0)
        text += L"Ctrl + ";
    if ((key & HotKeyShift) != 0)
        text += L"Shift + ";
    if ((key & HotKeyAlt) != 0)
        text += L"Alt + ";
    commands::Chord chord{static_cast<uint16_t>(key & 0xFF), static_cast<uint16_t>((key & HotKeyExtended) != 0 ? commands::Extended : 0)};
    if (chord.Key != 0)
        text += QtActionChordText(chord);
    return text.empty() ? empty_ : text;
}

void QtDialogHotKey::SetHotKey(std::uint16_t hotKey)
{
    hotKey_ = hotKey;
    held_ = 0;
    host_.Repaint();
}

void QtDialogHotKey::Take(std::uint16_t hotKey)
{
    const bool changed = hotKey_ != hotKey;
    hotKey_ = hotKey;
    host_.Repaint();
    if (changed)
        host_.EditUpdated(id_);
}

bool QtDialogHotKey::FirstKey(const QKeyEvent& event)
{
    switch (event.key())
    {
    case Qt::Key_Tab:
    case Qt::Key_Backtab:
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Escape:
        return false;
    case Qt::Key_Backspace:
    case Qt::Key_Delete:
    case Qt::Key_Space:
        Take(0);
        return true;
    default:
        break;
    }
    held_ = HotKeyModifiers(event.modifiers()) | HotKeyModifier(event.key());
    if (HotKeyModifier(event.key()) != 0)
    {
        Take(0);
        return true;
    }
    commands::Chord chord = QtActionChord(event);
#ifndef _WIN32
    if ((event.modifiers() & Qt::KeypadModifier) == 0)
        if (const unsigned key = QtSignKey(event.key()); key != 0)
            chord.Key = static_cast<std::uint16_t>(key);
#endif
    if (chord.Key == 0)
        return false;
    Take(static_cast<std::uint16_t>(chord.Key | held_ | ((chord.Modifiers & commands::Extended) != 0 ? HotKeyExtended : 0)));
    return true;
}

void QtDialogHotKey::KeyUp(const QKeyEvent& event)
{
    held_ = static_cast<std::uint16_t>(held_ & ~HotKeyModifier(event.key()));
    host_.Repaint();
}

void QtDialogHotKey::FocusChanged(bool)
{
    held_ = 0;
    host_.Repaint();
}

void QtDialogHotKey::MousePress(const QPoint&, Qt::MouseButton button)
{
    if (button == Qt::LeftButton && Enabled())
        host_.SetFocusToId(id_);
}

void QtDialogHotKey::Paint(QImage& client, bool focused) const
{
    const QtControlPainter& painter = host_.Painter();
    const QtControlColors& c = painter.Colors();
    painter.EditFrame(client, rect_, Enabled(), focused);
    const QRect inner = rect_.adjusted(2, 2, -2, -2);
    Fill(client, inner, !Enabled() && !c.dark ? c.face : c.window);
    const QtGdiText& font = TextFont();
    const std::wstring text = Text();
    DrawClipped(client, inner, [&](QImage& cell, int ox, int oy) {
        font.Draw(cell, ox + 1, oy + 1, text, Color(Enabled() ? c.windowText : c.systemGrayText), true);
        if (focused)
            Fill(cell, QRect(ox + 1 + font.PlainWidth(text), oy + 1, 1, font.Metrics().height), c.windowText);
    });
}

SalAccessibleNode QtDialogHotKey::Accessible(bool focused) const
{
    SalAccessibleNode node = QtDialogControl::Accessible(focused);
    node.role = SalAccessibleRole::HotKeyField;
    node.name.clear();
    node.value = Text();
    node.state.focusable = true;
    return node;
}

void QtDialogTrackBar::SetRange(int minimum, int maximum)
{
    minimum_ = minimum;
    maximum_ = std::max(minimum, maximum);
    SetPosition(position_);
}

void QtDialogTrackBar::SetPosition(int position)
{
    position = std::clamp(position, minimum_, maximum_);
    if (position == position_)
        return;
    position_ = position;
    host_.Repaint();
}

void QtDialogTrackBar::Move(int position)
{
    const int before = position_;
    SetPosition(position);
    if (position_ != before && moved_)
        moved_(position_);
}

QRect QtDialogTrackBar::ThumbRect() const
{
    const int height = std::min(21, rect_.height()), width = 11, room = std::max(0, rect_.width() - width);
    const int range = maximum_ - minimum_;
    const int at = range > 0 ? (room * (position_ - minimum_) + range / 2) / range : 0;
    return QRect(rect_.left() + at, rect_.top() + (rect_.height() - height) / 2, width, height);
}

void QtDialogTrackBar::Paint(QImage& client, bool focused) const
{
    const QRect channel(rect_.left() + 5, rect_.center().y() - 1, std::max(1, rect_.width() - 10), 4);
    const QtButtonLook look = !Enabled() ? QtButtonLook::Disabled : grabbed_ >= 0 ? QtButtonLook::Pressed : hot_ ? QtButtonLook::Hot : QtButtonLook::Normal;
    host_.Painter().TrackBar(client, channel, ThumbRect(), look, focused);
    if (focused)
        host_.Painter().FocusRect(client, rect_);
}

bool QtDialogTrackBar::KeyPress(int key, Qt::KeyboardModifiers, const std::wstring&)
{
    const int page = std::max(1, (maximum_ - minimum_) / 5);
    switch (key)
    {
    case Qt::Key_Left:
    case Qt::Key_Up: Move(position_ - 1); return true;
    case Qt::Key_Right:
    case Qt::Key_Down: Move(position_ + 1); return true;
    case Qt::Key_PageUp: Move(position_ - page); return true;
    case Qt::Key_PageDown: Move(position_ + page); return true;
    case Qt::Key_Home: Move(minimum_); return true;
    case Qt::Key_End: Move(maximum_); return true;
    default: return false;
    }
}

void QtDialogTrackBar::MousePress(const QPoint& p, Qt::MouseButton button)
{
    if (button != Qt::LeftButton || !Enabled())
        return;
    host_.SetFocusToId(id_);
    const QRect thumb = ThumbRect();
    if (thumb.contains(p))
        grabbed_ = p.x() - thumb.left();
    else
        Move(position_ + (p.x() < thumb.left() ? -1 : 1) * std::max(1, (maximum_ - minimum_) / 5));
    host_.Repaint();
}

void QtDialogTrackBar::MouseMove(const QPoint& p, Qt::MouseButtons buttons)
{
    if (grabbed_ >= 0 && (buttons & Qt::LeftButton))
    {
        const int room = std::max(1, rect_.width() - ThumbRect().width()), range = maximum_ - minimum_;
        const int at = std::clamp(p.x() - grabbed_ - rect_.left(), 0, room);
        Move(minimum_ + (at * range + room / 2) / room);
        return;
    }
    if (const bool hot = ThumbRect().contains(p); hot != hot_)
    {
        hot_ = hot;
        host_.Repaint();
    }
}

void QtDialogTrackBar::MouseRelease(const QPoint&, Qt::MouseButton)
{
    grabbed_ = -1;
    host_.Repaint();
}

void QtDialogTrackBar::MouseLeave()
{
    hot_ = false;
    host_.Repaint();
}

SalAccessibleNode QtDialogTrackBar::Accessible(bool focused) const
{
    SalAccessibleNode node = QtDialogControl::Accessible(focused);
    node.role = SalAccessibleRole::Slider;
    node.name.clear();
    node.value = std::to_wstring(position_);
    node.state.focusable = true;
    return node;
}

QtDialogUpDown::QtDialogUpDown(QtDialogHost& host, const DialogControlLayout& item, std::uint32_t buddyId, int minimum, int maximum)
    : QtDialogControl(host, item), buddyId_(buddyId), minimum_(minimum), maximum_(maximum)
{
    if (auto* buddy = dynamic_cast<QtDialogEdit*>(host_.Control(buddyId_)))
        buddy->SetKeyHook([this](int key) {
            if (!Enabled() || (key != Qt::Key_Up && key != Qt::Key_Down))
                return false;
            Step(key == Qt::Key_Up ? 1 : -1);
            return true;
        });
}

QtDialogUpDown::~QtDialogUpDown() = default;

QRect QtDialogUpDown::ArrowRect(bool up) const
{
    QRect r = rect_.adjusted(0, 1, -1, -1);
    const int half = r.height() / 2;
    return up ? QRect(r.left(), r.top(), r.width(), half) : QRect(r.left(), r.top() + half, r.width(), r.height() - half);
}

void QtDialogUpDown::Paint(QImage& client, bool) const
{
    const QtControlPainter& painter = host_.Painter();
    if (const QtDialogControl* buddy = host_.Control(buddyId_))
    {
        QRect stretched = buddy->Rect();
        stretched.setRight(rect_.right());
        painter.UpDownBuddyBackground(client, stretched, rect_);
    }
    for (bool up : {true, false})
    {
        const int which = up ? 1 : 2;
        const QtButtonLook look = !Enabled()           ? QtButtonLook::Disabled
                                  : pressed_ == which ? QtButtonLook::Pressed
                                  : hot_ == which     ? QtButtonLook::Hot
                                                      : QtButtonLook::Normal;
        painter.UpDownArrow(client, ArrowRect(up), up, look);
    }
}

void QtDialogUpDown::Step(int delta)
{
    QtDialogControl* buddy = host_.Control(buddyId_);
    if (buddy == nullptr)
        return;
    long long value = 0;
    for (wchar_t c : buddy->Text())
        if (c >= L'0' && c <= L'9')
            value = value * 10 + (c - L'0');
    value += delta;
    if (value < minimum_)
        value = minimum_;
    if (value > maximum_)
        value = maximum_;
    buddy->SetText(std::to_wstring(value));
    host_.EditUpdated(buddyId_);
}

void QtDialogUpDown::MousePress(const QPoint& p, Qt::MouseButton button)
{
    if (button != Qt::LeftButton || !Enabled())
        return;
    pressed_ = ArrowRect(true).contains(p) ? 1 : ArrowRect(false).contains(p) ? 2 : 0;
    if (pressed_ == 0)
        return;
    host_.SetFocusToId(buddyId_);
    Step(pressed_ == 1 ? 1 : -1);
    repeat_ = std::make_unique<QTimer>();
    repeat_->setInterval(500);
    QObject::connect(repeat_.get(), &QTimer::timeout, [this]() {
        repeat_->setInterval(50);
        if (pressed_ != 0)
            Step(pressed_ == 1 ? 1 : -1);
    });
    repeat_->start();
    host_.Repaint();
}

void QtDialogUpDown::MouseMove(const QPoint& p, Qt::MouseButtons)
{
    const int hot = ArrowRect(true).contains(p) ? 1 : ArrowRect(false).contains(p) ? 2 : 0;
    if (hot != hot_)
    {
        hot_ = hot;
        host_.Repaint();
    }
}

void QtDialogUpDown::MouseRelease(const QPoint&, Qt::MouseButton)
{
    pressed_ = 0;
    repeat_.reset();
    host_.Repaint();
}

void QtDialogUpDown::MouseLeave()
{
    hot_ = 0;
    host_.Repaint();
}

SalAccessibleNode QtDialogUpDown::Accessible(bool focused) const
{
    SalAccessibleNode node = QtDialogControl::Accessible(focused);
    node.role = SalAccessibleRole::SpinButton;
    return node;
}

void QtDialogGroupBox::Paint(QImage& client, bool) const
{
    if (host_.Painter().Colors().dark && host_.DarkGroupBoxes())
    {
        const QtControlColors& c = host_.Painter().Colors();
        const QtGdiText& text = TextFont();
        const QtGdiTextMetrics tm = text.Metrics();
        const int frameTop = std::max(1, (tm.height + 1) / 2);
        const QRect r = rect_;
        const SalRgb border = MainFrameDarkPalette.Border;
        {
            QPainter p(&client);
            p.setPen(QColor(border.R, border.G, border.B));
            const int top = r.top() + std::min(r.height() - 1, frameTop);
            const int right = r.right(), bottom = r.bottom();
            p.drawLine(r.left(), top, right, top);
            p.drawLine(right, top, right, bottom);
            p.drawLine(right, bottom, r.left(), bottom);
            p.drawLine(r.left(), bottom, r.left(), top);
        }
        if (!text_.empty())
        {
            const int margin = std::max(7, tm.aveCharWidth), pad = std::max(2, tm.aveCharWidth / 2);
            int width = std::min(text.TextWidth(text_), std::max(0, r.width() - 2 * margin));
            const int left = margin;
            const int calcHeight = tm.height + 4;
            const int textHeight = std::max(tm.height, calcHeight / 2 - tm.height / 2 + tm.height);
            const QRect gap(r.left() + std::max(0, left - pad), r.top(), std::min(r.width(), left + width + pad) - std::max(0, left - pad),
                            std::min(r.height(), std::max(textHeight, frameTop + 2)));
            Fill(client, gap, c.face);
            const QRect caption(r.left() + left, r.top(), std::min(r.width() - margin, left + width) - left, gap.height());
            DrawClipped(client, caption, [&](QImage& cell, int ox, int oy) {
                text.Draw(cell, ox, oy + caption.height() / 2 - tm.height / 2, text_,
                          Color(Enabled() ? c.text : c.grayText), !host_.KeyboardCues());
            });
        }
        return;
    }
    const QtControlPainter& painter = host_.Painter();
    const QtGdiText& text = TextFont();
    const ThemedGroupBoxLayout l = ThemedGroupBoxLayoutFor(style_, {0, 0, rect_.width(), rect_.height()}, text.Metrics().height,
                                                         text.TextWidth(text_), text.Metrics().height);
    const QRect frame = ToQRect(l.frame, rect_.topLeft());
    const QRect caption = text_.empty() ? QRect() : ToQRect(l.text, rect_.topLeft());
    painter.GroupBoxFrame(client, frame, caption, Enabled());
    if (!text_.empty())
    {
        SalRgb named;
        const bool hasColor = painter.GroupBoxTextColor(Enabled(), named);
        const QtControlColors& c = painter.Colors();
        Fill(client, caption, host_.ThemedTabPage() && !c.dark ? c.window : c.face);
        DrawClipped(client, caption, [&](QImage& cell, int ox, int oy) {
            text.Draw(cell, ox, oy, text_, Color(ThemedTextColor(hasColor, named, painter.Colors(), Enabled())),
                      !host_.KeyboardCues());
        });
    }
}

SalAccessibleNode QtDialogGroupBox::Accessible(bool focused) const
{
    SalAccessibleNode node = QtDialogControl::Accessible(focused);
    node.role = SalAccessibleRole::Grouping;
    return node;
}

int QtDialogLink::TextWidth() const
{
    return std::min(TextFont().PlainWidth(text_) + 1, rect_.width());
}

int QtDialogLink::XOffset() const
{
    const std::uint32_t align = style_ & 0x3;
    if (align == 1)
        return (rect_.width() - TextWidth()) / 2;
    if (align == 2)
        return rect_.width() - TextWidth();
    return 0;
}

void QtDialogLink::Paint(QImage& client, bool focused) const
{
    const QtControlColors& c = host_.Painter().Colors();
    Fill(client, rect_, host_.StaticOnWindow(id_) && !c.dark ? c.window : c.face);
    const QtGdiText& text = TextFont();
    const bool hyperlink = static_cast<bool>(action_);
    const QColor ink = !Enabled() ? Color(c.grayText)
                       : hyperlink ? (c.dark ? QColor(88, 166, 255) : QColor(0, 0, 255))
                                   : Color(StaticText(c));
    const int x = XOffset(), width = TextWidth();
    DrawClipped(client, rect_, [&](QImage& cell, int ox, int oy) {
        text.DrawPlain(cell, ox + x, oy, text_, ink);
        QPainter painter(&cell);
        if (hyperlink && underline_)
            painter.fillRect(ox + x, oy + text.Metrics().ascent + 1, std::min(text.PlainWidth(text_), width), 1, ink);
        else if (!hyperlink)
            for (int i = 0; i < width; i++)
                if (i % 6 < 3)
                    painter.fillRect(ox + x + i, oy + rect_.height() - 1, 1, 1, ink);
    });
    if (focused)
    {
        const int height = std::min(text.Metrics().height, rect_.height());
        host_.Painter().FocusRect(client, QRect(rect_.left() + x, rect_.top(), width, height), rect_.topLeft());
    }
}

void QtDialogLink::KeyWishes(DialogKeyControl& key) const
{
    key.wantsArrows = true;
}

std::function<void(const QPoint& at, std::function<void()> copy)> QtDialogLink::copyMenu;

void QtDialogLink::OpenCopyMenu(const QPoint& at)
{
    if (copyMenu)
        copyMenu(at, [text = hint_.empty() ? Text() : hint_] { QGuiApplication::clipboard()->setText(QString::fromStdWString(text)); });
}

bool QtDialogLink::KeyPress(int key, Qt::KeyboardModifiers modifiers, const std::wstring&)
{
    if (key == Qt::Key_Menu || (key == Qt::Key_F10 && modifiers == Qt::ShiftModifier))
    {
        OpenCopyMenu(host_.mapToGlobal(QPoint(rect_.left(), rect_.bottom() + 1)));
        return true;
    }
    if (key == Qt::Key_Space || key == Qt::Key_Up || key == Qt::Key_Down)
    {
        ShowHint();
        return true;
    }
    return false;
}

void QtDialogLink::MousePress(const QPoint& p, Qt::MouseButton button)
{
    if ((button != Qt::LeftButton && button != Qt::RightButton) || !HitTest(p))
        return;
    host_.SetFocusToId(id_);
    if (button == Qt::LeftButton)
        ShowHint();
}

void QtDialogLink::MouseRelease(const QPoint& p, Qt::MouseButton button)
{
    if (button == Qt::RightButton && HitTest(p))
        OpenCopyMenu(host_.mapToGlobal(p));
}

bool QtDialogLink::HitTest(const QPoint& p) const
{
    const QRect r(rect_.left() + XOffset(), rect_.top(), TextWidth(), TextFont().Metrics().height);
    return r.contains(p);
}

void QtDialogLink::ShowHint()
{
    if (action_)
    {
        action_();
        return;
    }
    if (showHint_)
        showHint_(host_.mapToGlobal(QPoint(rect_.left() + XOffset(), rect_.top() + rect_.height())));
}

SalAccessibleNode QtDialogLink::Accessible(bool focused) const
{
    SalAccessibleNode node = QtDialogControl::Accessible(focused);
    node.role = SalAccessibleRole::Link;
    node.defaultAction = action_ ? L"Open" : L"Show hint";
    node.state.focusable = true;
    return node;
}

QtDialogEdit::QtDialogEdit(QtDialogHost& host, const DialogControlLayout& item)
    : QtDialogControl(host, item), readOnly_((item.style & 0x0800) != 0),
      multiline_((item.style & 0x0004) != 0 && (item.style & 0x0080) == 0)
{
    line_.SetText(item.control->Text);
    if ((item.style & 0x0020) != 0)
        line_.SetPasswordMask(L'\x25CF');
}

QRect QtDialogEdit::ClientRect() const
{
    return (style_ & 0x00800000) != 0 ? rect_.adjusted(1, 1, -1, -1) : rect_;
}

QRect QtDialogEdit::FormatRect() const
{
    const QRect client = ClientRect().adjusted(0,0,-trailingSpace_,0);
    if ((style_ & 0x00800000) == 0)
        return client;
    const int bw = 1 + 1, bh = 1 + 1;
    QRect format = client.adjusted(bw, 0, -bw, 0);
    if (format.height() >= Font().Metrics().height + 2 * bh)
        format.adjust(0, bh, 0, -bh);
    return format;
}

void QtDialogEdit::Layout() const
{
    LayoutLine(line_);
}

void QtDialogEdit::LayoutLine(QtEditLine& line) const
{
    const int average = font_ != nullptr
                            ? DialogBaseUnitsFromFont(font_->PlainWidth(L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"),
                                                      font_->Metrics().height)
                                  .x
                            : host_.BaseUnits().x;
    line.SetLayout(&Font(), beforeLayout_ ? 0 : average / 2, beforeLayout_ ? 0 : average - average / 2, FormatRect().width());
}

void QtDialogEdit::SetFont(const QtMenuFontSpec& font)
{
    font_ = std::make_unique<QtGdiText>(font);
    Layout();
    host_.Repaint();
}

void QtDialogEdit::SetText(const std::wstring& text)
{
    Layout();
    line_.SetText(text);
    firstLine_ = 0;
    host_.Repaint();
}

void QtDialogEdit::Paint(QImage& client, bool focused) const
{
    const QtControlPainter& painter = host_.Painter();
    const QtControlColors& c = painter.Colors();
    const QRect inner = ClientRect();
    if (inner != rect_)
        painter.EditFrame(client, rect_, Enabled(), readOnly_);
    const bool still = readOnly_ || !Enabled();
    const bool darkEdge = c.dark && (style_ & 0x00800000) != 0;
    const bool stillOnWindow = still && !c.dark && host_.ThemedTabPage();
    const bool unpaintedEdge = darkEdge && beforeLayout_ && host_.ClipsChildren() && !still;
    Fill(client, inner, unpaintedEdge ? c.systemWindow : (still || darkEdge ? c.face : c.window));
    Fill(client, inner != rect_ ? inner.adjusted(1, 1, -1, -1) : inner, still && !c.dark && !stillOnWindow ? c.face : c.window);
    Layout();
    const QRect format = FormatRect();
    if (multiline_)
        PaintLines(client, format);
    else if (!cue_.empty() && line_.Text().empty())
    {
        QtEditLine hint;
        LayoutLine(hint);
        hint.SetText(cue_);
        hint.Paint(client, format, format.top(), {Color(c.systemGrayText), Color(c.systemGrayText), Color(c.highlight), Color(c.highlightText)},
                   false, Enabled(), false);
    }
    if (!multiline_)
        line_.Paint(client, format, format.top(), {Color(c.windowText), Color(c.systemGrayText), Color(c.highlight), Color(c.highlightText)},
                    focused, Enabled(), focused);
    painter.EditOverlay(client, rect_);
}

QtDialogEdit::WrappedView QtDialogEdit::Wrapped(const QRect& format) const
{
    const QtGdiText& font = Font();
    const int average = font_ != nullptr
                            ? DialogBaseUnitsFromFont(font_->PlainWidth(L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"),
                                                      font_->Metrics().height)
                                  .x
                            : host_.BaseUnits().x;
    WrappedView view;
    view.left = beforeLayout_ ? 0 : average / 2;
    view.right = beforeLayout_ ? 0 : average - average / 2;
    const int scroll = (style_ & 0x00200000) ? host_.ScrollWidth() : 0;
    view.width = std::max(0, format.width() - scroll);
    view.lines = WrapEditLines(line_.Text(), view.width - view.left - view.right, font.Metrics().aveCharWidth,
                               [&font](const std::wstring& part) { return font.PlainWidth(part); });
    view.visible = std::max(1, format.height() / std::max(1, font.Metrics().height));
    if (scroll)
        view.bar = QRect(format.left() + view.width, format.top(), scroll, format.height());
    return view;
}

ScrollBarInfo QtDialogEdit::WrappedInfo(const WrappedView& view) const
{
    const int last = std::max(0, static_cast<int>(view.lines.size()) - view.visible);
    return ScrollBarNormalized(0, std::max(0, static_cast<int>(view.lines.size()) - 1), view.visible,
                               std::clamp(firstLine_, 0, last), true);
}

void QtDialogEdit::ScrollToLine(int first)
{
    const WrappedView view = Wrapped(FormatRect());
    const int to = std::clamp(first, 0, std::max(0, static_cast<int>(view.lines.size()) - view.visible));
    if (to == firstLine_)
        return;
    firstLine_ = to;
    host_.Repaint();
}

void QtDialogEdit::PaintLines(QImage& client, const QRect& format) const
{
    const QtControlColors& c = host_.Painter().Colors();
    const QtGdiText& font = Font();
    const WrappedView view = Wrapped(format);
    const int lineHeight = std::max(1, font.Metrics().height);
    const std::wstring& text = line_.Text();
    const ScrollBarInfo info = WrappedInfo(view);
    for (int i = 0; i < view.visible && static_cast<size_t>(info.pos + i) < view.lines.size(); i++)
    {
        const EditWrappedLine& wrapped = view.lines[static_cast<size_t>(info.pos + i)];
        QtEditLine line;
        line.SetLayout(&font, view.left, view.right, view.width);
        line.SetText(text.substr(wrapped.start, wrapped.length));
        const QRect area(format.left(), format.top() + i * lineHeight, view.width, lineHeight);
        line.Paint(client, area, area.top(), {Color(c.windowText), Color(c.systemGrayText), Color(c.highlight), Color(c.highlightText)},
                   false, Enabled(), false);
    }
    if (!view.bar.isEmpty())
    {
        QtScrollBarLook look;
        look.vertical = true;
        look.window = true;
        look.dragging = thumbDrag_;
        look.enabled = Enabled();
        look.parts = ScrollBarLayoutFor(view.bar.height(), view.bar.width(), ScrollBarMinThumb96, info);
        host_.Painter().ScrollBar(client, view.bar, look);
    }
}

bool QtDialogEdit::Wheel(const QPoint&, const QPoint& angleDelta)
{
    if (!multiline_ || !Enabled() || angleDelta.y() == 0 || (style_ & 0x00200000) == 0)
        return false;
    ScrollToLine(WrappedInfo(Wrapped(FormatRect())).pos - PaneWheelLines(wheelY_, angleDelta.y(), 3));
    return true;
}

void QtDialogEdit::ReplaceSelection(const std::wstring& text, int back)
{
    Layout();
    line_.Replace(text);
    if (back > 0)
    {
        const int caret = std::max(0, line_.Caret() - back);
        line_.SetSelection(caret, caret);
    }
    host_.Repaint();
}

void QtDialogEdit::KeyWishes(DialogKeyControl& key) const
{
    key.wantsArrows = true;
    key.wantsChars = !readOnly_;
}

bool QtDialogEdit::KeyPress(int key, Qt::KeyboardModifiers modifiers, const std::wstring& text)
{
    if (keyHook_ && (modifiers & (Qt::AltModifier | Qt::ControlModifier)) == 0 && keyHook_(key))
        return true;
    if ((style_ & 0x2000) != 0 && !text.empty() && text[0] >= 32 && (modifiers & Qt::ControlModifier) == 0 &&
        !(text[0] >= L'0' && text[0] <= L'9'))
        return true;
    Layout();
    const std::wstring before = line_.Text();
    const int start = line_.SelectionStart(), end = line_.SelectionEnd();
    bool changed = false;
    const bool taken = line_.KeyPress(key, modifiers, text, changed);
    if (changed && readOnly_)
    {
        line_.SetText(before);
        line_.SetSelection(start, end);
    }
    else if (changed && line_.Text() != before)
        host_.EditUpdated(id_);
    if (taken)
        host_.Repaint();
    return taken;
}

void QtDialogEdit::MousePress(const QPoint& p, Qt::MouseButton button)
{
    if (button != Qt::LeftButton || !Enabled())
        return;
    if (multiline_)
    {
        const WrappedView view = Wrapped(FormatRect());
        if (view.bar.contains(p))
        {
            const ScrollBarInfo info = WrappedInfo(view);
            if (info.disabled)
                return;
            const ScrollBarParts parts = ScrollBarLayoutFor(view.bar.height(), view.bar.width(), ScrollBarMinThumb96, info);
            const int at = p.y() - view.bar.top();
            switch (ScrollBarHitTest(view.bar.height(), parts, at))
            {
            case ScrollBarHit::TopArrow:
                ScrollToLine(info.pos - 1);
                break;
            case ScrollBarHit::BottomArrow:
                ScrollToLine(info.pos + 1);
                break;
            case ScrollBarHit::TopTrack:
                ScrollToLine(info.pos - view.visible);
                break;
            case ScrollBarHit::BottomTrack:
                ScrollToLine(info.pos + view.visible);
                break;
            case ScrollBarHit::Thumb:
                thumbDrag_ = true;
                thumbOffset_ = at - parts.thumbPos;
                host_.Repaint();
                break;
            default:
                break;
            }
            return;
        }
    }
    host_.SetFocusToId(id_);
    Layout();
    line_.Press(p.x() - FormatRect().left());
    host_.Repaint();
}

void QtDialogEdit::MouseMove(const QPoint& p, Qt::MouseButtons buttons)
{
    if (thumbDrag_)
    {
        if ((buttons & Qt::LeftButton) == 0)
            return;
        const WrappedView view = Wrapped(FormatRect());
        if (!view.bar.isEmpty())
            ScrollToLine(ScrollBarThumbValue(view.bar.height(), view.bar.width(), ScrollBarMinThumb96, WrappedInfo(view),
                                             p.y() - view.bar.top() - thumbOffset_));
        return;
    }
    if (line_.Selecting() && (buttons & Qt::LeftButton))
    {
        line_.Move(p.x() - FormatRect().left());
        host_.Repaint();
    }
}

void QtDialogEdit::MouseRelease(const QPoint&, Qt::MouseButton button)
{
    if (std::exchange(thumbDrag_, false))
    {
        host_.Repaint();
        return;
    }
    if (button == Qt::LeftButton)
        line_.Release();
}

void QtDialogEdit::FocusChanged(bool focused)
{
    if (focused)
    {
        Layout();
        line_.SelectAll();
    }
    host_.Repaint();
}

SalAccessibleNode QtDialogEdit::Accessible(bool focused) const
{
    SalAccessibleNode node = QtDialogControl::Accessible(focused);
    node.role = SalAccessibleRole::Text;
    node.name.clear();
    node.value = line_.Password() ? std::wstring() : line_.Text();
    node.state.focusable = true;
    return node;
}

QtDialogCombo::QtDialogCombo(QtDialogHost& host, const DialogControlLayout& item)
    : QtDialogControl(host, item), droppedHeight_(item.dropHeight)
{
    line_.SetText(item.control->Text);
}

QRect QtDialogCombo::EditRect() const
{
    return host_.Painter().ComboEditRect(rect_, host_.ScrollWidth());
}

void QtDialogCombo::Layout() const
{
    const int average = host_.BaseUnits().x;
    line_.SetLayout(&TextFont(), average / 2, average - average / 2, EditRect().width());
}

void QtDialogCombo::SetText(const std::wstring& text)
{
    Layout();
    line_.SetText(text);
    host_.Repaint();
}

void QtDialogEdit::SetEditSelection(int start, int end)
{
    Layout();
    line_.SetSelection(start, end);
    host_.Repaint();
}

void QtDialogCombo::SetEditSelection(int start, int end)
{
    Layout();
    line_.SetSelection(start, end);
    host_.Repaint();
}

void QtDialogCombo::ReplaceSelection(const std::wstring& text, int back)
{
    Layout();
    line_.Replace(text);
    if (back > 0)
    {
        const int caret = std::max(0, line_.Caret() - back);
        line_.SetSelection(caret, caret);
    }
    host_.Repaint();
}

void QtDialogCombo::Paint(QImage& client, bool focused) const
{
    const QtControlPainter& painter = host_.Painter();
    const QtControlColors& c = painter.Colors();
    const bool pressed = dropped_ && (QGuiApplication::mouseButtons() & Qt::LeftButton) &&
                         host_.Painter().ComboButtonRect(rect_, host_.ScrollWidth()).contains(host_.mapFromGlobal(QCursor::pos()));
    const QtButtonLook look = pressed ? QtButtonLook::Pressed : hot_ ? QtButtonLook::Hot : QtButtonLook::Normal;
    painter.ComboBox(client, rect_, host_.ScrollWidth(), look, Enabled());
    const QRect edit = EditRect();
    Fill(client, edit, !Enabled() && !c.dark ? c.face : c.window);
    Layout();
    line_.Paint(client, edit, edit.top(), {Color(c.windowText), Color(c.grayText), Color(c.highlight), Color(c.highlightText)},
                true, Enabled(), focused || dropped_);
    painter.EditOverlay(client, edit);
}

void QtDialogCombo::SetSuggested(const std::wstring& text)
{
    Layout();
    line_.SetText(text);
    line_.SetSelection(static_cast<int>(text.size()), static_cast<int>(text.size()));
    itemIndex_ = -1;
    host_.Repaint();
    if (changed_)
        changed_();
}

void QtDialogCombo::KeyWishes(DialogKeyControl& key) const
{
    key.wantsAllKeys = dropped_ || (suggester_ && suggester_->WantsAllKeys());
    key.wantsArrows = true;
    key.wantsChars = true;
}

void QtDialogCombo::SelectItem(int index)
{
    if (index < 0 || index >= static_cast<int>(items_.size()))
        return;
    itemIndex_ = index;
    Layout();
    line_.SetText(items_[static_cast<size_t>(index)]);
    line_.SelectAll();
    host_.Repaint();
    if (changed_)
        changed_();
}

bool QtDialogCombo::KeyPress(int key, Qt::KeyboardModifiers modifiers, const std::wstring& text)
{
    if (suggester_ && modifiers == Qt::NoModifier && suggester_->KeyPress(key))
        return true;
    if (key == Qt::Key_F4 || ((modifiers & Qt::AltModifier) && (key == Qt::Key_Down || key == Qt::Key_Up)))
    {
        Drop();
        return true;
    }
    switch (key)
    {
    case Qt::Key_Up:
        SelectItem(itemIndex_ <= 0 ? 0 : itemIndex_ - 1);
        return true;
    case Qt::Key_Down:
        SelectItem(itemIndex_ < 0 ? 0 : std::min(itemIndex_ + 1, static_cast<int>(items_.size()) - 1));
        return true;
    default:
        break;
    }
    Layout();
    bool changed = false;
    const bool taken = line_.KeyPress(key, modifiers, text, changed);
    if (changed)
        itemIndex_ = -1;
    if (taken)
        host_.Repaint();
    if (changed && changed_)
        changed_();
    if (changed && suggester_)
        suggester_->Typed();
    return taken;
}

void QtDialogCombo::MousePress(const QPoint& p, Qt::MouseButton button)
{
    if (button != Qt::LeftButton || !Enabled())
        return;
    if (suggester_)
        suggester_->Close();
    host_.SetFocusToId(id_);
    if (EditRect().contains(p))
    {
        Layout();
        line_.Press(p.x() - EditRect().left());
        host_.Repaint();
    }
    else
        Drop();
}

void QtDialogCombo::MouseMove(const QPoint& p, Qt::MouseButtons buttons)
{
    const bool hot = rect_.contains(p) && !EditRect().contains(p);
    if (hot != hot_)
    {
        hot_ = hot;
        host_.Repaint();
    }
    if (line_.Selecting() && (buttons & Qt::LeftButton))
    {
        line_.Move(p.x() - EditRect().left());
        host_.Repaint();
    }
}

void QtDialogCombo::MouseRelease(const QPoint&, Qt::MouseButton button)
{
    if (button == Qt::LeftButton)
        line_.Release();
}

void QtDialogCombo::MouseLeave()
{
    hot_ = false;
    host_.Repaint();
}

void QtDialogCombo::Drop()
{
    if (dropped_ || !Enabled())
        return;
    if (suggester_)
        suggester_->Close();
    const std::wstring typed = line_.Text();
    const auto match = std::find_if(items_.begin(), items_.end(), [&typed](const std::wstring& item) {
        return !typed.empty() && item.size() >= typed.size() &&
               std::equal(typed.begin(), typed.end(), item.begin(),
                          [](wchar_t a, wchar_t b) { return std::towupper(a) == std::towupper(b); });
    });
    const int selected = match == items_.end() ? -1 : static_cast<int>(match - items_.begin());
    if (selected >= 0)
        SelectItem(selected);
    dropped_ = true;
    host_.Repaint();
    auto* popup = new QtListPopup(TextFont(), host_.Painter().Colors(), items_, selected,
                                  [this](int chosen) {
                                      dropped_ = false;
                                      if (chosen >= 0)
                                          SelectItem(chosen);
                                      host_.Repaint();
                                      host_.activateWindow();
                                  }, &host_, [this](int row) { SelectItem(row); });
    popup->SetScrollBarPainter(host_.Painter(), host_.ScrollWidth());
    popup->SetVisibleItems(30);
    popup->Open(QRect(host_.mapToGlobal(rect_.topLeft()), rect_.size()), droppedHeight_);
}

void QtDialogCombo::FocusChanged(bool focused)
{
    if (!focused && suggester_)
        suggester_->Close();
    if (focused)
    {
        Layout();
        line_.SelectAll();
    }
    host_.Repaint();
}

SalAccessibleNode QtDialogCombo::Accessible(bool focused) const
{
    SalAccessibleNode node = QtDialogControl::Accessible(focused);
    node.role = SalAccessibleRole::ComboBox;
    node.name.clear();
    node.value = line_.Text();
    node.state.focusable = true;
    return node;
}

QtDialogListCombo::QtDialogListCombo(QtDialogHost& host, const DialogControlLayout& item)
    : QtDialogControl(host, item),
      droppedHeight_(item.dropHeight)
{
}

std::wstring QtDialogListCombo::Text() const
{
    return selected_ >= 0 && selected_ < static_cast<int>(items_.size()) ? items_[static_cast<size_t>(selected_)]
                                                                         : std::wstring();
}

void QtDialogListCombo::SetItems(std::vector<std::wstring> items)
{
    items_ = std::move(items);
    if (selected_ >= static_cast<int>(items_.size()))
        selected_ = -1;
    host_.Repaint();
}

void QtDialogListCombo::SetSelected(int index)
{
    selected_ = index >= 0 && index < static_cast<int>(items_.size()) ? index : -1;
    host_.Repaint();
}

void QtDialogListCombo::Select(int index)
{
    if (items_.empty())
        return;
    const int before = selected_;
    SetSelected(std::clamp(index, 0, static_cast<int>(items_.size()) - 1));
    if (selected_ != before && selChange_)
        selChange_(selected_);
}

void QtDialogListCombo::Paint(QImage& client, bool focused) const
{
    const QtControlPainter& painter = host_.Painter();
    const QtControlColors& c = painter.Colors();
    const int scroll = host_.ScrollWidth();
    painter.ComboBox(client, rect_, scroll, dropped_ ? QtButtonLook::Pressed : QtButtonLook::Normal, Enabled());
    const QtGdiText& text = TextFont();
    const bool lit = focused && !dropped_ && Enabled();
    const std::wstring item = Text();
    if (c.dark)
    {
        const CommandLineRect button = DarkComboButtonRect(rect_.width(), rect_.height(), scroll);
        const CommandLineRect r = ComboDarkItemRect({0, 0, rect_.width(), rect_.height()}, button);
        const QRect area(rect_.left() + r.left, rect_.top() + r.top, r.right - r.left, r.bottom - r.top);
        if (area.isEmpty())
            return;
        if (lit)
            Fill(client, area, DialogDarkHighlight);
        std::wstring shown = item;
        if (text.PlainWidth(shown) > area.width())
        {
            while (!shown.empty() && text.PlainWidth(shown + L"...") > area.width())
                shown.pop_back();
            shown += L"...";
        }
        const int y = area.top() + (area.height() - text.Metrics().height) / 2;
        QImage cell = CopyLogicalRect(client, area);
        text.DrawPlain(cell, 0, y - area.top(), shown,
                       Color(!Enabled() ? c.grayText : lit ? SalRgb{255, 255, 255} : c.windowText));
        QPainter(&client).drawImage(area.topLeft(), cell);
        return;
    }
    const CommandLineRect r = ComboListTextRect(rect_.width(), rect_.height(), scroll);
    const QRect area(rect_.left() + r.left, rect_.top() + r.top, r.right - r.left, r.bottom - r.top);
    if (area.isEmpty())
        return;
    const SalRgb back = lit ? c.highlight : !Enabled() ? c.systemFace : c.window;
    QImage cell = MakePaintImage(area.size(), client.devicePixelRatio());
    cell.fill(Color(back));
    text.DrawPlain(cell, 1, 1, item, Color(!Enabled() ? c.grayText : lit ? c.highlightText : c.windowText));
    QPainter(&client).drawImage(area.topLeft(), cell);
    if (lit)
        painter.FocusRect(client, area, rect_.topLeft());
}

void QtDialogListCombo::KeyWishes(DialogKeyControl& key) const
{
    key.wantsArrows = true;
    key.wantsChars = true;
}

bool QtDialogListCombo::KeyPress(int key, Qt::KeyboardModifiers modifiers, const std::wstring& text)
{
    const bool alt = (modifiers & Qt::AltModifier) != 0;
    switch (key)
    {
    case Qt::Key_F4:
        Drop();
        return true;
    case Qt::Key_Up:
    case Qt::Key_Left:
        if (alt && key == Qt::Key_Up)
            Drop();
        else
            Select(selected_ - 1);
        return true;
    case Qt::Key_Down:
    case Qt::Key_Right:
        if (alt && key == Qt::Key_Down)
            Drop();
        else
            Select(selected_ + 1);
        return true;
    case Qt::Key_Home:
        Select(0);
        return true;
    case Qt::Key_End:
        Select(static_cast<int>(items_.size()) - 1);
        return true;
    case Qt::Key_PageUp:
    case Qt::Key_PageDown:
    {
        const int rows = std::max(1, (droppedHeight_ - rect_.height() - 2) / std::max(1, TextFont().Metrics().height) - 1);
        Select(selected_ + (key == Qt::Key_PageDown ? rows : -rows));
        return true;
    }
    default:
        break;
    }
    if (text.size() == 1 && text[0] >= L' ' && (modifiers & (Qt::ControlModifier | Qt::AltModifier)) == 0 && !items_.empty())
    {
        const wchar_t typed = static_cast<wchar_t>(std::towlower(text[0]));
        const int count = static_cast<int>(items_.size());
        for (int step = 1; step <= count; step++)
        {
            const int i = (selected_ + step + count) % count;
            const std::wstring& item = items_[static_cast<size_t>(i)];
            if (!item.empty() && static_cast<wchar_t>(std::towlower(item[0])) == typed)
            {
                Select(i);
                break;
            }
        }
        return true;
    }
    return false;
}

void QtDialogListCombo::MousePress(const QPoint&, Qt::MouseButton button)
{
    if (button != Qt::LeftButton || !Enabled())
        return;
    host_.SetFocusToId(id_);
    Drop();
}

void QtDialogListCombo::Drop()
{
    if (dropped_ || items_.empty())
        return;
    dropped_ = true;
    host_.Repaint();
    auto* popup = new QtListPopup(TextFont(), host_.Painter().Colors(), items_, std::max(selected_, 0),
                                  [this](int chosen) {
                                      dropped_ = false;
                                      if (chosen >= 0)
                                          Select(chosen);
                                      host_.Repaint();
                                      host_.activateWindow();
                                  },
                                  &host_);
    popup->SetScrollBarPainter(host_.Painter(), host_.ScrollWidth());
    popup->SetVisibleItems(30);
    popup->Open(QRect(host_.mapToGlobal(rect_.topLeft()), QSize(std::max(rect_.width(), droppedWidth_), rect_.height())),
                droppedHeight_);
}

SalAccessibleNode QtDialogListCombo::Accessible(bool focused) const
{
    SalAccessibleNode node = QtDialogControl::Accessible(focused);
    node.role = SalAccessibleRole::ComboBox;
    node.name.clear();
    node.value = Text();
    node.state.focusable = true;
    return node;
}
void QtDialogStatusBar::SetParts(std::vector<int> rights)
{
    parts_ = std::move(rights);
    texts_.resize(parts_.size());
    host_.Repaint();
}

void QtDialogStatusBar::SetPartText(size_t part, const std::wstring& text)
{
    if (part >= texts_.size())
        texts_.resize(part + 1);
    texts_[part] = text;
    host_.Repaint();
}

std::vector<QRect> QtDialogStatusBar::PartBounds() const
{
    std::vector<QRect> bounds;
    const int top = 2, bottom = rect_.height();
    int right = 0;
    for (size_t i = 0; i < parts_.size(); i++)
    {
        const int left = i == 0 ? 0 : right + 2;
        right = parts_[i] == -1 ? rect_.width() : parts_[i];
        bounds.push_back(QRect(rect_.left() + left, rect_.top() + top, right - left, bottom - top));
    }
    return bounds;
}

SalAccessibleNode QtDialogStatusBar::Accessible(bool focused) const
{
    SalAccessibleNode node = QtDialogControl::Accessible(focused);
    node.role = SalAccessibleRole::StatusBar;
    node.name.clear();
    for (const std::wstring& text : texts_)
        if (!text.empty())
            node.name += (node.name.empty() ? L"" : L" ") + text;
    return node;
}

void QtDialogStatusBar::Paint(QImage& client, bool) const
{
    const std::vector<QRect> bounds = PartBounds();
    const auto& painter = systemPalette_ ? QtLightControls() : host_.Painter();
    painter.StatusBar(client, rect_, bounds, true);
    const QtGdiText& text = TextFont();
    const QColor ink = Color(painter.Colors().systemText);
    for (size_t i = 0; i < bounds.size() && i < texts_.size(); i++)
    {
        if (texts_[i].empty())
            continue;
        QRect r = bounds[i];
        r.setLeft(r.left() + 3);
        const int y = r.height() / 2 - text.Metrics().height / 2;
        DrawClipped(client, r, [&](QImage& cell, int ox, int oy) { text.DrawPlain(cell, ox, oy + y, texts_[i], ink); });
    }
}
void QtDialogListView::InsertColumn(const std::wstring& text, bool right)
{
    Column column;
    column.text = text;
    column.right = right;
    columns_.push_back(column);
    host_.Repaint();
}

void QtDialogListView::SetColumnWidth(size_t column, int cx)
{
    if (column >= columns_.size())
        return;
    if (cx < -2)
        cx = -1;
    const bool last = column + 1 == columns_.size();
    int widest = 0;
    if (cx == -1 || (cx == -2 && !last))
    {
        for (int item = 0; item < itemCount_; item++)
            widest = std::max(widest, StringWidth(text_ ? text_(item, static_cast<int>(column)) : std::wstring()) + (column == 0 ? IndentWidth(item) : 0));
        if (!images_.empty() && column == 0)
            widest += 16;
        widest += TrailingPadding;
        if (column == 0 && checkBoxes_)
            widest += StateSize().width();
    }
    if (cx == -1)
        cx = widest;
    else if (cx == -2 && last)
    {
        int before = 0;
        for (size_t i = 0; i < column; i++)
            before += columns_[i].width;
        cx = RowsRect().width() - before;
    }
    else if (cx == -2)
        cx = std::max(StringWidth(columns_[column].text) + 11, widest);
    columns_[column].width = cx;
    host_.Repaint();
}

int QtDialogListView::StringWidth(const std::wstring& text) const
{
    return TextFont().PlainWidth(text);
}

int QtDialogListView::HeaderHeight() const
{
    if (noColumnHeader_)
        return 0;
    return TextFont().Metrics().height + 4;
}

int QtDialogListView::TotalWidth() const
{
    int total = 0;
    for (const Column& c : columns_)
        total += c.width;
    return total;
}

namespace
{
constexpr int ListScrollWidth = 17;
constexpr int ListMarginX = 2;
constexpr int ListImagePadding = 2;
constexpr int ListLabelPadding = 5;
constexpr int ListEmptySelectWidth = 80;
constexpr int ListIconSize = 16;

struct ListBars
{
    bool vertical = false, horizontal = false;
};

ListBars ListBarsFor(int innerWidth, int innerHeight, int headerHeight, int itemHeight, int itemCount, int totalWidth)
{
    ListBars bars;
    const int perPage = std::max(0, innerHeight - headerHeight) / std::max(1, itemHeight);
    bars.vertical = itemCount > perPage;
    bars.horizontal = totalWidth > innerWidth - (bars.vertical ? ListScrollWidth : 0);
    if (bars.horizontal && !bars.vertical)
        bars.vertical = itemCount > std::max(0, innerHeight - headerHeight - ListScrollWidth) / std::max(1, itemHeight);
    return bars;
}

unsigned char ImageListPixel(unsigned channel, unsigned alpha, unsigned background, bool selected, unsigned highlight)
{
    if (selected)
        channel = (channel + highlight) / 2;
    const unsigned value = channel * alpha / 255 + (background * (255 - alpha) + 127) / 255;
    return static_cast<unsigned char>(value > 255 ? 255 : value);
}

void DrawImageListIcon(QImage& image, int x, int y, const SalIconPixels& icon, SalRgb background, bool selected, SalRgb highlight)
{
    if (!icon.IsValid())
        return;
    const bool alpha = icon.HasAlpha();
    const QSize bounds = LogicalImageSize(image);
    for (int iy = 0; iy < icon.size; iy++)
        for (int ix = 0; ix < icon.size; ix++)
        {
            const int px = x + ix, py = y + iy;
            if (px < 0 || py < 0 || px >= bounds.width() || py >= bounds.height())
                continue;
            const std::uint32_t p = icon.argb[static_cast<size_t>(iy) * icon.size + ix];
            unsigned a = alpha ? (p >> 24) : (!icon.mask.empty() && icon.mask[static_cast<size_t>(iy) * icon.size + ix] ? 0 : 255);
            const unsigned r = (p >> 16) & 0xff, g = (p >> 8) & 0xff, b = p & 0xff;
            SetLogicalPixel(image, px, py,
                            qRgb(ImageListPixel(r, a, background.R, selected, highlight.R),
                                 ImageListPixel(g, a, background.G, selected, highlight.G),
                                 ImageListPixel(b, a, background.B, selected, highlight.B)));
        }
}
}

bool QtDialogListView::HorizontalBar() const
{
    return ListBarsFor(ClientWidth(), rect_.height() - 2 * Edge, HeaderHeight(), ItemHeight(), itemCount_, TotalWidth()).horizontal;
}

int QtDialogListView::ItemHeight() const
{
    const int text = TextFont().Metrics().height;
    return std::max({text, StateSize().height(), images_.empty() ? 0 : ListIconSize}) + 1;
}

QSize QtDialogListView::StateSize() const
{
    if (!checkBoxes_)
        return QSize(0, 0);
    QtCheckLook look;
    return host_.Painter().CheckGlyphSize(look);
}

void QtDialogListView::SetCheckBoxes(bool on)
{
    checkBoxes_ = on;
    host_.Repaint();
}

void QtDialogListView::SetItemChecked(int item, bool checked)
{
    if (item < 0 || item >= itemCount_)
        return;
    checked_[static_cast<size_t>(item)] = checked;
    host_.Repaint();
}

void QtDialogListView::SetItemText()
{
    host_.Repaint();
}

QRect QtDialogListView::LabelRect(int item) const
{
    const QRect rows = RowsRect();
    const int left = rows.left() - scrollX_ + ListMarginX + StateSize().width() + IndentWidth(item) + (images_.empty() ? 0 : ListIconSize);
    const int right = rows.left() - scrollX_ + (columns_.empty() ? 0 : columns_[0].width);
    return QRect(left, rows.top() + (item - scrollY_) * ItemHeight(), std::max(0, right - left), ItemHeight());
}

void QtDialogListView::EditLabel(int item)
{
    if (editItem_ >= 0)
        EndLabelEdit(true);
    if (item < 0 || item >= itemCount_)
        return;
    editCandidate_ = -1;
    if (canEdit_ && !canEdit_(item))
        return;
    FocusItem(item, Qt::NoModifier);
    editItem_ = item;
    editLine_.SetText(text_ ? text_(item, 0) : std::wstring());
    if (beginEdit_)
        beginEdit_(item);
    editLine_.SelectAll();
    host_.SetFocusToId(id_);
    host_.Repaint();
}

void QtDialogListView::EndLabelEdit(bool keep)
{
    if (editItem_ < 0)
        return;
    const int item = editItem_;
    const std::wstring text = editLine_.Text();
    editItem_ = -1;
    if (endEdit_)
        endEdit_(item, keep ? &text : nullptr);
    host_.Repaint();
}

void QtDialogListView::TypeIntoEdit(const std::wstring& text)
{
    if (editItem_ < 0)
        return;
    editLine_.Replace(text);
    host_.Repaint();
}

bool QtDialogListView::HitStateIcon(const QPoint& p, int item) const
{
    if (!checkBoxes_ || item < 0 || (checkVisible_ && !checkVisible_(item)))
        return false;
    const QRect rows = RowsRect();
    const int left = rows.left() - scrollX_ + ListMarginX;
    const int top = rows.top() + (item - scrollY_) * ItemHeight();
    return QRect(left, top, StateSize().width(), ItemHeight()).contains(p);
}

void QtDialogListView::PaintEdit(QImage& client) const
{
    if (editItem_ < 0)
        return;
    const QtControlColors& c = host_.Painter().Colors();
    const QtGdiText& text = TextFont();
    const QRect label = LabelRect(editItem_);
    const int width = text.PlainWidth(editLine_.Text()) + 2 * text.PlainWidth(L"W");
    const QRect box(label.left() - 2, label.top() - 1, width, label.height() + 2);
    const QRect clip = RowsRect().intersected(box);
    DrawClipped(client, clip, [&](QImage& cell, int ox, int oy) {
        const QRect local(ox + box.left() - clip.left(), oy + box.top() - clip.top(), box.width(), box.height());
        Fill(cell, local, c.windowFrame);
        const QRect inner = local.adjusted(1, 1, -1, -1);
        Fill(cell, inner, c.systemWindow);
        editLine_.SetLayout(&text, 1, 1, inner.width());
        editLine_.Paint(cell, inner, inner.top(),
                        {Color(c.systemWindowText), Color(c.systemGrayText), Color(c.highlight), Color(c.highlightText)}, true, true);
    });
}

QRect QtDialogListView::RowsRect() const
{
    const QRect inner = rect_.adjusted(Edge, Edge, -Edge, -Edge);
    const ListBars bars = ListBarsFor(inner.width(), inner.height(), HeaderHeight(), ItemHeight(), itemCount_, TotalWidth());
    QRect rows = inner;
    rows.setTop(rows.top() + HeaderHeight());
    if (bars.vertical)
        rows.setRight(rows.right() - ListScrollWidth);
    if (bars.horizontal)
        rows.setBottom(rows.bottom() - ListScrollWidth);
    return rows;
}

int QtDialogListView::CountPerPage() const
{
    return std::max(1, RowsRect().height() / ItemHeight());
}

void QtDialogListView::SetItemCount(int count)
{
    itemCount_ = std::max(0, count);
    selected_.resize(static_cast<size_t>(itemCount_), false);
    checked_.resize(static_cast<size_t>(itemCount_), false);
    if (focused_ >= itemCount_)
        focused_ = -1;
    if (anchor_ >= itemCount_)
        anchor_ = focused_;
    scrollY_ = std::max(0, std::min(scrollY_, itemCount_ - CountPerPage()));
    host_.Repaint();
}

void QtDialogListView::InsertItem(int item)
{
    item = std::clamp(item, 0, itemCount_);
    const auto at = static_cast<std::ptrdiff_t>(item);
    selected_.insert(selected_.begin() + at, false);
    checked_.insert(checked_.begin() + at, false);
    if (focused_ >= item)
        ++focused_;
    if (anchor_ >= item)
        ++anchor_;
    ++itemCount_;
    host_.Repaint();
}

void QtDialogListView::ShowItem(int item)
{
    if (item < 0 || item >= itemCount_)
        return;
    EnsureVisible(item);
    host_.Repaint();
}

void QtDialogListView::SetDisplayInfo(std::function<std::wstring(int, int)> text, std::function<int(int)> image)
{
    text_ = std::move(text);
    image_ = std::move(image);
    host_.Repaint();
}

void QtDialogListView::SetSmallImages(std::vector<SalIconPixels> images)
{
    images_ = std::move(images);
    host_.Repaint();
}

void QtDialogListView::SetColors(SalRgb background, SalRgb textBackground, SalRgb text)
{
    background_ = background;
    textBackground_ = textBackground;
    textColor_ = text;
    colorsSet_ = true;
    host_.Repaint();
}

void QtDialogListView::SetItemState(int item, bool focused, bool selected)
{
    if (item == -1)
    {
        std::fill(selected_.begin(), selected_.end(), selected);
        if (!focused)
            focused_ = -1;
    }
    else if (item >= 0 && item < itemCount_)
    {
        selected_[static_cast<size_t>(item)] = selected;
        if (focused)
            focused_ = item;
        else if (focused_ == item)
            focused_ = -1;
        if (selected)
            anchor_ = item;
    }
    host_.Repaint();
    if (changed_)
        changed_();
}

int QtDialogListView::SelectedCount() const
{
    return static_cast<int>(std::count(selected_.begin(), selected_.end(), true));
}

void QtDialogListView::EnsureVisible(int item)
{
    const int perPage = CountPerPage();
    if (item < scrollY_)
        scrollY_ = item;
    else if (item >= scrollY_ + perPage)
        scrollY_ = item - perPage + 1;
    scrollY_ = std::max(0, std::min(scrollY_, std::max(0, itemCount_ - perPage)));
}

void QtDialogListView::FocusItem(int item, Qt::KeyboardModifiers modifiers)
{
    if (item < 0 || item >= itemCount_)
        return;
    const bool shift = (modifiers & Qt::ShiftModifier) != 0, ctrl = (modifiers & Qt::ControlModifier) != 0;
    if (!shift && !ctrl)
    {
        std::fill(selected_.begin(), selected_.end(), false);
        selected_[static_cast<size_t>(item)] = true;
        anchor_ = item;
    }
    else if (shift)
    {
        const int from = anchor_ >= 0 ? anchor_ : item;
        std::fill(selected_.begin(), selected_.end(), false);
        for (int i = std::min(from, item); i <= std::max(from, item); i++)
            selected_[static_cast<size_t>(i)] = true;
    }
    focused_ = item;
    EnsureVisible(item);
    host_.Repaint();
    if (changed_)
        changed_();
}

void QtDialogListView::KeyWishes(DialogKeyControl& key) const
{
    key.wantsArrows = true;
    key.wantsChars = true;
    key.wantsEnter = enterToOwner_ && keyDown_ != nullptr && itemCount_ > 0;
    if (editItem_ >= 0)
        key.wantsAllKeys = true;
}

bool QtDialogListView::KeyPress(int key, Qt::KeyboardModifiers modifiers, const std::wstring& typed)
{
    if (editItem_ >= 0)
    {
        if (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Escape)
        {
            EndLabelEdit(key != Qt::Key_Escape);
            return true;
        }
        editLine_.SetLayout(&TextFont(), 1, 1, 1 << 20);
        bool changed = false;
        editLine_.KeyPress(key, modifiers, typed, changed);
        host_.Repaint();
        return true;
    }
    if (keyDown_ && keyDown_(key, modifiers))
        return true;
    if (typed_ && !typed.empty() && typed[0] >= 32 && key != Qt::Key_Space &&
        (modifiers & (Qt::ControlModifier | Qt::AltModifier)) == 0 && typed_(typed))
        return true;
    int item = -1;
    const int perPage = CountPerPage();
    switch (key)
    {
    case Qt::Key_Space:
        if ((modifiers & Qt::ControlModifier) != 0 && focused_ >= 0)
        {
            selected_[static_cast<size_t>(focused_)] = !selected_[static_cast<size_t>(focused_)];
            if (selected_[static_cast<size_t>(focused_)])
                anchor_ = focused_;
            host_.Repaint();
            if (changed_)
                changed_();
            return true;
        }
        item = focused_;
        if (checkBoxes_ && focused_ >= 0 && (!checkVisible_ || checkVisible_(focused_)) &&
            (!checking_ || checking_(focused_)))
        {
            checked_[static_cast<size_t>(focused_)] = !checked_[static_cast<size_t>(focused_)];
            host_.Repaint();
            if (checkedChanged_)
                checkedChanged_(focused_, checked_[static_cast<size_t>(focused_)]);
        }
        break;
    case Qt::Key_Home:
        item = itemCount_ > 0 ? 0 : -1;
        break;
    case Qt::Key_End:
        item = itemCount_ - 1;
        break;
    case Qt::Key_Up:
        item = focused_ > 0 ? focused_ - 1 : (focused_ == -1 && itemCount_ > 0 ? 0 : -1);
        break;
    case Qt::Key_Down:
        item = focused_ + 1 < itemCount_ ? focused_ + 1 : -1;
        break;
    case Qt::Key_PageUp:
        item = focused_ == scrollY_ ? scrollY_ - perPage + 1 : scrollY_;
        item = std::max(0, item);
        break;
    case Qt::Key_PageDown:
        item = focused_ == scrollY_ + perPage - 1 ? focused_ + perPage - 1 : scrollY_ + perPage - 1;
        item = std::min(itemCount_ - 1, item);
        break;
    case Qt::Key_Left:
    case Qt::Key_Right:
        return true;
    default:
        return false;
    }
    if (item != -1 && (item != focused_ || key == Qt::Key_Space))
        FocusItem(item, modifiers);
    return true;
}

int QtDialogListView::HeaderColumnAt(const QPoint& p) const
{
    const QRect inner = rect_.adjusted(Edge, Edge, -Edge, -Edge);
    const QRect rows = RowsRect();
    const QRect header(inner.left(), inner.top(), rows.width(), HeaderHeight());
    if (!header.contains(p))
        return -1;
    int x = header.left() - scrollX_;
    for (size_t i = 0; i < columns_.size(); i++)
    {
        if (p.x() >= x && p.x() < x + columns_[i].width)
            return static_cast<int>(i);
        x += columns_[i].width;
    }
    return -1;
}

void QtDialogListView::MouseRelease(const QPoint& p, Qt::MouseButton button)
{
    if (thumbDrag_ != 0)
    {
        thumbDrag_ = 0;
        host_.Repaint();
        return;
    }
    if (button == Qt::RightButton && contextMenu_ && HitItem(p) >= 0)
    {
        contextMenu_(p);
        return;
    }
    if (button == Qt::LeftButton && editCandidate_ >= 0 && HitItem(p) == editCandidate_)
    {
        const int item = editCandidate_;
        std::weak_ptr<bool> alive = alive_;
        QTimer::singleShot(QGuiApplication::styleHints()->mouseDoubleClickInterval(), &host_, [this, alive, item] {
            if (alive.expired() || editCandidate_ != item)
                return;
            EditLabel(item);
        });
    }
    else
        editCandidate_ = -1;
    const int pressed = pressedColumn_;
    pressedColumn_ = -1;
    if (button == Qt::LeftButton && pressed >= 0 && HeaderColumnAt(p) == pressed && columnClick_)
        columnClick_(pressed);
}

void QtDialogListView::SetItemStates(const std::vector<bool>& selected, int focused)
{
    selected_.assign(static_cast<size_t>(itemCount_), false);
    for (size_t i = 0; i < selected.size() && i < selected_.size(); i++)
        selected_[i] = selected[i];
    focused_ = focused >= 0 && focused < itemCount_ ? focused : -1;
    anchor_ = focused_;
    if (focused_ >= 0)
        EnsureVisible(focused_);
    host_.Repaint();
}

void QtDialogListView::BarRects(QRect& vertical, QRect& horizontal) const
{
    const QRect inner = rect_.adjusted(Edge, Edge, -Edge, -Edge);
    const ListBars bars = ListBarsFor(inner.width(), inner.height(), HeaderHeight(), ItemHeight(), itemCount_, TotalWidth());
    QRect body = inner;
    if (bars.horizontal)
        body.setBottom(body.bottom() - ListScrollWidth);
    if (bars.vertical)
        body.setRight(body.right() - ListScrollWidth);
    vertical = bars.vertical ? QRect(body.right() + 1, inner.top(), ListScrollWidth, body.height()) : QRect();
    horizontal = bars.horizontal ? QRect(inner.left(), body.bottom() + 1, body.width(), ListScrollWidth) : QRect();
}

ScrollBarInfo QtDialogListView::VerticalInfo() const
{
    ScrollBarInfo info;
    info.max = itemCount_ - 1;
    info.page = CountPerPage();
    info.pos = scrollY_;
    return info;
}

ScrollBarInfo QtDialogListView::HorizontalInfo(const QRect& horizontal) const
{
    ScrollBarInfo info;
    info.max = TotalWidth() - 1;
    info.page = horizontal.width();
    info.pos = scrollX_;
    return info;
}

void QtDialogListView::ScrollToRow(int top)
{
    const int to = std::clamp(top, 0, std::max(0, itemCount_ - CountPerPage()));
    if (to == scrollY_)
        return;
    if (editItem_ >= 0)
        EndLabelEdit(true);
    scrollY_ = to;
    host_.Repaint();
}

void QtDialogListView::ScrollToX(int x)
{
    QRect vertical, horizontal;
    BarRects(vertical, horizontal);
    const int to = std::clamp(x, 0, std::max(0, TotalWidth() - horizontal.width()));
    if (to == scrollX_)
        return;
    if (editItem_ >= 0)
        EndLabelEdit(true);
    scrollX_ = to;
    host_.Repaint();
}

void QtDialogListView::MouseMove(const QPoint& p, Qt::MouseButtons buttons)
{
    if (thumbDrag_ == 0 || (buttons & Qt::LeftButton) == 0)
        return;
    QRect vertical, horizontal;
    BarRects(vertical, horizontal);
    if (thumbDrag_ == 1 && !vertical.isEmpty())
        ScrollToRow(ScrollBarThumbValue(vertical.height(), ListScrollWidth, ScrollBarMinThumb96, VerticalInfo(),
                                        p.y() - vertical.top() - thumbOffset_));
    else if (thumbDrag_ == 2 && !horizontal.isEmpty())
        ScrollToX(ScrollBarThumbValue(horizontal.width(), ListScrollWidth, ScrollBarMinThumb96, HorizontalInfo(horizontal),
                                      p.x() - horizontal.left() - thumbOffset_));
}

bool QtDialogListView::Wheel(const QPoint&, const QPoint& angleDelta)
{
    if (!Enabled())
        return false;
    QRect vertical, horizontal;
    BarRects(vertical, horizontal);
    bool used = false;
    if (angleDelta.y() != 0 && !vertical.isEmpty())
    {
        ScrollToRow(scrollY_ - PaneWheelLines(wheelY_, angleDelta.y(), 3));
        used = true;
    }
    if (angleDelta.x() != 0 && !horizontal.isEmpty())
    {
        ScrollToX(scrollX_ - PaneWheelLines(wheelX_, angleDelta.x(), 3) * TextFont().Metrics().aveCharWidth);
        used = true;
    }
    return used;
}

void QtDialogListView::MousePress(const QPoint& p, Qt::MouseButton button)
{
    if (!Enabled())
        return;
    QRect vertical, horizontal;
    BarRects(vertical, horizontal);
    if (vertical.contains(p) || horizontal.contains(p))
    {
        if (button != Qt::LeftButton)
            return;
        editCandidate_ = -1;
        const bool v = vertical.contains(p);
        const QRect bar = v ? vertical : horizontal;
        const int length = v ? bar.height() : bar.width();
        const int at = v ? p.y() - bar.top() : p.x() - bar.left();
        const ScrollBarParts parts =
            ScrollBarLayoutFor(length, ListScrollWidth, ScrollBarMinThumb96, v ? VerticalInfo() : HorizontalInfo(bar));
        const int line = v ? 1 : TextFont().Metrics().aveCharWidth, page = v ? CountPerPage() : bar.width();
        const int pos = v ? scrollY_ : scrollX_;
        int to = pos;
        switch (ScrollBarHitTest(length, parts, at))
        {
        case ScrollBarHit::TopArrow:
            to = pos - line;
            break;
        case ScrollBarHit::BottomArrow:
            to = pos + line;
            break;
        case ScrollBarHit::TopTrack:
            to = pos - page;
            break;
        case ScrollBarHit::BottomTrack:
            to = pos + page;
            break;
        case ScrollBarHit::Thumb:
            thumbDrag_ = v ? 1 : 2;
            thumbOffset_ = at - parts.thumbPos;
            host_.Repaint();
            return;
        default:
            return;
        }
        if (v)
            ScrollToRow(to);
        else
            ScrollToX(to);
        return;
    }
    if (button == Qt::LeftButton && HeaderColumnAt(p) >= 0)
    {
        pressedColumn_ = HeaderColumnAt(p);
        return;
    }
    if (editItem_ >= 0)
        EndLabelEdit(true);
    editCandidate_ = -1;
    const QRect rows = RowsRect();
    if (button == Qt::LeftButton && rows.contains(p) && HitStateIcon(p, HitItem(p)))
    {
        const int item = HitItem(p);
        if (checking_ && !checking_(item))
            return;
        checked_[static_cast<size_t>(item)] = !checked_[static_cast<size_t>(item)];
        host_.Repaint();
        if (checkedChanged_)
            checkedChanged_(item, checked_[static_cast<size_t>(item)]);
        return;
    }
    host_.SetFocusToId(id_);
    if (button == Qt::RightButton && contextMenu_ && rows.contains(p))
    {
        const int row = HitItem(p);
        if (row >= 0)
            FocusItem(row, Qt::NoModifier);
        else
            SetItemState(-1, false, false);
        return;
    }
    if (button != Qt::LeftButton || !rows.contains(p))
        return;
    const int item = HitItem(p);
    if (item >= 0)
    {
        if (endEdit_ && Selected(item) && (QGuiApplication::keyboardModifiers() & (Qt::ControlModifier | Qt::ShiftModifier)) == 0)
        {
            editCandidate_ = item;
            focused_ = item;
            host_.Repaint();
            return;
        }
        const Qt::KeyboardModifiers modifiers = QGuiApplication::keyboardModifiers();
        if ((modifiers & Qt::ControlModifier) != 0)
        {
            selected_[static_cast<size_t>(item)] = !selected_[static_cast<size_t>(item)];
            focused_ = item;
            anchor_ = item;
            host_.Repaint();
            if (changed_)
                changed_();
        }
        else
            FocusItem(item, modifiers);
        return;
    }
    if ((QGuiApplication::keyboardModifiers() & (Qt::ControlModifier | Qt::ShiftModifier)) == 0 && SelectedCount() > 0)
    {
        std::fill(selected_.begin(), selected_.end(), false);
        host_.Repaint();
        if (changed_)
            changed_();
    }
}

SalAccessibleNode QtDialogListView::Accessible(bool focused) const
{
    SalAccessibleNode node = QtDialogControl::Accessible(focused);
    node.role = SalAccessibleRole::List;
    node.state.focusable = true;
    if (editItem_ >= 0)
        node.value = editLine_.Text();
    return node;
}

SalAccessibleNode QtDialogListView::AccessibleItem(int index) const
{
    SalAccessibleNode node;
    node.role = SalAccessibleRole::ListItem;
    if (index < 0 || index >= itemCount_)
        return node;
    node.name = text_ ? text_(index, 0) : std::wstring();
    for (size_t column = 1; column < columns_.size(); column++)
    {
        if (!node.description.empty())
            node.description += L", ";
        node.description += columns_[column].text + L": " + (text_ ? text_(index, static_cast<int>(column)) : std::wstring());
    }
    node.state.selected = Selected(index);
    node.state.focused = index == focused_;
    node.state.checked = checkBoxes_ && ItemChecked(index);
    const QRect rows = RowsRect();
    const int top = rows.top() + (index - scrollY_) * ItemHeight();
    node.rect = {rows.left(), top, rows.left() + rows.width(), top + ItemHeight()};
    return node;
}

int QtDialogListView::HitItem(const QPoint& p) const
{
    const QRect rows = RowsRect();
    if (!rows.contains(p))
        return -1;
    const int item = scrollY_ + (p.y() - rows.top()) / ItemHeight();
    const int x = p.x() - (rows.left() - scrollX_);
    if (fullRowSelect_)
        return item < itemCount_ && x >= 0 && x < TotalWidth() ? item : -1;
    const int nameWidth = columns_.empty() ? 0 : columns_[0].width;
    return item < itemCount_ && x >= ListMarginX && x < nameWidth ? item : -1;
}

void QtDialogListView::MouseDoubleClick(const QPoint& p, Qt::MouseButton button)
{
    MousePress(p, button);
    editCandidate_ = -1;
    const int item = HitItem(p);
    if (button == Qt::LeftButton && item >= 0 && doubleClick_)
        doubleClick_(item);
}

void QtDialogListView::FocusChanged(bool focused)
{
    if (!focused && editItem_ >= 0)
        EndLabelEdit(true);
    host_.Repaint();
}

void QtDialogListView::PaintRow(QImage& cell, const QPoint& origin, int item, bool listFocused, QRect& focusRect) const
{
    const QtControlColors& c = host_.Painter().Colors();
    const QtGdiText& text = TextFont();
    const int h = ItemHeight();
    const bool selected = Selected(item);
    SalRgb back = colorsSet_ ? textBackground_ : c.window, ink = colorsSet_ ? textColor_ : c.windowText;
    if (selected && (listFocused || showSelectionAlways_))
    {
        back = listFocused ? c.highlight : c.systemFace;
        ink = listFocused ? c.highlightText : c.systemText;
    }
    else if (itemColors_)
        itemColors_(item, back, ink);
    const int itemWidth = TotalWidth();
    int left = origin.x();
    const int top = origin.y();
    for (size_t column = 0; column < columns_.size(); column++)
    {
        const int width = columns_[column].width;
        const int columnLeft = left;
        left += width;
        if (width <= 0)
            continue;
        const QRect box(columnLeft, top, width, h);
        if (customCell_ && customCell_(cell, box, item, static_cast<int>(column), selected, listFocused))
            continue;
        const std::wstring cellText = text_ ? text_(item, static_cast<int>(column)) : std::wstring();
        auto measure = [&text](const std::wstring& s) { return text.PlainWidth(s); };
        QRect label;
        if (column == 0)
        {
            const QSize state = StateSize();
            const int iconLeft = columnLeft + ListMarginX + state.width() + IndentWidth(item);
            const int iconRight = iconLeft + (images_.empty() ? 0 : ListIconSize);
            label = QRect(iconRight, top, columnLeft + width - iconRight, h);
            int labelWidth = 0;
            if (!cellText.empty())
            {
                const int room = std::max(0, itemWidth - TrailingPadding);
                const int extent = text.PlainWidth(DrawTextEndEllipsis(cellText, room, measure));
                if (extent != 0)
                    labelWidth = std::min(extent + TrailingPadding, itemWidth);
            }
            const int selectRight =
                std::min(label.left() + (labelWidth != 0 ? labelWidth : ListEmptySelectWidth), label.left() + label.width());
            QRect select(label.left(), top, std::max(0, selectRight - label.left()), h);
            if (fullRowSelect_)
                select.setRight(origin.x() + itemWidth - 1);
            Fill(cell, selected && !fullRowSelect_ ? select : label, back);
            if (listFocused && item == focused_)
                focusRect = select;
            if (checkBoxes_ && (!checkVisible_ || checkVisible_(item)))
            {
                const QRect glyph(columnLeft + ListMarginX, top, state.width(), state.height());
                Fill(cell, glyph, c.systemFace);
                QtCheckLook look;
                look.checked = ItemChecked(item);
                host_.Painter().CheckGlyph(cell, glyph, look);
            }
            const int image = image_ ? image_(item) : -1;
            const bool hasImage = image >= 0 && static_cast<size_t>(image) < images_.size();
            if (hasImage)
                DrawImageListIcon(cell, iconLeft, top, images_[static_cast<size_t>(image)],
                                  colorsSet_ ? background_ : c.window, selected && listFocused, c.highlight);
            label.setLeft(label.left() + (hasImage ? ListImagePadding : ListLabelPadding));
        }
        else
        {
            label = box;
            if (selected && !fullRowSelect_)
            {
                back = colorsSet_ ? textBackground_ : c.window;
                ink = colorsSet_ ? textColor_ : c.windowText;
            }
            Fill(cell, label, back);
            if (columns_[column].right)
                label.setRight(label.right() - ListLabelPadding);
            else
                label.setLeft(label.left() + ListLabelPadding);
        }
        if (label.width() <= 0 || cellText.empty())
            continue;
        const std::wstring shown = DrawTextEndEllipsis(cellText, label.width(), measure);
        const int shownWidth = text.PlainWidth(shown);
        const int tx = columns_[column].right ? label.left() + label.width() - shownWidth : label.left();
        const int ty = label.top() + label.height() / 2 - text.Metrics().height / 2;
        DrawClipped(cell, label, [&](QImage& part, int ox, int oy) {
            text.DrawPlain(part, ox + tx - label.left(), oy + ty - label.top(), shown, Color(ink));
        });
    }
}

void QtDialogListView::Paint(QImage& client, bool focused) const
{
    const QtControlPainter& painter = host_.Painter();
    const QtControlColors& c = painter.Colors();
    painter.ListViewFrame(client, rect_);
    const int scrollHeight = ListScrollWidth;
    QRect inner = rect_.adjusted(Edge, Edge, -Edge, -Edge);
    const ListBars bars = ListBarsFor(inner.width(), inner.height(), HeaderHeight(), ItemHeight(), itemCount_, TotalWidth());
    const bool hBar = bars.horizontal;
    QRect body = inner;
    if (hBar)
        body.setBottom(body.bottom() - scrollHeight);
    if (bars.vertical)
        body.setRight(body.right() - ListScrollWidth);
    Fill(client, body, colorsSet_ ? background_ : c.window);
    {
        const QRect rows = RowsRect();
        DrawClipped(client, rows, [&](QImage& cell, int ox, int oy) {
            QRect focusRect;
            const int h = ItemHeight();
            const int cellHeight = LogicalImageSize(cell).height();
            for (int item = scrollY_; item < itemCount_; item++)
            {
                const int y = oy + (item - scrollY_) * h;
                if (y >= cellHeight)
                    break;
                PaintRow(cell, QPoint(ox - scrollX_, y), item, focused, focusRect);
            }
            if (!focusRect.isEmpty() && editItem_ < 0)
                host_.Painter().FocusRect(cell, focusRect);
        });
    }
    PaintEdit(client);
    const int headerHeight = HeaderHeight();
    const QRect header(body.left(), body.top(), body.width(), headerHeight);
    const QtGdiText& text = TextFont();
    const int margin = 3 * 2;
    if (c.dark)
    {
        DrawClipped(client, header, [&](QImage& cell, int ox, int oy) {
            Fill(cell, QRect(ox, oy, header.width(), headerHeight), c.face);
            int x = ox - scrollX_;
            for (const Column& column : columns_)
            {
                const QRect textRect(x + 6, oy, column.width - 12, headerHeight);
                if (textRect.width() > 0 && !column.text.empty())
                {
                    const std::wstring shown = DrawTextEndEllipsis(column.text, textRect.width(),
                                                                   [&text](const std::wstring& s) { return text.PlainWidth(s); });
                    const int width = text.PlainWidth(shown);
                    const int tx = column.right ? textRect.left() + textRect.width() - width : textRect.left();
                    const int ty = headerHeight / 2 - text.Metrics().height / 2;
                    QImage textCell = CopyLogicalRect(cell, textRect);
                    text.DrawPlain(textCell, tx - textRect.left(), ty, shown, Color(c.windowText));
                    QPainter(&cell).drawImage(textRect.topLeft(), textCell);
                }
                Fill(cell, QRect(x + column.width - 1, oy, 1, headerHeight), DarkDialogFrame);
                x += column.width;
            }
            Fill(cell, QRect(ox, oy + headerHeight - 1, header.width(), 1), DarkDialogFrame);
        });
    }
    else
    {
        DrawClipped(client, header, [&](QImage& cell, int ox, int oy) {
            int x = ox - scrollX_;
            for (const Column& column : columns_)
            {
                const QRect item(x, oy, column.width, headerHeight);
                if (column.width > 0)
                {
                    painter.HeaderItem(cell, item, 1);
                    const QRect content = painter.HeaderItemContent(item, 1);
                    const int room = content.width() - 2 * margin;
                    if (room > 0 && !column.text.empty())
                    {
                        const std::wstring shown =
                            DrawTextEndEllipsis(column.text, room, [&text](const std::wstring& s) { return text.PlainWidth(s); });
                        const int width = text.PlainWidth(shown);
                        const int tx = column.right ? content.left() + content.width() - margin - width : content.left() + margin;
                        const int ty = content.top() + content.height() / 2 - text.Metrics().height / 2;
                        const QRect textRect =
                            QRect(tx, content.top(), width, content.height()).intersected(QRect(content.left() + margin, content.top(), room, content.height()));
                        QImage textCell = CopyLogicalRect(cell, textRect);
                        text.DrawPlain(textCell, tx - textRect.left(), ty - content.top(), shown, Color(c.systemText));
                        QPainter(&cell).drawImage(textRect.topLeft(), textCell);
                    }
                }
                x += column.width;
            }
            if (x < ox + header.width())
                painter.HeaderItem(cell, QRect(x, oy, ox + header.width() - x, headerHeight), 1);
        });
    }
    if (hBar)
    {
        QtScrollBarLook look;
        look.vertical = false;
        look.window = true;
        ScrollBarInfo info;
        info.min = 0;
        info.max = TotalWidth() - 1;
        info.page = body.width();
        info.pos = scrollX_;
        look.dragging = thumbDrag_ == 2;
        const QRect bar(inner.left(), body.bottom() + 1, body.width(), scrollHeight);
        look.parts = ScrollBarLayoutFor(bar.width(), scrollHeight, ScrollBarMinThumb96, info);
        painter.ScrollBar(client, bar, look);
    }
    if (bars.vertical)
    {
        QtScrollBarLook look;
        look.vertical = true;
        look.window = true;
        ScrollBarInfo info;
        info.min = 0;
        info.max = itemCount_ - 1;
        info.page = CountPerPage();
        info.pos = scrollY_;
        look.dragging = thumbDrag_ == 1;
        const QRect bar(body.right() + 1, inner.top(), ListScrollWidth, body.height());
        look.parts = ScrollBarLayoutFor(bar.height(), ListScrollWidth, ScrollBarMinThumb96, info);
        painter.ScrollBar(client, bar, look);
        if (hBar)
            painter.ScrollBarCorner(client, QRect(body.right() + 1, body.bottom() + 1, ListScrollWidth, scrollHeight));
    }
}

void QtDialogToolbarHeader::Align(const QRect& align, unsigned mask, std::vector<std::wstring> names)
{
    buttons_.clear();
    names_.clear();
    for (int i = 0; i < 6; i++)
        if ((mask & (1u << i)) != 0)
        {
            buttons_.push_back(i);
            names_.push_back(static_cast<size_t>(i) < names.size() ? names[static_cast<size_t>(i)] : std::wstring());
        }
    const int height = ItemSize + 2;
    rect_ = QRect(align.left(), align.top() - height, align.width(), height);
    enabled_ = mask;
    host_.Repaint();
}

void QtDialogToolbarHeader::EnableButtons(unsigned mask)
{
    enabled_ = mask;
    if (pressed_ >= 0 && (enabled_ & (1u << buttons_[static_cast<size_t>(pressed_)])) == 0)
        pressed_ = -1;
    host_.Repaint();
}

QRect QtDialogToolbarHeader::BarRect() const
{
    const int width = static_cast<int>(buttons_.size()) * ItemSize;
    return QRect(rect_.right() + 1 - width - 1, rect_.top() + 1, width, ItemSize);
}

QRect QtDialogToolbarHeader::ButtonRect(size_t index) const
{
    const QRect bar = BarRect();
    return QRect(bar.left() + static_cast<int>(index) * ItemSize, bar.top(), ItemSize, ItemSize);
}

int QtDialogToolbarHeader::ButtonAt(const QPoint& p) const
{
    for (size_t i = 0; i < buttons_.size(); i++)
        if (ButtonRect(i).contains(p))
            return static_cast<int>(i);
    return -1;
}

void QtDialogToolbarHeader::Paint(QImage& client, bool) const
{
    const QtControlColors& c = host_.Painter().Colors();
    const QtGdiText& text = TextFont();
    const QRect r = rect_;
    if (c.dark)
    {
        Fill(client, r, c.face);
        Fill(client, QRect(r.left(), r.top(), r.width(), 1), MainFrameDarkPalette.Border);
        Fill(client, QRect(r.left(), r.bottom(), r.width(), 1), MainFrameDarkPalette.Border);
        Fill(client, QRect(r.left(), r.top(), 1, r.height()), MainFrameDarkPalette.Border);
        Fill(client, QRect(r.right(), r.top(), 1, r.height()), MainFrameDarkPalette.Border);
    }
    else
    {
        Fill(client, r, c.face);
        const SalRgb shadow{166, 166, 166}, light = c.systemHighlight;
        Fill(client, QRect(r.left(), r.top(), r.width(), 1), shadow);
        Fill(client, QRect(r.left(), r.top(), 1, r.height()), shadow);
        Fill(client, QRect(r.left(), r.bottom(), r.width(), 1), light);
        Fill(client, QRect(r.right(), r.top(), 1, r.height()), light);
    }
    const QRect textRect(r.left() + 5, r.top(), r.width() - 5, r.height());
    const SalRgb ink = c.dark ? c.text : c.windowText;
    DrawClipped(client, textRect, [&](QImage& cell, int ox, int oy) {
        text.Draw(cell, ox, oy + textRect.height() / 2 - text.Metrics().height / 2, text_, Color(ink), !host_.KeyboardCues());
    });
    const SalRgb face = c.dark ? MainFrameDarkPalette.Fill : c.systemFace;
    static QtToolBarImages lightImages, darkImages;
    QtToolBarImages& images = c.dark ? darkImages : lightImages;
    if (!images.IsValid())
        images = QtToolBarImages::BuildHeader(face);
    const QRect bar = BarRect();
    Fill(client, bar, face);
    QtToolBarColors colors{};
    colors.face = face;
    colors.edgeShadow = {166, 166, 166};
    colors.edgeLight = c.systemHighlight;
    colors.dark = c.dark;
    for (size_t i = 0; i < buttons_.size(); i++)
    {
        const QRect b = ButtonRect(i);
        const bool enabled = (enabled_ & (1u << buttons_[i])) != 0;
        const bool checked = (checkedMask_ & (1u << buttons_[i])) != 0;
        const bool down = enabled && (checked || (pressed_ == static_cast<int>(i) && hot_ == static_cast<int>(i)));
        if (checked && enabled && hot_ != static_cast<int>(i))
        {
            const auto light = c.dark ? ToolBarDarkDitherHighlight : c.systemHighlight;
            const auto dark = c.dark ? ToolBarDarkDitherFace : c.systemFace;
            for (int y = 1; y < b.height() - 1; ++y)
                for (int x = 1; x < b.width() - 1; ++x)
                    SetLogicalPixel(client, b.left() + x, b.top() + y,
                                    Color(ToolBarDitherIsHighlight(x, y, 0) ? light : dark).rgb());
        }
        if (enabled && (down || (hot_ == static_cast<int>(i) && pressed_ < 0)))
            QtDrawToolBarFrame(client, b.left(), b.top(), b.right() + 1, b.bottom() + 1, colors,
                               down ? ToolBarFrame::Sunken : ToolBarFrame::Raised);
        const int offset = down ? 1 : 0;
        images.Draw(client, buttons_[i], b.left() + 3 + offset, b.top() + ToolBarImageY(0, ItemSize, 16, down), !enabled, checked);
    }
}

void QtDialogToolbarHeader::MousePress(const QPoint& p, Qt::MouseButton button)
{
    if (button != Qt::LeftButton)
        return;
    const int at = ButtonAt(p);
    if (at >= 0 && (enabled_ & (1u << buttons_[static_cast<size_t>(at)])) != 0)
    {
        pressed_ = at;
        hot_ = at;
        host_.Repaint();
    }
}

void QtDialogToolbarHeader::MouseMove(const QPoint& p, Qt::MouseButtons)
{
    const int at = ButtonAt(p);
    if (at != hot_)
    {
        hot_ = at;
        host_.Repaint();
    }
}

void QtDialogToolbarHeader::MouseRelease(const QPoint& p, Qt::MouseButton button)
{
    const int pressed = pressed_;
    pressed_ = -1;
    host_.Repaint();
    if (button == Qt::LeftButton && pressed >= 0 && ButtonAt(p) == pressed)
        InvokeButton(buttons_[static_cast<size_t>(pressed)] + 1);
}

void QtDialogToolbarHeader::InvokeButton(int button)
{
    if (button >= 1 && button <= 6 && (enabled_ & (1u << (button - 1))) && clicked_)
        clicked_(button);
}

bool QtDialogToolbarHeader::InvokeAccessibleItem(int index)
{
    if (index < 0 || static_cast<size_t>(index) >= buttons_.size() || !clicked_ || !(enabled_ & (1u << buttons_[index])))
        return false;
    InvokeButton(buttons_[index] + 1);
    return true;
}

void QtDialogToolbarHeader::MouseLeave()
{
    hot_ = -1;
    host_.Repaint();
}

SalAccessibleNode QtDialogToolbarHeader::Accessible(bool focused) const
{
    SalAccessibleNode node = QtDialogControl::Accessible(focused);
    node.role = SalAccessibleRole::StaticText;
    if ((Style() & 0x80) == 0)
        node.keyboardShortcut = Shortcut(Text());
    return node;
}

SalAccessibleNode QtDialogToolbarHeader::AccessibleItem(int index) const
{
    SalAccessibleNode node;
    node.role = SalAccessibleRole::PushButton;
    if (index < 0 || static_cast<size_t>(index) >= buttons_.size())
        return node;
    node.name = names_[static_cast<size_t>(index)];
    node.defaultAction = L"Press";
    node.state.unavailable = (enabled_ & (1u << buttons_[static_cast<size_t>(index)])) == 0;
    node.state.checked = (checkedMask_ & (1u << buttons_[static_cast<size_t>(index)])) != 0;
    const QRect b = ButtonRect(static_cast<size_t>(index));
    node.rect = {b.left(), b.top(), b.right() + 1, b.bottom() + 1};
    return node;
}
}

namespace sally::qt
{
namespace
{
int ScriptWidth(const QtGdiText& font, const std::wstring& text)
{
    const std::vector<int> widths = font.CumulativeWidths(text);
    return widths.empty() ? 0 : widths.back();
}
}

QtDialogMultiEdit::QtDialogMultiEdit(QtDialogHost& host, const DialogControlLayout& item)
    : QtDialogControl(host, item), readOnly_((item.style & 0x0800) != 0),
      wantReturn_((item.style & 0x1000) != 0)
{
    model_.SetText(item.control->Text);
}

void QtDialogMultiEdit::Rewrap() const
{
    if ((style_ & 0x0080) != 0)
        return;
    const int width = std::max(1, FormatRect().width());
    if (width != model_.Wrap())
        model_.SetWrap(width, [this](const std::wstring& s) { return ScriptWidth(TextFont(), s); });
}

int QtDialogMultiEdit::Margin() const
{
    return host_.BaseUnits().x / 2;
}

QRect QtDialogMultiEdit::ClientRect() const
{
    QRect r = (style_ & 0x00800000) != 0 ? rect_.adjusted(2, 2, -2, -2) : rect_;
    if ((style_ & 0x00200000) != 0)
        r.setRight(r.right() - ListScrollWidth);
    if ((style_ & 0x00100000) != 0)
        r.setBottom(r.bottom() - ListScrollWidth);
    return r;
}

QRect QtDialogMultiEdit::FormatRect() const
{
    QRect format = ClientRect();
    if ((style_ & 0x00800000) != 0)
    {
        format.adjust(1, 0, -1, 0);
        if (format.height() >= TextFont().Metrics().height + 2)
            format.adjust(0, 1, 0, -1);
    }
    return QRect(format.left() + Margin(), format.top(), std::max(0, format.width() - 2 * Margin()), format.height());
}

int QtDialogMultiEdit::VisibleLines() const
{
    return std::max(1, FormatRect().height() / std::max(1, TextFont().Metrics().height));
}

void QtDialogMultiEdit::ShowCaret()
{
    Rewrap();
    const QtGdiText& font = TextFont();
    model_.ScrollCaret(VisibleLines(), FormatRect().width(), [&font](const std::wstring& s) { return ScriptWidth(font, s); });
}

void QtDialogMultiEdit::SetText(const std::wstring& text)
{
    Rewrap();
    model_.SetText(text);
    host_.Repaint();
}

void QtDialogMultiEdit::SetEditSelection(int start, int end)
{
    model_.SetSelection(start, end);
    ShowCaret();
    host_.Repaint();
}

void QtDialogMultiEdit::ReplaceSelection(const std::wstring& text)
{
    if (model_.Replace(text))
        ShowCaret();
    host_.Repaint();
}

void QtDialogMultiEdit::Changed()
{
    ShowCaret();
    host_.EditUpdated(id_);
}

void QtDialogMultiEdit::Paint(QImage& client, bool focused) const
{
    Rewrap();
    const QtControlPainter& painter = host_.Painter();
    const QtControlColors& c = painter.Colors();
    const bool still = readOnly_ || !Enabled();
    if ((style_ & 0x00800000) != 0)
        painter.EditFrame(client, rect_, Enabled(), readOnly_);
    const QRect inner = ClientRect();
    const bool onFace = still && !c.dark && !host_.ThemedTabPage();
    Fill(client, (style_ & 0x00800000) != 0 ? rect_.adjusted(1, 1, -1, -1) : rect_, still && !c.dark ? c.face : c.window);
    Fill(client, inner, onFace ? c.face : c.window);
    const QRect format = FormatRect().intersected(inner);
    const QtGdiText& font = TextFont();
    const int lineHeight = std::max(1, font.Metrics().height);
    const QColor ink = Color(Enabled() ? c.windowText : c.systemGrayText);
    if (format.width() > 0 && format.height() > 0)
    {
        QImage view = MakePaintImage(format.size(), client.devicePixelRatio());
        const QColor ground = Color(onFace ? c.face : c.window);
        view.fill(ground);
        const int start = model_.SelectionStart(), end = model_.SelectionEnd();
        const int last = std::min(model_.LineCount(), model_.FirstVisible() + VisibleLines() + 1);
        for (int line = model_.FirstVisible(); line < last; line++)
        {
            const int y = (line - model_.FirstVisible()) * lineHeight;
            const std::wstring text = model_.Line(line);
            const int from = model_.LineStart(line);
            font.DrawScript(view, -model_.XOffset(), y, text, ink, ground);
            const int a = std::clamp(start - from, 0, static_cast<int>(text.size()));
            const int b = std::clamp(end - from, 0, static_cast<int>(text.size()));
            if (focused && b > a)
            {
                const int x0 = ScriptWidth(font, text.substr(0, static_cast<size_t>(a))) - model_.XOffset();
                const std::wstring part = text.substr(static_cast<size_t>(a), static_cast<size_t>(b - a));
                Fill(view, QRect(x0, y, ScriptWidth(font, part), lineHeight), c.highlight);
                font.DrawScript(view, x0, y, part, Color(c.highlightText), Color(c.highlight));
            }
        }
        if (focused && Enabled())
        {
            const int line = model_.CaretLine();
            if (line >= model_.FirstVisible() && line < last)
            {
                const std::wstring before =
                    model_.Line(line).substr(0, static_cast<size_t>(model_.Caret() - model_.LineStart(line)));
                Fill(view, QRect(ScriptWidth(font, before) - model_.XOffset(), (line - model_.FirstVisible()) * lineHeight, 1, lineHeight),
                     c.windowText);
            }
        }
        QPainter p(&client);
        p.drawImage(format.topLeft(), view);
    }
    if ((style_ & 0x00200000) != 0)
    {
        QtScrollBarLook look;
        look.vertical = true;
        look.window = true;
        look.dragging = thumbDrag_ == 1;
        const ScrollBarInfo info = VerticalInfo();
        look.enabled = Enabled();
        const QRect bar = VerticalBar();
        look.parts = ScrollBarLayoutFor(bar.height(), ListScrollWidth, ScrollBarMinThumb96, info);
        painter.ScrollBar(client, bar, look);
    }
    if ((style_ & 0x00100000) != 0)
    {
        QtScrollBarLook look;
        look.vertical = false;
        look.window = true;
        look.dragging = thumbDrag_ == 2;
        const ScrollBarInfo info = HorizontalInfo();
        look.enabled = Enabled();
        const QRect bar = HorizontalBar();
        look.parts = ScrollBarLayoutFor(bar.width(), ListScrollWidth, ScrollBarMinThumb96, info);
        painter.ScrollBar(client, bar, look);
        if ((style_ & 0x00200000) != 0)
            painter.ScrollBarCorner(client, QRect(inner.right() + 1, inner.bottom() + 1, ListScrollWidth, ListScrollWidth));
    }
}

void QtDialogMultiEdit::KeyWishes(DialogKeyControl& key) const
{
    key.wantsArrows = true;
    key.wantsChars = !readOnly_;
    key.wantsEnter = wantReturn_ && !readOnly_;
}

bool QtDialogMultiEdit::KeyPress(int key, Qt::KeyboardModifiers modifiers, const std::wstring& text)
{
    Rewrap();
    const bool shift = (modifiers & Qt::ShiftModifier) != 0, ctrl = (modifiers & Qt::ControlModifier) != 0;
    const QtGdiText& font = TextFont();
    const auto width = [&font](const std::wstring& s) { return ScriptWidth(font, s); };
    bool edited = false;
    switch (key)
    {
    case Qt::Key_Left: model_.Left(shift); break;
    case Qt::Key_Right: model_.Right(shift); break;
    case Qt::Key_Up: model_.Vertical(-1, shift, width); break;
    case Qt::Key_Down: model_.Vertical(1, shift, width); break;
    case Qt::Key_PageUp: model_.Vertical(-VisibleLines(), shift, width); break;
    case Qt::Key_PageDown: model_.Vertical(VisibleLines(), shift, width); break;
    case Qt::Key_Home: model_.Home(shift, ctrl); break;
    case Qt::Key_End: model_.End(shift, ctrl); break;
    case Qt::Key_Backspace: edited = !readOnly_ && model_.Backspace(); break;
    case Qt::Key_Delete:
        if (shift && !readOnly_)
            QGuiApplication::clipboard()->setText(QString::fromStdWString(model_.SelectedText()));
        edited = !readOnly_ && model_.Delete();
        break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (!wantReturn_ || readOnly_)
            return false;
        edited = model_.Replace(L"\r\n");
        break;
    default:
        if (ctrl && key == Qt::Key_A)
            model_.SelectAll();
        else if (ctrl && (key == Qt::Key_C || key == Qt::Key_Insert || key == Qt::Key_X))
        {
            if (model_.SelectionEnd() > model_.SelectionStart())
                QGuiApplication::clipboard()->setText(QString::fromStdWString(model_.SelectedText()));
            if (key == Qt::Key_X && !readOnly_)
                edited = model_.Replace(std::wstring());
        }
        else if ((ctrl && key == Qt::Key_V) || (shift && key == Qt::Key_Insert))
            edited = !readOnly_ && model_.Replace(QGuiApplication::clipboard()->text().toStdWString());
        else if (!ctrl && !text.empty() && text[0] >= 32 && !readOnly_)
            edited = model_.Replace(text);
        else
            return false;
    }
    if (edited)
        Changed();
    else
        ShowCaret();
    host_.Repaint();
    return true;
}

QRect QtDialogMultiEdit::VerticalBar() const
{
    const QRect inner = ClientRect();
    return (style_ & 0x00200000) != 0 ? QRect(inner.right() + 1, inner.top(), ListScrollWidth, inner.height()) : QRect();
}

QRect QtDialogMultiEdit::HorizontalBar() const
{
    const QRect inner = ClientRect();
    return (style_ & 0x00100000) != 0 ? QRect(inner.left(), inner.bottom() + 1, inner.width(), ListScrollWidth) : QRect();
}

ScrollBarInfo QtDialogMultiEdit::VerticalInfo() const
{
    return ScrollBarNormalized(0, model_.LineCount() - 1, VisibleLines(), model_.FirstVisible(), true);
}

ScrollBarInfo QtDialogMultiEdit::HorizontalInfo() const
{
    const QtGdiText& font = TextFont();
    int widest = 0;
    for (int line = 0; line < model_.LineCount(); line++)
        widest = std::max(widest, ScriptWidth(font, model_.Line(line)));
    return ScrollBarNormalized(0, std::max(0, widest - 1), FormatRect().width(), model_.XOffset(), true);
}

void QtDialogMultiEdit::ScrollToLine(int first)
{
    const int to = std::clamp(first, 0, std::max(0, model_.LineCount() - VisibleLines()));
    if (to == model_.FirstVisible())
        return;
    model_.SetFirstVisible(to);
    host_.Repaint();
}

void QtDialogMultiEdit::ScrollToX(int x)
{
    const ScrollBarInfo info = HorizontalInfo();
    const int to = std::clamp(x, 0, std::max(0, info.max - info.page + 1));
    if (to == model_.XOffset())
        return;
    model_.SetXOffset(to);
    host_.Repaint();
}

void QtDialogMultiEdit::MouseMove(const QPoint& p, Qt::MouseButtons buttons)
{
    if (thumbDrag_ == 0 || (buttons & Qt::LeftButton) == 0)
        return;
    if (const QRect bar = VerticalBar(); thumbDrag_ == 1 && !bar.isEmpty())
        ScrollToLine(ScrollBarThumbValue(bar.height(), ListScrollWidth, ScrollBarMinThumb96, VerticalInfo(),
                                         p.y() - bar.top() - thumbOffset_));
    else if (const QRect hbar = HorizontalBar(); thumbDrag_ == 2 && !hbar.isEmpty())
        ScrollToX(ScrollBarThumbValue(hbar.width(), ListScrollWidth, ScrollBarMinThumb96, HorizontalInfo(),
                                      p.x() - hbar.left() - thumbOffset_));
}

void QtDialogMultiEdit::MouseRelease(const QPoint&, Qt::MouseButton)
{
    if (thumbDrag_ != 0)
    {
        thumbDrag_ = 0;
        host_.Repaint();
    }
}

bool QtDialogMultiEdit::Wheel(const QPoint&, const QPoint& angleDelta)
{
    if (!Enabled())
        return false;
    bool used = false;
    if (angleDelta.y() != 0 && !VerticalBar().isEmpty())
    {
        ScrollToLine(model_.FirstVisible() - PaneWheelLines(wheelY_, angleDelta.y(), 3));
        used = true;
    }
    if (angleDelta.x() != 0 && !HorizontalBar().isEmpty())
    {
        ScrollToX(model_.XOffset() - PaneWheelLines(wheelX_, angleDelta.x(), 3) * TextFont().Metrics().aveCharWidth);
        used = true;
    }
    return used;
}

void QtDialogMultiEdit::MousePress(const QPoint& p, Qt::MouseButton button)
{
    Rewrap();
    if (button != Qt::LeftButton || !Enabled())
        return;
    const QRect vertical = VerticalBar(), horizontal = HorizontalBar();
    if (vertical.contains(p) || horizontal.contains(p))
    {
        const bool v = vertical.contains(p);
        const QRect bar = v ? vertical : horizontal;
        const int length = v ? bar.height() : bar.width();
        const int at = v ? p.y() - bar.top() : p.x() - bar.left();
        const ScrollBarInfo info = v ? VerticalInfo() : HorizontalInfo();
        const ScrollBarParts parts = ScrollBarLayoutFor(length, ListScrollWidth, ScrollBarMinThumb96, info);
        const int line = v ? 1 : TextFont().Metrics().aveCharWidth, page = v ? VisibleLines() : FormatRect().width();
        const int pos = v ? model_.FirstVisible() : model_.XOffset();
        int to = pos;
        switch (ScrollBarHitTest(length, parts, at))
        {
        case ScrollBarHit::TopArrow:
            to = pos - line;
            break;
        case ScrollBarHit::BottomArrow:
            to = pos + line;
            break;
        case ScrollBarHit::TopTrack:
            to = pos - page;
            break;
        case ScrollBarHit::BottomTrack:
            to = pos + page;
            break;
        case ScrollBarHit::Thumb:
            thumbDrag_ = v ? 1 : 2;
            thumbOffset_ = at - parts.thumbPos;
            host_.Repaint();
            return;
        default:
            return;
        }
        if (v)
            ScrollToLine(to);
        else
            ScrollToX(to);
        return;
    }
    host_.SetFocusToId(id_);
    const QRect format = FormatRect();
    const QtGdiText& font = TextFont();
    const int line = std::clamp(model_.FirstVisible() + (p.y() - format.top()) / std::max(1, font.Metrics().height), 0,
                                model_.LineCount() - 1);
    const int column = model_.ColumnAt(line, p.x() - format.left() + model_.XOffset(),
                                       [&font](const std::wstring& s) { return ScriptWidth(font, s); });
    model_.MoveToLine(line, column, (QGuiApplication::keyboardModifiers() & Qt::ShiftModifier) != 0);
    host_.Repaint();
}

void QtDialogMultiEdit::FocusChanged(bool focused)
{
    if (focused)
        model_.SelectAll();
    host_.Repaint();
}

SalAccessibleNode QtDialogMultiEdit::Accessible(bool focused) const
{
    SalAccessibleNode node = QtDialogControl::Accessible(focused);
    node.role = SalAccessibleRole::Text;
    node.name.clear();
    node.value = model_.Text();
    node.state.focusable = true;
    return node;
}
}
