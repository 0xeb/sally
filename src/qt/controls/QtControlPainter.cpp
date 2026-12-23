// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtControlPainter.h"

#include "../platform/QtDpiImage.h"
#include "../platform/QtThemeParts.h"
#include "common/ui/CommandLineSpec.h"
#include "common/ui/DialogPalette.h"

#include <QPainter>
#include <QPolygon>

#include <algorithm>

namespace sally::qt
{
namespace
{
std::unique_ptr<QtControlPainter>& Current()
{
    static std::unique_ptr<QtControlPainter> painter;
    return painter;
}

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

void Outline(QImage& image, const QRect& r, SalRgb c)
{
    Fill(image, QRect(r.left(), r.top(), r.width(), 1), c);
    Fill(image, QRect(r.left(), r.bottom(), r.width(), 1), c);
    Fill(image, QRect(r.left(), r.top(), 1, r.height()), c);
    Fill(image, QRect(r.right(), r.top(), 1, r.height()), c);
}

const wchar_t* PushButtonStateName(QtButtonLook look)
{
    switch (look)
    {
    case QtButtonLook::Hot:
        return L"Hot";
    case QtButtonLook::Pressed:
        return L"Pressed";
    case QtButtonLook::Disabled:
        return L"Disabled";
    case QtButtonLook::Default:
        return L"Defaulted";
    default:
        return L"Normal";
    }
}

QtThemePart PushButtonPart(QtButtonLook look)
{
    return QtTheme::PushButton(PushButtonStateName(look), static_cast<int>(look));
}

QtThemePart CheckPart(const QtCheckLook& look)
{
    const int base = look.mixed && !look.radio ? 8 : look.checked ? 4 : 0;
    const int state = base + static_cast<int>(look.state == QtButtonLook::Default ? QtButtonLook::Normal : look.state);
    return look.radio ? QtTheme::RadioButton(state) : QtTheme::CheckBox(state);
}
}

QtControlColors QtControlColors::For(const QtControlColors& light, bool darkTheme)
{
    QtControlColors c = light;
    c.systemText = light.text;
    c.systemFace = light.face;
    c.systemGrayText = light.grayText;
    c.systemWindow = light.window;
    c.systemWindowText = light.windowText;
    if (!darkTheme)
        return c;
    c.dark = true;
    c.face = DialogDarkBackground;
    c.text = DialogDarkText;
    c.window = DarkInputBackground;
    c.windowText = DarkInputText;
    c.grayText = DialogDarkDisabledText;
    return c;
}

QtSallyControlPainter::QtSallyControlPainter(const QtControlColors& colors)
    : colors_(colors)
{
}

void QtSallyControlPainter::PushButton(QImage& image, const QRect& rect, QtButtonLook look, bool parentPainted) const
{
    if (!parentPainted)
        Fill(image, rect, colors_.face);
    if (colors_.dark)
    {
        Fill(image, rect, look == QtButtonLook::Hot        ? DialogDarkButtonHot
                          : look == QtButtonLook::Pressed  ? DialogDarkButtonPressed
                          : look == QtButtonLook::Disabled ? colors_.face
                                                           : DialogDarkButtonFace);
        Outline(image, rect, look == QtButtonLook::Default    ? DialogDarkHighlight
                             : look == QtButtonLook::Disabled ? DarkDialogFrame
                                                              : DialogDarkButtonEdge);
        return;
    }
    QtDrawThemePart(image, rect, PushButtonPart(look));
}

QRect QtSallyControlPainter::PushButtonContent(const QRect& rect, QtButtonLook look) const
{
    return QtThemeContentRect(rect, PushButtonPart(look));
}

SalRgb QtSallyControlPainter::PushButtonTextColor(QtButtonLook look) const
{
    if (colors_.dark)
        return look == QtButtonLook::Disabled ? colors_.grayText : colors_.text;
    SalRgb color;
    if (QtThemeTextColor(PushButtonPart(look), color))
        return color;
    return look == QtButtonLook::Disabled ? colors_.grayText : SalRgb{0, 0, 0};
}

QSize QtSallyControlPainter::CheckGlyphSize(const QtCheckLook& look) const
{
    QSize size;
    if (!QtThemePartSize(CheckPart(look), size))
        size = QSize(13, 13);
    return size;
}

QRect QtSallyControlPainter::CheckContent(const QRect& rect, const QtCheckLook& look) const
{
    return QtThemeContentRect(rect, CheckPart(look));
}

void QtSallyControlPainter::CheckGlyph(QImage& image, const QRect& box, const QtCheckLook& look) const
{
    QtDrawThemePart(image, box, CheckPart(look));
}

bool QtSallyControlPainter::CheckTextColor(const QtCheckLook& look, SalRgb& color) const
{
    return QtThemeTextColor(CheckPart(look), color);
}

void QtSallyControlPainter::GroupBoxFrame(QImage& image, const QRect& frame, const QRect& caption, bool enabled) const
{
    const QtThemePart part = QtTheme::GroupBox(enabled ? 1 : 2);
    const QRect content = QtThemeContentRect(frame, part);
    const QRect bounds = LogicalImageRect(image);
    QImage drawn = image.copy();
    QtDrawThemePart(drawn, frame, part);
    for (int y = frame.top(); y <= frame.bottom(); y++)
        for (int x = frame.left(); x <= frame.right(); x++)
            if (!content.contains(x, y) && !caption.contains(x, y) && bounds.contains(x, y))
                CopyLogicalPixel(image, drawn, x, y);
}

bool QtSallyControlPainter::GroupBoxTextColor(bool enabled, SalRgb& color) const
{
    return QtThemeTextColor(QtTheme::GroupBox(enabled ? 1 : 2), color);
}

QRect QtSallyControlPainter::ComboButtonRect(const QRect& rect, int scrollWidth) const
{
    if (colors_.dark)
    {
        const CommandLineRect b = DarkComboButtonRect(rect.width(), rect.height(), scrollWidth);
        return QRect(rect.left() + b.left, rect.top() + b.top, b.right - b.left, b.bottom - b.top);
    }
    return QRect(rect.right() + 1 - 2 - scrollWidth, rect.top() + 2, scrollWidth, rect.height() - 4);
}

QRect QtSallyControlPainter::ComboEditRect(const QRect& rect, int scrollWidth) const
{
    const int buttonLeft = rect.right() + 1 - 2 - scrollWidth;
    return QRect(rect.left() + 3, rect.top() + 3, buttonLeft - 1 - (rect.left() + 3), rect.height() - 6);
}

void QtSallyControlPainter::ComboBox(QImage& image, const QRect& rect, int scrollWidth, QtButtonLook buttonLook,
                                     bool enabled) const
{
    if (colors_.dark)
    {
        Fill(image, rect, DarkInputBackground);
        const QRect button = ComboButtonRect(rect, scrollWidth);
        if (!button.isEmpty())
        {
            Fill(image, button, DarkComboButton);
            Fill(image, QRect(button.left(), button.top(), 1, button.height()), DarkComboLine);
            const CommandLineRect b{button.left(), button.top(), button.right() + 1, button.bottom() + 1};
            const DarkComboArrowPoints arrow = DarkComboArrow(b);
            const SalRgb ink = enabled ? DarkInputText : DialogDarkDisabledText;
            int y = arrow.y[0];
            for (const DarkComboArrowRow& row : DarkComboArrowRows)
            {
                Fill(image, QRect(arrow.x[2] + row.left, y, row.right - row.left + 1, 1), ink);
                y++;
            }
        }
        Outline(image, rect, DarkDialogFrame);
        return;
    }
    QtDrawThemePart(image, rect, QtTheme::ComboBox(enabled ? 1 : 4));
    const wchar_t* state = !enabled                                ? L"Disabled"
                           : buttonLook == QtButtonLook::Pressed   ? L"Pressed"
                           : buttonLook == QtButtonLook::Hot       ? L"Hot"
                                                                   : L"Normal";
    const int stateId = !enabled ? 4 : buttonLook == QtButtonLook::Pressed ? 3 : buttonLook == QtButtonLook::Hot ? 2 : 1;
    QtDrawThemePart(image, ComboButtonRect(rect, scrollWidth), QtTheme::ComboDropDownButton(state, stateId));
}

void QtSallyControlPainter::ScrollBar(QImage& image, const QRect& rect, const QtScrollBarLook& look) const
{
    const bool v = look.vertical;
    const ScrollBarParts& p = look.parts;
    auto partState = [&](ScrollBarHit part) {
        if (!look.enabled)
            return 4;
        if (part == ScrollBarHit::Thumb && look.dragging)
            return 3;
        if (look.pressed == part)
            return 3;
        if (look.pressed == ScrollBarHit::Nowhere && look.hot == part)
            return 2;
        return 1;
    };
    auto arrowState = [&](ScrollBarHit part, int base) {
        const int s = partState(part);
        return base + (s - 1);
    };
    auto span = [&](int from, int to) {
        return v ? QRect(rect.left(), rect.top() + from, rect.width(), to - from)
                 : QRect(rect.left() + from, rect.top(), to - from, rect.height());
    };
    const int length = v ? rect.height() : rect.width();
    if (colors_.dark)
    {
        Fill(image, rect, DarkInputBackground);
        auto arrow = [&](const QRect& r, ScrollBarHit part, int sign) {
            if (r.isEmpty())
                return;
            const int s = partState(part);
            if (s == 2 || (s == 3 && look.hot == part))
                Fill(image, r, DialogDarkInactiveSelection);
            const int x = r.left() + r.width() / 2, y = r.top() + r.height() / 2;
            const int half = std::max(2, std::min(r.width(), r.height()) * 3 / 16);
            QPolygon triangle;
            if (v)
                triangle << QPoint(x - half, y - sign * half / 2) << QPoint(x + half, y - sign * half / 2)
                         << QPoint(x, y + sign * half / 2);
            else
                triangle << QPoint(x - sign * half / 2, y - half) << QPoint(x - sign * half / 2, y + half)
                         << QPoint(x + sign * half / 2, y);
            QPainter painter(&image);
            painter.setPen(Qt::NoPen);
            painter.setBrush(Color(s == 4 ? DialogDarkDisabledText : DarkInputText));
            painter.drawPolygon(triangle);
        };
        arrow(span(0, p.arrowSize), ScrollBarHit::TopArrow, -1);
        arrow(span(length - p.arrowSize, length), ScrollBarHit::BottomArrow, 1);
        if (p.thumbSize > 0)
        {
            const QRect thumb = span(p.thumbPos, p.thumbPos + p.thumbSize);
            const QRect inset = v ? thumb.adjusted(2, 0, -2, 0) : thumb.adjusted(0, 2, 0, -2);
            const int s = partState(ScrollBarHit::Thumb);
            Fill(image, inset.isEmpty() ? thumb : inset,
                 s == 4   ? DarkDialogFrame
                 : s == 3 ? DialogDarkScrollThumbPressed
                 : s == 2 ? DialogDarkScrollThumbHot
                          : DialogDarkScrollThumb);
        }
        return;
    }
    QtDrawThemePart(image, span(0, p.arrowSize),
                    QtTheme::ScrollBarPart(L"ArrowBtn", 1, arrowState(ScrollBarHit::TopArrow, v ? 1 : 9)));
    QtDrawThemePart(image, span(length - p.arrowSize, length),
                    QtTheme::ScrollBarPart(L"ArrowBtn", 1, arrowState(ScrollBarHit::BottomArrow, v ? 5 : 13)));
    auto track = [&](const QRect& r, bool upper) {
        if (r.isEmpty())
            return;
        if (look.window &&
            QtDrawThemePart(image, r,
                            QtTheme::ScrollBarPart(v ? (upper ? L"UpperTrackVert" : L"LowerTrackVert") : (upper ? L"UpperTrackHorz" : L"LowerTrackHorz"),
                                                   v ? (upper ? 7 : 6) : (upper ? 5 : 4), partState(ScrollBarHit::Nowhere))))
            return;
        const QRect bounds = LogicalImageRect(image);
        for (int y = r.top(); y <= r.bottom(); y++)
            for (int x = r.left(); x <= r.right(); x++)
            {
                const bool odd = ((x - rect.left()) + (y - rect.top())) & 1;
                const SalRgb c = odd ? colors_.systemHighlight : colors_.systemFace;
                if (bounds.contains(x, y))
                    SetLogicalPixel(image, x, y, qRgb(c.R, c.G, c.B));
            }
    };
    if (p.thumbPos > 0)
        track(span(p.arrowSize, p.thumbPos), false);
    if (p.thumbSize > 0)
    {
        const QRect thumb = span(p.thumbPos, p.thumbPos + p.thumbSize);
        const int state = partState(ScrollBarHit::Thumb);
        QtDrawThemePart(image, thumb, QtTheme::ScrollBarPart(v ? L"ThumbBtnVert" : L"ThumbBtnHorz", v ? 3 : 2, state));
        const QtThemePart gripper = QtTheme::ScrollBarPart(v ? L"GripperVert" : L"GripperHorz", v ? 9 : 8, state);
        QSize size;
        QMargins margins;
        if (QtThemePartSize(gripper, size) &&
            QtThemeContentMargins(QtTheme::ScrollBarPart(v ? L"ThumbBtnVert" : L"ThumbBtnHorz", v ? 3 : 2, state), margins))
        {
            const bool fits = v ? size.height() <= p.thumbSize - margins.top() - margins.bottom()
                                : size.width() <= p.thumbSize - margins.left() - margins.right();
            if (fits)
                QtDrawThemePart(image, thumb, gripper);
        }
    }
    const int lowerFrom = p.thumbSize > 0 ? p.thumbPos + p.thumbSize : p.arrowSize;
    if (length - p.arrowSize > lowerFrom)
        track(span(lowerFrom, length - p.arrowSize), true);
}

void QtSallyControlPainter::ScrollBarCorner(QImage& image, const QRect& rect) const
{
    Fill(image, rect, colors_.dark ? colors_.face : colors_.systemFace);
}

void QtSallyControlPainter::EditOverlay(QImage& image, const QRect& edit) const
{
    if (colors_.dark)
        Outline(image, edit, DarkDialogFrame);
}

void QtSallyControlPainter::EditFrame(QImage& image, const QRect& rect, bool enabled, bool readOnly) const
{
    if (!colors_.dark && QtDrawThemePart(image, rect,
                                         !enabled   ? QtTheme::EditText(L"Disabled", 4)
                                         : readOnly ? QtTheme::EditText(L"ReadOnly", 6)
                                                    : QtTheme::EditText(L"Normal", 1)))
        return;
    Fill(image, rect, colors_.windowFrame);
}

void QtSallyControlPainter::UpDownArrow(QImage& image, const QRect& rect, bool up, QtButtonLook look) const
{
    if (!colors_.dark)
    {
        StyledUpDownArrow(image, rect, up, look);
        return;
    }
    Fill(image, rect, colors_.face);
    Outline(image, rect, colors_.windowFrame);
}

void QtSallyControlPainter::TrackBar(QImage& image, const QRect& channel, const QRect& thumb, QtButtonLook look, bool focused) const
{
    const int state = look == QtButtonLook::Disabled ? 5 : look == QtButtonLook::Pressed ? 3 : look == QtButtonLook::Hot ? 2 : focused ? 4 : 1;
    constexpr const wchar_t* names[] = {L"", L"Normal", L"Hot", L"Pressed", L"Focused", L"Disabled"};
    if (colors_.dark || !QtDrawThemePart(image, channel, {L"TrackBar", L"Track", 1, L"Normal", 1}))
    {
        Fill(image, channel, colors_.window);
        Outline(image, channel, colors_.grayText);
    }
    if (colors_.dark || !QtDrawThemePart(image, thumb, {L"TrackBar", L"Thumb", 3, names[state], state}))
        Fill(image, thumb, look == QtButtonLook::Disabled ? colors_.grayText : colors_.highlight);
}

void QtSallyControlPainter::StyledUpDownArrow(QImage& image, const QRect& rect, bool up, QtButtonLook look) const
{
    const int stateId = look == QtButtonLook::Disabled ? 4 : look == QtButtonLook::Pressed ? 3 : look == QtButtonLook::Hot ? 2 : 1;
    const wchar_t* state = stateId == 4 ? L"Disabled" : stateId == 3 ? L"Pressed" : stateId == 2 ? L"Hot" : L"Normal";
    if (QtDrawThemePart(image, rect, QtTheme::SpinArrow(up, state, stateId)))
        return;
    Fill(image, rect, colors_.face);
    Outline(image, rect, colors_.windowFrame);
}

void QtSallyControlPainter::UpDownBuddyBackground(QImage& image, const QRect& buddy, const QRect& clip) const
{
    QImage drawn = image.copy();
    if (colors_.dark || !QtDrawThemePart(drawn, buddy, QtTheme::EditBackground()))
        return;
    const QRect bounds = LogicalImageRect(image);
    for (int y = clip.top(); y <= clip.bottom(); y++)
        for (int x = clip.left(); x <= clip.right(); x++)
            if (bounds.contains(x, y))
                CopyLogicalPixel(image, drawn, x, y);
}

void QtSallyControlPainter::DropDownButton(QImage& image, const QRect& rect, QtButtonLook look) const
{
    const int stateId = look == QtButtonLook::Disabled ? 4 : look == QtButtonLook::Pressed ? 3 : look == QtButtonLook::Hot ? 2 : 1;
    const wchar_t* state = stateId == 4 ? L"Disabled" : stateId == 3 ? L"Pressed" : stateId == 2 ? L"Hot" : L"Normal";
    if (!colors_.dark && QtDrawThemePart(image, rect, QtTheme::DatePickerButton(state, stateId)))
        return;
    Fill(image, rect, colors_.face);
    Outline(image, rect, colors_.windowFrame);
}

void QtSallyControlPainter::StatusBar(QImage& image, const QRect& bar, const std::vector<QRect>& panes, bool sizeGrip) const
{
    if (!colors_.dark && QtDrawThemePart(image, bar, QtTheme::StatusPart(L"", 0)))
    {
        for (size_t i = 0; i < panes.size(); i++)
        {
            const bool gripper = sizeGrip && i + 1 == panes.size();
            QtDrawThemePart(image, panes[i], gripper ? QtTheme::StatusPart(L"GripperPane", 2) : QtTheme::StatusPart(L"Pane", 1));
        }
        QSize grip;
        if (sizeGrip && QtThemePartSize(QtTheme::StatusPart(L"Gripper", 3), grip))
            QtDrawThemePart(image, QRect(bar.right() + 1 - grip.width(), bar.bottom() + 1 - grip.height(), grip.width(), grip.height()),
                            QtTheme::StatusPart(L"Gripper", 3));
        return;
    }
    Fill(image, bar, colors_.face);
}

void QtSallyControlPainter::ListViewFrame(QImage& image, const QRect& window) const
{
    if (QtDrawThemePart(image, window, QtTheme::ListViewBackground()))
        return;
    Fill(image, window, colors_.window);
    Outline(image, window, colors_.windowFrame);
}

void QtSallyControlPainter::TreeViewFrame(QImage& image, const QRect& window) const
{
    if (QtDrawThemePart(image, window, {colors_.dark ? L"TreeView" : L"Explorer::TreeView", L"", 0, L"", 0}))
        return;
    ListViewFrame(image, window);
}

void QtSallyControlPainter::TreeViewGlyph(QImage& image, const QRect& rect, bool expanded) const
{
#ifdef _WIN32
    const QtThemePart part{colors_.dark ? L"DarkMode_Explorer::TreeView;TreeView" : L"Explorer::TreeView", L"Glyph", 2,
                           expanded ? L"Opened" : L"Closed", expanded ? 2 : 1};
    QRect target = rect;
    QSize size;
    if (QtThemePartSize(part, size) && size.width() > 0 && size.height() > 0 && size.width() <= rect.width() &&
        size.height() <= rect.height())
        target = QRect(rect.x() + (rect.width() - size.width()) / 2, rect.y() + (rect.height() - size.height()) / 2,
                       size.width(), size.height());
    QtDrawThemePart(image, target, part);
#else
    QtDrawThemePart(image, rect, {colors_.dark ? L"TreeView" : L"Explorer::TreeView", L"Glyph", 2,
                                  expanded ? L"Opened" : L"Closed", expanded ? 2 : 1});
#endif
}

void QtSallyControlPainter::SizeGrip(QImage& image, const QRect& rect) const
{
    Fill(image, rect, colors_.dark ? colors_.face : colors_.systemFace);
    QtDrawThemePart(image, rect, QtTheme::ScrollBarPart(L"SizeBox", 10, 1));
}

void QtSallyControlPainter::HeaderItem(QImage& image, const QRect& rect, int state) const
{
    if (!colors_.dark && QtDrawThemePart(image, rect, QtTheme::HeaderItem(state)))
        return;
    Fill(image, rect, colors_.face);
}

QRect QtSallyControlPainter::HeaderItemContent(const QRect& rect, int state) const
{
    return colors_.dark ? rect : QtThemeContentRect(rect, QtTheme::HeaderItem(state));
}

void QtSallyControlPainter::FocusRect(QImage& image, const QRect& rect, const QPoint&) const
{
    if (rect.isEmpty())
        return;
    if (image.format() != QImage::Format_RGB32 && image.format() != QImage::Format_ARGB32)
        image = image.convertToFormat(QImage::Format_RGB32);
    const QSize bounds = LogicalImageSize(image);
    auto invert = [&image, &rect, bounds](int x, int y) {
        if (x >= 0 && y >= 0 && x < bounds.width() && y < bounds.height() && ((rect.right() - x + y - rect.top()) & 1) == 0)
            InvertLogicalPixel(image, x, y);
    };
    const int l = rect.left(), t = rect.top(), r = rect.right(), b = rect.bottom();
    for (int x = l; x <= r; x++)
    {
        invert(x, t);
        if (b > t)
            invert(x, b);
    }
    for (int y = t + 1; y < b; y++)
    {
        invert(l, y);
        if (r > l)
            invert(r, y);
    }
}

void QtSetControlPainter(std::unique_ptr<QtControlPainter> painter)
{
    Current() = std::move(painter);
}

const QtControlPainter& QtControls()
{
    if (!Current())
        Current() = std::make_unique<QtSallyControlPainter>(QtControlColors{
            false, {240, 240, 240}, {0, 0, 0}, {255, 255, 255}, {0, 0, 0}, {0, 120, 215}, {255, 255, 255}, {109, 109, 109}});
    return *Current();
}

const QtControlPainter& QtLightControls()
{
    const QtControlColors& c = QtControls().Colors();
    QtControlColors light = c;
    light.dark = false;
    light.face = c.systemFace;
    light.text = c.systemText;
    light.window = c.systemWindow;
    light.windowText = c.systemWindowText;
    light.grayText = c.systemGrayText;
    auto same = [](SalRgb a, SalRgb b) { return a.R == b.R && a.G == b.G && a.B == b.B; };
    static std::vector<std::unique_ptr<QtSallyControlPainter>> painters;
    for (const auto& p : painters)
    {
        const QtControlColors& k = p->Colors();
        if (same(k.face, light.face) && same(k.text, light.text) && same(k.window, light.window)
            && same(k.windowText, light.windowText) && same(k.grayText, light.grayText)
            && same(k.highlight, light.highlight) && same(k.highlightText, light.highlightText))
            return *p;
    }
    painters.push_back(std::make_unique<QtSallyControlPainter>(light));
    return *painters.back();
}
}
