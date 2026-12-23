// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtCommandLine.h"
#include "../platform/QtDpiImage.h"

#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>

#include "QtPathText.h"
#include "../controls/QtControlPainter.h"
#include "../controls/QtListPopup.h"
#include "../platform/QtPlatformServices.h"
#include "../platform/QtShellIcons.h"
#include "common/ui/PngPixels.h"

#include <QFile>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QStringList>

#include <algorithm>
#include <cstdint>

#include <vector>

namespace sally::qt
{
namespace
{
QColor Color(SalRgb c)
{
    return QColor(c.R, c.G, c.B);
}

void Fill(QImage& image, const CommandLineRect& r, SalRgb c)
{
    QPainter painter(&image);
    painter.fillRect(r.left, r.top, r.right - r.left, r.bottom - r.top, Color(c));
}

void Outline(QImage& image, const CommandLineRect& r, SalRgb c)
{
    Fill(image, {r.left, r.top, r.right, r.top + 1}, c);
    Fill(image, {r.left, r.bottom - 1, r.right, r.bottom}, c);
    Fill(image, {r.left, r.top, r.left + 1, r.bottom}, c);
    Fill(image, {r.right - 1, r.top, r.right, r.bottom}, c);
}

int WidthBefore(const std::vector<int>& widths, int chars)
{
    if (chars <= 0 || widths.empty())
        return 0;
    return widths[static_cast<size_t>(std::min<int>(chars, static_cast<int>(widths.size())) - 1)];
}
}

QtCommandLineColors QtCommandLineColors::For(const MainFramePaletteColors& system, SalRgb window, SalRgb windowText,
                                             bool darkTheme)
{
    QtCommandLineColors colors;
    colors.face = system.Fill;
    colors.shadow = system.LineDark;
    colors.hilight = system.LineLight;
    colors.window = darkTheme ? DarkInputBackground : window;
    colors.windowText = darkTheme ? DarkCommandLineText : windowText;
    colors.dark = darkTheme;
    return colors;
}

QtCommandLine::QtCommandLine(const std::wstring& directory, const std::string& comboButtonFile,
                             const QtCommandLineColors& colors, const QtMenuFontSpec& envFont, int scrollWidth,
                             QtCommandLineHost host, QWidget* parent)
    : QWidget(parent),
      prompt_(CommandLinePromptText(directory)),
      colors_(colors),
      text_(envFont),
      scrollWidth_(scrollWidth),
      host_(std::move(host))
{
    promptWidth_ = PromptWidth(prompt_);
    setCursor(Qt::ArrowCursor);
    setMouseTracking(true);
    setFocusPolicy(Qt::NoFocus);
    setAttribute(Qt::WA_InputMethodEnabled);
    QtEditLine::WordBreak words;
    words.backward = [this](const std::wstring& text, int caret) { return CommandLineWordBackward(text, caret, rightBreak_); };
    words.forward = [this](const std::wstring& text, int caret) { return CommandLineWordForward(text, caret, rightBreak_); };
    words.at = [this](const std::wstring& text, int caret, int& start, int& end) {
        CommandLineWordAt(text, caret, start, end, rightBreak_);
    };
    words.deleteBefore = [this](std::wstring& text, int start, int end, int& caret) {
        return CommandLineDeleteWordBefore(text, start, end, caret, rightBreak_);
    };
    line_.SetWordBreak(std::move(words));
    QFile file(QString::fromStdString(comboButtonFile));
    if (!comboButtonFile.empty() && file.open(QIODevice::ReadOnly))
    {
        const QByteArray data = file.readAll();
        int w = 0, h = 0;
        std::vector<std::uint32_t> pixels;
        if (DecodePngPixels(data.constData(), static_cast<size_t>(data.size()), 0, w, h, pixels))
        {
            comboButton_ = QImage(w, h, QImage::Format_RGB32);
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++)
                    comboButton_.setPixel(x, y, 0xFF000000u | pixels[static_cast<size_t>(y) * w + x]);
        }
    }
}

QtCommandLine::~QtCommandLine()
{
    destroying_ = true;
    if (popup_ != nullptr)
        delete popup_.data();
}

bool QtCommandLine::Dropped() const { return popup_ != nullptr; }

void QtCommandLine::SetDirectory(const std::wstring& directory)
{
    const std::wstring prompt = CommandLinePromptText(directory);
    if (prompt == prompt_)
        return;
    prompt_ = prompt;
    promptWidth_ = PromptWidth(prompt_);
    Layout();
    PublishPrompt();
    update();
}

int QtCommandLine::PromptWidth(const std::wstring& prompt) const
{
    if (PathTextHasRightToLeft(prompt))
        return WidthBefore(text_.CumulativeWidths(prompt, true), static_cast<int>(prompt.size()));
    return text_.PlainWidth(prompt);
}

void QtCommandLine::PublishPrompt()
{
    const CommandLineRect prompt = Children().prompt;
    const std::wstring compact = DisplayPrompt();
    const std::vector<int> widths = text_.CumulativeWidths(compact, true);
    QStringList segments;
    for (const PathTextSpan& span : PathTextNameSpans(compact, [&widths](int chars) { return WidthBefore(widths, chars); }))
        segments << QString("%1,%2").arg(prompt.left + span.left).arg(prompt.left + span.right);
    setProperty("promptSegments", segments.join(QLatin1Char(';')));
}

void QtCommandLine::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    PublishPrompt();
}

int QtCommandLine::NeededHeight() const
{
    return CommandLineNeededHeight(text_.Metrics().height);
}

CommandLineChildren QtCommandLine::Children() const
{
    return ComputeCommandLineChildren(width(), CommandLinePromptWidth(promptWidth_, prompt_.empty()),
                                      text_.Metrics().height, scrollWidth_);
}

std::wstring QtCommandLine::DisplayPrompt() const
{
    const CommandLineRect prompt = Children().prompt;
    return text_.CompactPath(prompt_, prompt.right - prompt.left - (CommandLinePromptSpace - 1));
}

void QtCommandLine::PaintPrompt(QImage& image, const CommandLineRect& prompt) const
{
    Fill(image, prompt, colors_.window);
    QImage cell = MakePaintImage(prompt.right - prompt.left, prompt.bottom - prompt.top, image.devicePixelRatio());
    if (cell.isNull())
        return;
    cell.fill(Color(colors_.window));
    const std::wstring compact = DisplayPrompt();
    const std::vector<int> widths = PathTextHasRightToLeft(compact) ? text_.CumulativeWidths(compact, true) : std::vector<int>();
    const auto runs = PathTextRuns(compact, [&widths](int chars) { return WidthBefore(widths, chars); });
    QtDrawPathText(text_, cell, 0, (cell.height() - text_.Metrics().height) / 2, compact, runs, Color(colors_.windowText));
    QPainter painter(&image);
    painter.drawImage(prompt.left, prompt.top, cell);
}

void QtCommandLine::PaintLight(QImage& image) const
{
    const int cx = width(), cy = height();
    image.fill(Color(colors_.window));
    Outline(image, {0, 0, cx, cy}, colors_.face);
    Fill(image, {1, 2, 2, cy - 2}, colors_.shadow);
    Fill(image, {1, 1, cx - 2, 2}, colors_.shadow);
    Fill(image, {cx - 2, 1, cx - 1, cy - 2}, colors_.hilight);
    Fill(image, {1, cy - 2, cx - 1, cy - 1}, colors_.hilight);
    Outline(image, CommandLineClearRect(cx, cy, scrollWidth_), colors_.window);
    const CommandLineRect button = ThemedComboButtonRect(cx, cy, scrollWidth_);
    const int bw = button.right - button.left, bh = button.bottom - button.top;
    std::vector<SalRgb> cell(static_cast<size_t>(bw) * bh, colors_.window);
    if (bw > 0 && bh > 0 && QtDrawThemedComboButton(bw, bh, cell))
    {
        QImage drawn(bw, bh, QImage::Format_RGB32);
        for (int y = 0; y < bh; y++)
            for (int x = 0; x < bw; x++)
            {
                const SalRgb c = cell[static_cast<size_t>(y) * bw + x];
                drawn.setPixel(x, y, qRgb(c.R, c.G, c.B));
            }
        QPainter(&image).drawImage(button.left, button.top, drawn);
    }
    else if (!comboButton_.isNull())
        QPainter(&image).drawImage(button.left, button.top, comboButton_);
    const CommandLineChildren children = Children();
    PaintPrompt(image, children.prompt);
    PaintEdit(image, children.edit);
}

void QtCommandLine::PaintDark(QImage& image) const
{
    const int cx = width(), cy = height();
    const CommandLineChildren children = Children();
    image.fill(Color(DarkInputBackground));
    const CommandLineRect button = DarkComboButtonRect(cx, cy, scrollWidth_);
    if (button.right > button.left && button.bottom > button.top)
    {
        Fill(image, button, DarkComboButton);
        Fill(image, {button.left, button.top, button.left + 1, button.bottom}, DarkComboLine);
        const DarkComboArrowPoints arrow = DarkComboArrow(button);
        const int centerX = arrow.x[2];
        int y = arrow.y[0];
        for (const DarkComboArrowRow& row : DarkComboArrowRows)
        {
            Fill(image, {centerX + row.left, y, centerX + row.right + 1, y + 1}, DarkInputText);
            y++;
        }
    }
    Outline(image, {0, 0, cx, cy}, DarkDialogFrame);
    PaintEdit(image, children.edit);
    Outline(image, children.edit, DarkDialogFrame);
    PaintPrompt(image, children.prompt);
}

void QtCommandLine::PaintEdit(QImage& image, const CommandLineRect& edit) const
{
    Fill(image, edit, isEnabled() ? colors_.window : colors_.face);
    const QRect area(edit.left, edit.top, edit.right - edit.left, edit.bottom - edit.top);
    const QtControlColors& c = QtControls().Colors();
    const QtEditLine::Colors ink{Color(colors_.dark ? DarkInputText : colors_.windowText),
                                 Color(colors_.dark ? SalRgb{140, 140, 140} : c.systemGrayText), Color(c.highlight),
                                 Color(c.highlightText)};
    line_.Paint(image, area, edit.top, ink, true, true, hasFocus() || Dropped());
}

void QtCommandLine::mouseMoveEvent(QMouseEvent* event)
{
    const CommandLineRect edit = Children().edit;
    const QPoint p = event->position().toPoint();
    const bool inEdit = p.x() >= edit.left && p.x() < edit.right && p.y() >= edit.top && p.y() < edit.bottom;
    const Qt::CursorShape shape = inEdit ? Qt::IBeamCursor : Qt::ArrowCursor;
    if (cursor().shape() != shape)
        setCursor(shape);
    if (line_.Selecting() && (event->buttons() & Qt::LeftButton))
    {
        line_.Move(p.x() - edit.left);
        Publish();
        update();
    }
    QWidget::mouseMoveEvent(event);
}

void QtCommandLine::paintEvent(QPaintEvent*)
{
    QImage image = MakePaintImage(size(), devicePixelRatioF());
    if (image.isNull())
        return;
    if (colors_.dark)
        PaintDark(image);
    else
        PaintLight(image);
    QPainter(this).drawImage(0, 0, image);
}

SalAccessibleNode QtCommandLine::AccessibleSelf() const
{
    SalAccessibleNode node;
    node.role = SalAccessibleRole::Client;
    node.rect = {0, 0, width(), height()};
    return node;
}

int QtCommandLine::AccessibleChildCount() const
{
    return 2;
}

SalAccessibleNode QtCommandLine::AccessibleChild(int index) const
{
    const CommandLineChildren children = Children();
    SalAccessibleNode node;
    const CommandLineRect& r = index == 0 ? children.edit : children.prompt;
    node.role = index == 0 ? SalAccessibleRole::Text : SalAccessibleRole::Client;
    if (index == 0)
    {
        node.value = line_.Text();
        node.state.focused = hasFocus();
    }
    if (index == 1)
        node.name = prompt_;
    node.rect = {r.left, r.top, r.right, r.bottom};
    return node;
}

bool QtCommandLine::InEdit(const QPoint& p) const
{
    const CommandLineChildren children = Children();
    return p.x() >= children.edit.left && p.x() < children.edit.right && p.y() >= children.edit.top &&
           p.y() < children.edit.bottom;
}

namespace
{
bool MainAccelerator(int key, Qt::KeyboardModifiers modifiers)
{
    const bool ctrl = (modifiers & Qt::ControlModifier) != 0, alt = (modifiers & Qt::AltModifier) != 0,
               shift = (modifiers & Qt::ShiftModifier) != 0, keypad = (modifiers & Qt::KeypadModifier) != 0;
    if (key >= Qt::Key_F1 && key <= Qt::Key_F24)
        return true;
    if (key == Qt::Key_P && modifiers == (Qt::ControlModifier | Qt::ShiftModifier))
        return true;
    if ((key == Qt::Key_Left || key == Qt::Key_Right) && alt && !ctrl && !shift)
        return true;
    if (keypad && (key == Qt::Key_Plus || key == Qt::Key_Minus || key == Qt::Key_Asterisk) && (ctrl || shift) && !alt)
        return true;
    return key == Qt::Key_Escape && shift && !ctrl && !alt;
}

bool DigitKey(int key)
{
    static const int shifted[] = {Qt::Key_ParenRight, Qt::Key_Exclam, Qt::Key_At, Qt::Key_NumberSign, Qt::Key_Dollar,
                                  Qt::Key_Percent, Qt::Key_AsciiCircum, Qt::Key_Ampersand, Qt::Key_Asterisk, Qt::Key_ParenLeft};
    return (key >= Qt::Key_0 && key <= Qt::Key_9) || std::find(std::begin(shifted), std::end(shifted), key) != std::end(shifted);
}
}

void QtCommandLine::Layout()
{
    const CommandLineChildren children = Children();
    line_.SetLayout(&text_, 0, 0, children.edit.right - children.edit.left);
}

void QtCommandLine::SetHistory(const std::vector<std::wstring>& history)
{
    history_ = history;
    CommandLineHistoryRefilled(list_);
    Publish();
}

void QtCommandLine::SetText(const std::wstring& text, int selectionStart, int selectionEnd)
{
    Layout();
    line_.SetText(text);
    line_.SetSelection(selectionStart, selectionEnd);
    Publish();
    update();
}

void QtCommandLine::Insert(const std::wstring& text)
{
    Layout();
    const int room = limit_ - (static_cast<int>(line_.Text().size()) - (line_.SelectionEnd() - line_.SelectionStart()));
    line_.Replace(text.substr(0, static_cast<size_t>(std::max(0, room))));
    Edited();
}

void QtCommandLine::Undo()
{
    if (line_.Undo())
        Edited();
}

void QtCommandLine::TakeFocus()
{
    if (!beenFocused_)
    {
        Layout();
        line_.SelectAll();
        beenFocused_ = true;
    }
    setFocus(Qt::OtherFocusReason);
    Publish();
    update();
}

void QtCommandLine::Edited()
{
    const MaskFolds folds = QtPlatformMaskFolds();
    CommandLineHistoryEdited(list_, history_, line_.Text(), folds.foldChar);
    Publish();
    update();
}

void QtCommandLine::FromHistory(int row)
{
    if (row < 0 || row >= static_cast<int>(history_.size()))
        return;
    Layout();
    line_.SetText(history_[static_cast<size_t>(row)]);
    line_.SelectAll();
    Publish();
    update();
}

void QtCommandLine::Drop()
{
    if (Dropped())
        return;
    const MaskFolds folds = QtPlatformMaskFolds();
    int selected = -1;
    if (!line_.Text().empty())
        for (size_t i = 0; i < history_.size() && selected < 0; i++)
        {
            const std::wstring& row = history_[i];
            const std::wstring& typed = line_.Text();
            if (row.size() >= typed.size() &&
                std::equal(typed.begin(), typed.end(), row.begin(),
                           [&](wchar_t a, wchar_t b) { return folds.foldChar(a) == folds.foldChar(b); }))
                selected = static_cast<int>(i);
        }
    list_.selected = selected;
    list_.caret = selected < 0 ? 0 : selected;
    if (selected >= 0)
        FromHistory(selected);
    if (!hasFocus())
        TakeFocus();
    auto* popup = new QtListPopup(
        text_, QtControls().Colors(), history_, selected,
        [this](int chosen) {
            if (destroying_)
                return;
            popup_ = nullptr;
            if (chosen >= 0)
            {
                list_.caret = list_.selected = chosen;
                list_.skipNextEdit = true;
                FromHistory(chosen);
            }
            window()->activateWindow();
            setFocus(Qt::PopupFocusReason);
            Publish();
            update();
        },
        this,
        [this](int row) {
            list_.caret = list_.selected = row;
            list_.skipNextEdit = true;
            FromHistory(row);
        });
    popup->SetScrollBarPainter(QtControls(), scrollWidth_);
    popup->setObjectName("commandHistory");
    popup_ = popup;
    Publish();
    update();
    popup->Open(QRect(mapToGlobal(QPoint(0, 0)), size()), NeededHeight() + 1 + 150);
}

bool QtCommandLine::event(QEvent* event)
{
    if (event->type() == QEvent::ShortcutOverride)
    {
        auto* key = static_cast<QKeyEvent*>(event);
        const Qt::KeyboardModifiers m = key->modifiers();
        const bool ctrl = (m & Qt::ControlModifier) != 0, alt = (m & Qt::AltModifier) != 0;
        if (!MainAccelerator(key->key(), m) && !(ctrl && !alt && DigitKey(key->key())))
        {
            event->accept();
            return true;
        }
        return QWidget::event(event);
    }
    if (event->type() == QEvent::KeyPress)
    {
        keyPressEvent(static_cast<QKeyEvent*>(event));
        return true;
    }
    return QWidget::event(event);
}

void QtCommandLine::keyPressEvent(QKeyEvent* event)
{
    event->accept();
    HandleKey(event);
}

void QtCommandLine::HandleKey(QKeyEvent* event)
{
    const Qt::KeyboardModifiers m = event->modifiers();
    const bool ctrl = (m & Qt::ControlModifier) != 0, alt = (m & Qt::AltModifier) != 0,
               shift = (m & Qt::ShiftModifier) != 0, keypad = (m & Qt::KeypadModifier) != 0;
    const int key = event->key();
    if (!Dropped() && host_.shellShortcut && host_.shellShortcut(event))
        return;
    auto panel = [&] { return host_.panelKey && host_.panelKey(event); };
    if (key == Qt::Key_Shift)
    {
        if (!event->isAutoRepeat())
            panel();
        return;
    }
    if (key == Qt::Key_Control || key == Qt::Key_Alt || key == Qt::Key_Meta || key == Qt::Key_AltGr)
        return;
    if ((key == Qt::Key_Up || key == Qt::Key_Down) && !shift && ctrl != alt)
    {
        if (alt)
            Drop();
        else
        {
            const int row = CommandLineHistoryKey(list_, static_cast<int>(history_.size()), key == Qt::Key_Down);
            if (row >= 0)
                FromHistory(row);
        }
        return;
    }
    if (alt && !ctrl && !shift && key >= Qt::Key_0 && key <= Qt::Key_9)
    {
        panel();
        return;
    }
    if (ctrl && !alt && DigitKey(key))
        return;
    if (key == Qt::Key_Backspace && shift && !ctrl && !alt)
    {
        panel();
        return;
    }
    if (ctrl && !alt && !shift)
    {
        if ((key == Qt::Key_Slash && !keypad) || key == Qt::Key_Backslash)
        {
            panel();
            return;
        }
        if ((key == Qt::Key_Equal || key == Qt::Key_Plus || key == Qt::Key_Minus) && !keypad)
        {
            if (host_.selectUnselect)
                host_.selectUnselect(key != Qt::Key_Minus);
            return;
        }
    }
    switch (key)
    {
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (ctrl && !alt)
        {
            const std::wstring name = host_.focusedName ? host_.focusedName(shift) : std::wstring();
            if (!name.empty())
                Insert(CommandLineInsertedName(NativePathFlavor(), name));
            return;
        }
        if (shift || line_.Text().empty())
        {
            panel();
            return;
        }
        if (host_.run)
            host_.run(line_.Text(), alt);
        return;
    case Qt::Key_Insert:
        if (ctrl != shift && !alt)
            break;
        panel();
        return;
    case Qt::Key_Escape:
        SetText(std::wstring(), 0, 0);
        if (host_.focusPanel)
            host_.focusPanel();
        return;
    case Qt::Key_Tab:
    case Qt::Key_Backtab:
        if (ctrl)
        {
            if (host_.focusPanel)
                host_.focusPanel();
        }
        else if (!alt && host_.changePanel)
            host_.changePanel();
        return;
    case Qt::Key_BracketLeft:
    case Qt::Key_BracketRight:
    case Qt::Key_Space:
        if (ctrl && !alt)
        {
            const int which = key == Qt::Key_BracketLeft ? 0 : key == Qt::Key_BracketRight ? 1 : 2;
            const std::wstring path = host_.panelPath ? host_.panelPath(which, shift) : std::wstring();
            if (!path.empty())
                Insert(path);
            return;
        }
        break;
    case Qt::Key_Down:
        if (ctrl && shift && !alt)
        {
            if (host_.focusPanel)
                host_.focusPanel();
            return;
        }
        [[fallthrough]];
    case Qt::Key_Up:
    case Qt::Key_PageUp:
    case Qt::Key_PageDown:
        panel();
        return;
    default:
        break;
    }
    if (MainAccelerator(key, m))
    {
        if (host_.accelerator)
            host_.accelerator(event);
        return;
    }
    if (EditKey(event))
        Edited();
    else
    {
        Publish();
        update();
    }
}

bool QtCommandLine::EditKey(QKeyEvent* event)
{
    Layout();
    const Qt::KeyboardModifiers m = event->modifiers();
    const bool ctrl = (m & Qt::ControlModifier) != 0, alt = (m & Qt::AltModifier) != 0;
    const std::wstring typed = event->text().toStdWString();
    const bool printable = !typed.empty() && std::all_of(typed.begin(), typed.end(), [](wchar_t c) { return c >= 32 && c != 127; });
    if (alt && ctrl && printable)
    {
        Insert(typed);
        return false;
    }
    if (alt && !(event->key() == Qt::Key_Backspace && !ctrl && !(m & Qt::ShiftModifier)))
        return false;
    const std::wstring before = line_.Text();
    const int start = line_.SelectionStart(), end = line_.SelectionEnd();
    bool changed = false;
    line_.KeyPress(event->key(), m, typed, changed);
    if (changed && static_cast<int>(line_.Text().size()) > limit_)
    {
        const std::wstring after = line_.Text();
        const size_t kept = before.size() - static_cast<size_t>(end - start);
        line_.SetText(before);
        line_.SetSelection(start, end);
        changed = false;
        const int room = limit_ - static_cast<int>(kept);
        if (room > 0 && after.size() > kept && after.compare(0, static_cast<size_t>(start), before, 0, static_cast<size_t>(start)) == 0 &&
            after.compare(after.size() - (before.size() - static_cast<size_t>(end)), std::wstring::npos, before,
                          static_cast<size_t>(end), std::wstring::npos) == 0)
        {
            const std::wstring inserted = after.substr(static_cast<size_t>(start), after.size() - kept);
            line_.Replace(inserted.substr(0, static_cast<size_t>(room)));
            changed = true;
        }
    }
    if (!changed)
    {
        Publish();
        update();
    }
    return changed;
}

void QtCommandLine::inputMethodEvent(QInputMethodEvent* event)
{
    if (!event->commitString().isEmpty())
        Insert(event->commitString().toStdWString());
    event->accept();
}

void QtCommandLine::mousePressEvent(QMouseEvent* event)
{
    event->accept();
    if (event->button() != Qt::LeftButton)
        return;
    const QPoint p = event->position().toPoint();
    const CommandLineRect button = colors_.dark ? DarkComboButtonRect(width(), height(), scrollWidth_)
                                                : ThemedComboButtonRect(width(), height(), scrollWidth_);
    if (p.x() >= button.left && p.x() < button.right && p.y() >= button.top && p.y() < button.bottom)
    {
        Drop();
        return;
    }
    const CommandLineRect edit = Children().edit;
    if (InEdit(p))
    {
        Layout();
        setFocus(Qt::MouseFocusReason);
        line_.Press(p.x() - edit.left);
        Publish();
        update();
        return;
    }
    TakeFocus();
}

bool QtCommandLine::DropText(QDropEvent* event, std::wstring& text) const
{
    if (!drop_ || !InEdit(event->position().toPoint()))
        return false;
    return drop_(event->mimeData(), (event->modifiers() & Qt::AltModifier) != 0, text);
}

void QtCommandLine::dragEnterEvent(QDragEnterEvent* event)
{
    std::wstring text;
    if (drop_ && drop_(event->mimeData(), false, text))
    {
        event->setDropAction(Qt::CopyAction);
        event->accept();
    }
    else
        event->ignore();
}

void QtCommandLine::dragMoveEvent(QDragMoveEvent* event)
{
    std::wstring text;
    if (DropText(event, text))
    {
        event->setDropAction(Qt::CopyAction);
        event->accept();
    }
    else
        event->ignore();
}

void QtCommandLine::dropEvent(QDropEvent* event)
{
    std::wstring text;
    if (!DropText(event, text))
    {
        event->ignore();
        return;
    }
    event->setDropAction(Qt::CopyAction);
    event->accept();
    Layout();
    const int at = line_.CharAt(event->position().toPoint().x() - Children().edit.left);
    line_.SetSelection(at, at);
    Insert(text);
    Publish();
    update();
}

void QtCommandLine::mouseDoubleClickEvent(QMouseEvent* event)
{
    event->accept();
    const QPoint p = event->position().toPoint();
    if (event->button() == Qt::LeftButton && InEdit(p))
    {
        Layout();
        line_.DoubleClick(p.x() - Children().edit.left);
        Publish();
        update();
    }
}

void QtCommandLine::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton)
        line_.Release();
    QWidget::mouseReleaseEvent(event);
}

void QtCommandLine::focusInEvent(QFocusEvent* event)
{
    QWidget::focusInEvent(event);
    if (event->reason() != Qt::PopupFocusReason && host_.focused)
        host_.focused();
    Publish();
    update();
}

void QtCommandLine::focusOutEvent(QFocusEvent* event)
{
    QWidget::focusOutEvent(event);
    Publish();
    update();
}

void QtCommandLine::Publish()
{
    setProperty("text", QString::fromStdWString(line_.Text()));
    setProperty("selection", QVariantList{line_.SelectionStart(), line_.SelectionEnd()});
    setProperty("caret", line_.Caret());
    setProperty("dropped", Dropped());
    QVariantList history;
    for (const std::wstring& row : history_)
        history.push_back(QString::fromStdWString(row));
    setProperty("history", history);
    setProperty("historyRow", list_.selected);
}
}
