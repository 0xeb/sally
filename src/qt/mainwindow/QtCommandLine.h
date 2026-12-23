// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

class QDragEnterEvent;
class QDragMoveEvent;
class QDropEvent;
class QMimeData;

#include "QtMainFrameSpec.h"
#include "common/CommandLineEdit.h"
#include "common/ui/AccessibleSpec.h"
#include "common/ui/CommandLineSpec.h"
#include "common/ui/MainFramePalette.h"
#include "../controls/QtEditLine.h"
#include "../platform/QtGdiText.h"

#include <QImage>
#include <QPointer>
#include <QWidget>

#include <functional>
#include <string>
#include <vector>

class QKeyEvent;
class QMouseEvent;
class QPaintEvent;
class QResizeEvent;

namespace sally::qt
{
class QtListPopup;

struct QtCommandLineColors
{
    SalRgb face, shadow, hilight;
    SalRgb window, windowText;
    bool dark = false;

    static QtCommandLineColors For(const MainFramePaletteColors& system, SalRgb window, SalRgb windowText,
                                   bool darkTheme);
};

struct QtCommandLineHost
{
    std::function<void(const std::wstring& line, bool alt)> run;
    std::function<bool(QKeyEvent*)> panelKey;
    std::function<bool(QKeyEvent*)> accelerator;
    std::function<bool(QKeyEvent*)> shellShortcut;
    std::function<void()> focusPanel;
    std::function<void()> changePanel;
    std::function<std::wstring(bool shortName)> focusedName;
    std::function<std::wstring(int panel, bool shortPath)> panelPath;
    std::function<void(bool select)> selectUnselect;
    std::function<void()> focused;
};

class QtCommandLine final : public QWidget, public SalAccessibleProvider
{
public:
    QtCommandLine(const std::wstring& directory, const std::string& comboButtonFile, const QtCommandLineColors& colors,
                  const QtMenuFontSpec& envFont, int scrollWidth, QtCommandLineHost host, QWidget* parent);
    ~QtCommandLine() override;

    int NeededHeight() const;
    void SetDirectory(const std::wstring& directory);
    std::wstring DisplayPrompt() const;
    bool InEdit(const QPoint& p) const;

    void SetHistory(const std::vector<std::wstring>& history);
    void SetLimit(int limit)
    {
        limit_ = limit;
        setProperty("limit", limit);
    }
    std::wstring Text() const { return line_.Text(); }
    bool CanUndo() const { return line_.CanUndo(); }
    void Undo();
    int SelectionStart() const { return line_.SelectionStart(); }
    int SelectionEnd() const { return line_.SelectionEnd(); }
    void SetText(const std::wstring& text, int selectionStart, int selectionEnd);
    void Insert(const std::wstring& text);
    void TakeFocus();
    bool Dropped() const;
    void SetDrop(std::function<bool(const QMimeData* data, bool alt, std::wstring& text)> drop)
    {
        drop_ = std::move(drop);
        setAcceptDrops(true);
    }
    void Key(QKeyEvent* event) { HandleKey(event); }

    SalAccessibleNode AccessibleSelf() const override;
    int AccessibleChildCount() const override;
    SalAccessibleNode AccessibleChild(int index) const override;

protected:
    bool event(QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void inputMethodEvent(QInputMethodEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void focusInEvent(QFocusEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    bool DropText(QDropEvent* event, std::wstring& text) const;
    std::function<bool(const QMimeData*, bool, std::wstring&)> drop_;
    CommandLineChildren Children() const;
    void PaintLight(QImage& image) const;
    void PaintDark(QImage& image) const;
    void PaintPrompt(QImage& image, const CommandLineRect& prompt) const;
    void PaintEdit(QImage& image, const CommandLineRect& edit) const;
    void Layout();
    void HandleKey(QKeyEvent* event);
    bool EditKey(QKeyEvent* event);
    void Edited();
    void FromHistory(int row);
    void Drop();
    void Publish();
    int PromptWidth(const std::wstring& prompt) const;
    void PublishPrompt();

    std::wstring prompt_;
    int promptWidth_ = 0;
    QtCommandLineColors colors_;
    QtGdiText text_;
    int scrollWidth_ = 17;
    QImage comboButton_;
    QtCommandLineHost host_;
    QtEditLine line_;
    bool rightBreak_ = false;
    std::vector<std::wstring> history_;
    CommandLineHistoryList list_;
    QPointer<QtListPopup> popup_;
    int limit_ = 0;
    bool beenFocused_ = false;
    bool destroying_ = false;
};
}
