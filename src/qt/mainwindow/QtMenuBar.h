// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtMainFrameSpec.h"
#include "QtMenuPopup.h"
#include "common/ui/AccessibleSpec.h"
#include "common/ui/MenuBarSpec.h"
#include "../platform/QtGdiText.h"

#include <QWidget>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <optional>
#include <vector>

class QMouseEvent;
class QPaintEvent;

namespace sally::qt
{
class QtMenuEndingWatch;
class QtMenuBar final : public QWidget, public SalAccessibleProvider
{
public:
    void SetAccessibleNames(const std::wstring& bar, const std::wstring& open)
    {
        accessibleName_ = bar;
        openAction_ = open;
    }
    SalAccessibleNode AccessibleSelf() const override;
    int AccessibleChildCount() const override;
    SalAccessibleNode AccessibleChild(int index) const override;
    static const std::vector<std::uint32_t>& TopLevelLabelIds();

    QtMenuBar(const std::vector<std::wstring>& labels, const QtMenuFontSpec& font, bool keyboardCues,
              const MenuBarPaletteColors& palette, QWidget* parent);
    ~QtMenuBar() override;

    int NeededHeight() const;
    static int NeededHeight(const QtMenuFontSpec& font);
    static std::vector<QRect> ItemRects(const QtMenuFontSpec& font, const std::vector<std::wstring>& labels);
    std::vector<QRect> ItemRects() const;

    void SetPopups(const std::vector<std::vector<QtMenuPopupRow>>& popups, const QtMenuPopupColors& colors,
                   std::shared_ptr<const QtToolBarImages> images, const QImage& arrow, const std::wstring& executeAction);
    void OpenPopup(int index, bool selectFirst = false);
    void SetAltCharactersSkipped(bool skipped) { altCharactersSkipped_ = skipped; }
    void SetDropDownContext(std::function<std::function<void()>(unsigned id, const QPoint& global)> context);
    void OpenDropDown(const std::vector<QtMenuPopupRow>& rows, const QRect& global, const std::wstring& name,
                      std::function<void()> closed = {}, bool threeColumns = false, int select = -1,
                      std::function<void(unsigned id)> chosen = {}, int minWidth = 0, bool constrainToScreen = false);
    void OpenCentered(const std::vector<QtMenuPopupRow>& rows, const QPoint& center, bool threeColumns,
                      std::function<void(unsigned id)> chosen);
    std::vector<QtMenuPopupRow> SubmenuRows(unsigned id);
    void SetCommandEnabled(std::function<bool(unsigned, bool)> enabled) { commandEnabled_ = std::move(enabled); }
    bool CommandEnabled(unsigned id, bool fallback) const { return commandEnabled_ ? commandEnabled_(id, fallback) : fallback; }
    void SetPreparePopups(std::function<void(std::vector<QtMenuPopupRow>&)> prepare) { preparePopups_ = std::move(prepare); }
    void SetPopupSource(std::function<std::optional<std::vector<QtMenuPopupRow>>(int)> source) { popupSource_ = std::move(source); }
    bool Opening() const { return opening_; }
    void WhenOpened(std::function<void()> call);
    void SetChosen(std::function<void(unsigned id)> chosen) { chosen_ = std::move(chosen); }
    QtMenuPopup* OpenedPopup() const { return popup_; }
    void SetMenuLoopListener(std::function<void(bool)> listener) { menuLoopListener_ = std::move(listener); }
    void SetPopupListener(std::function<void(bool)> listener) { popupListener_ = std::move(listener); }

    bool InMenuLoop() const { return loop_; }
    void EnterMenu()
    {
        if (!loop_ && popup_ == nullptr)
            EnterLoop(0);
    }
    void EnterMenuByKey()
    {
        ForceCues(true);
        EnterMenu();
    }
    void OpenPopupByKey(int index)
    {
        ForceCues(true);
        OpenPopup(index, true);
    }
    void ShowCues() { ForceCues(true); }
    void SetForeignWindow() { foreignWindow_ = true; }
    void LeaveMenu() { ExitLoop(); }
    void CommandShortcutUsed() { altPending_ = false; }

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct Item
    {
        std::wstring label;
        int textWidth = 0;
    };
    QtGdiText text_;
    QtMenuFontSpec font_;
    std::vector<Item> items_;
    bool keyboardCues_ = true;
    bool forceCues_ = false;
    bool CuesShown() const { return keyboardCues_ || forceCues_; }
    void ForceCues(bool force);
    MenuBarPaletteColors palette_;
    std::wstring accessibleName_;
    std::wstring openAction_;
    std::vector<std::vector<QtMenuPopupRow>> popups_;
    std::function<bool(unsigned, bool)> commandEnabled_;
    std::function<void(std::vector<QtMenuPopupRow>&)> preparePopups_;
    std::function<std::optional<std::vector<QtMenuPopupRow>>(int)> popupSource_;
    bool opening_ = false, openingEnded_ = false;
    std::vector<std::function<void()>> whenOpened_;
    std::function<void(unsigned)> chosen_;
    QtMenuPopupColors popupColors_;
    std::shared_ptr<const QtToolBarImages> images_;
    QImage arrow_;
    std::wstring executeAction_;
    QtMenuPopup* popup_ = nullptr;
    std::function<void(bool)> popupListener_;
    void EnterLoop(int hot);
    void ExitLoop();
    int MnemonicIndex(int key) const;
    int LabelAt(const QPoint& global) const;

    int hot_ = -1;
    bool loop_ = false;
    bool foreignWindow_ = false;
    QPoint pointer_{-1, -1};
    bool altCharactersSkipped_ = false;
    bool altPending_ = false;
    bool escapeBack_ = false;
    std::pair<quint64, int> handledKey_{0, 0};
    std::pair<quint64, int> passedKey_{0, 0};
    std::function<void(bool)> menuLoopListener_;
    std::unique_ptr<QtMenuEndingWatch> menuEndingWatch_;
};
}
