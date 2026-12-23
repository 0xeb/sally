// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtMainFrameSpec.h"
#include "QtToolBarImages.h"
#include "common/ui/AccessibleSpec.h"
#include "common/ui/MenuPopupSpec.h"
#include "../platform/QtGdiText.h"

#include <QImage>
#include <QTimer>
#include <QWidget>

#include <functional>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

class QHideEvent;
class QPaintEvent;

namespace sally::qt
{
struct QtMenuPopupColors
{
    MenuPopupPalette theme;
    MenuPopupPalette system;
};

void QtMenuTrace(const QString& line);

void QtSetMenuCommandHandler(std::function<void(unsigned id)> handler);
void QtSetMenuHelpMode(bool on);
void QtPostMenuCommand(unsigned id);

class QtMenuPopup final : public QWidget, public SalAccessibleProvider
{
public:
    QtMenuPopup(const std::wstring& opener, const std::vector<QtMenuPopupRow>& rows, const QtMenuFontSpec& font,
                bool hideAccel, const QtMenuPopupColors& colors, std::shared_ptr<const QtToolBarImages> images,
                const QImage& arrow, const std::wstring& openAction, const std::wstring& executeAction, QWidget* parent);

    static QImage ArrowGlyph(const QtMenuFontSpec& menuFont, const std::string& file);
    static bool SwallowedPress(const QMouseEvent* event);
    void SetThreeColumns();
    void SetMinWidth(int width);
    void LimitHeight(int height);
    void CloseFor(const char* reason);

    void SetExclude(const QRect& global) { exclude_ = global; }

    ~QtMenuPopup() override;

    QSize WindowSize() const { return QSize(width_ + 2 * MenuPopupFrame, visibleHeight_ + 2 * MenuPopupFrame); }

    QtMenuPopup* Submenu() const { return submenu_; }
    void SelectFirst();
    void Select(int row);
    void SetSwitchLabel(std::function<void(int)> switchLabel) { switchLabel_ = std::move(switchLabel); }
    void SetChosen(std::function<void(unsigned id)> chosen) { chosen_ = std::move(chosen); }
    using ContextFor = std::function<std::function<void()>(unsigned id, const QPoint& global)>;
    void SetContext(ContextFor context) { context_ = std::move(context); }
    QtMenuPopup* ParentPopup() const { return parentPopup_; }
    int SelectedRow() const { return selected_; }

    SalAccessibleNode AccessibleSelf() const override;
    int AccessibleChildCount() const override;
    SalAccessibleNode AccessibleChild(int index) const override;
    bool AccessibleDoDefaultAction(int index) override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void ReplayPress(const QMouseEvent& press);
    struct Row
    {
        QtMenuPopupRow spec;
        std::wstring label;
        std::wstring name;
        std::wstring shortcut;
        bool key = false;
        int labelWidth = 0;
        int nameWidth = 0;
        int shortcutWidth = 0;
        int y = 0;
        int height = 0;
    };
    void Layout();
    void PaintRow(QImage& image, const Row& row, bool selected) const;
    void Hover(const QPoint& global);
    bool InChain(const QPoint& global) const;
    int RowAt(const QPoint& global) const;
    void Click(const QPoint& global, bool press);
    void OpenContext(int row, const QPoint& global);
    void OpenSubmenu(bool selectFirst = false);
    bool Key(int key);
    void Letter(wchar_t key);
    void Emboss(QImage& image, const std::vector<unsigned char>& ink, int size, int x, int y) const;
    void DrawMark(QImage& image, int index, bool grayed, int offset, int rowY) const;
    void DrawShellBitmap(QImage& image, const Row& row) const;
    void ShellDraw(QImage& image, const Row& row, int x, bool selected) const;

    std::wstring opener_;
    std::vector<Row> rows_;
    QtGdiText text_;
    std::unique_ptr<QtGdiText> bold_;
    const QtGdiText& RowText(const Row& row) const { return row.spec.isDefault && bold_ ? *bold_ : text_; }
    bool hideAccel_ = false;
    QtMenuPopupColors colors_;
    std::shared_ptr<const QtToolBarImages> images_;
    QImage arrow_;
    std::wstring openAction_, executeAction_;
    int rowHeight_ = 19;
    int width_ = 0;
    int totalHeight_ = 0;
    int visibleHeight_ = 0, scrollY_ = 0;
    int wheel_ = 0;
    QRect exclude_;
    QtMenuFontSpec font_;
    int selected_ = -1;
    bool selectedByMouse_ = true;
    QPoint lastHover_{-1, -1};
    std::function<void(int)> switchLabel_;
    std::function<void(unsigned)> chosen_;
    ContextFor context_;
    QtMenuPopup* submenu_ = nullptr;
    int submenuRow_ = -1;
    QtMenuPopup* parentPopup_ = nullptr;
    QTimer submenuTimer_;
    bool threeColumns_ = false;
    int minWidth_ = 0;
    int widestKey_ = 0;
    std::tuple<quint64, int, QPoint> lastClick_{};
};
}
