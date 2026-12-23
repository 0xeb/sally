// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/ui/MainFramePalette.h"
#include "mainwindow/QtMainFrameSpec.h"

#include <QImage>
#include <QMargins>
#include <QRect>
#include <QSize>

#include <cstdint>

namespace sally::qt
{
struct QtThemePart
{
    const wchar_t* cls;
    const wchar_t* part;
    int partId;
    const wchar_t* state;
    int stateId;
};

namespace QtTheme
{
constexpr QtThemePart PushButton(const wchar_t* state, int stateId)
{
    return {L"Button", L"Pushbutton", 1, state, stateId};
}
constexpr const wchar_t* CheckStateName(int stateId)
{
    constexpr const wchar_t* names[] = {L"UncheckedNormal", L"UncheckedHot", L"UncheckedPressed", L"UncheckedDisabled",
                                        L"CheckedNormal",   L"CheckedHot",   L"CheckedPressed",   L"CheckedDisabled",
                                        L"MixedNormal",     L"MixedHot",     L"MixedPressed",     L"MixedDisabled"};
    return stateId >= 1 && stateId <= 12 ? names[stateId - 1] : L"";
}
constexpr QtThemePart RadioButton(int stateId)
{
    return {L"Button", L"RadioButton", 2, CheckStateName(stateId), stateId};
}
constexpr QtThemePart CheckBox(int stateId)
{
    return {L"Button", L"CheckBox", 3, CheckStateName(stateId), stateId};
}
constexpr QtThemePart GroupBox(int stateId)
{
    return {L"Button", L"GroupBox", 4, stateId == 2 ? L"Disabled" : L"Normal", stateId};
}
constexpr QtThemePart EditText(const wchar_t* state, int stateId)
{
    return {L"Edit", L"EditText", 1, state, stateId};
}
constexpr QtThemePart EditBackground()
{
    return {L"Edit", L"", 0, L"", 0};
}
constexpr QtThemePart SpinArrow(bool up, const wchar_t* state, int stateId)
{
    return {L"Spin", up ? L"Up" : L"Down", up ? 1 : 2, state, stateId};
}
constexpr QtThemePart DatePickerButton(const wchar_t* state, int stateId)
{
    return {L"ScrollBar", L"ArrowBtn", 1, state, stateId + 4};
}
constexpr QtThemePart ComboBox(int stateId)
{
    return {L"ComboBox", L"", 0, L"", stateId};
}
constexpr QtThemePart ComboDropDownButton(const wchar_t* state, int stateId)
{
    return {L"ComboBox", L"DropDownButton", 1, state, stateId};
}
constexpr QtThemePart ListViewBackground()
{
    return {L"ListView", L"", 0, L"", 0};
}
constexpr QtThemePart HeaderItem(int stateId)
{
    return {L"Header", L"HeaderItem", 1, stateId == 3 ? L"Pressed" : stateId == 2 ? L"Hot" : L"Normal", stateId};
}
constexpr QtThemePart StatusPart(const wchar_t* part, int partId)
{
    return {L"Status", part, partId, L"", 0};
}
constexpr QtThemePart ScrollBarPart(const wchar_t* part, int partId, int stateId)
{
    return {L"ScrollBar", part, partId, L"", stateId};
}
constexpr QtThemePart TabItem(int partId, int stateId)
{
    constexpr const wchar_t* parts[] = {L"TabItem", L"TabItemLeftEdge", L"TabItemRightEdge", L"TabItemBothEdge",
                                        L"TopTabItem", L"TopTabItemLeftEdge", L"TopTabItemRightEdge", L"TopTabItemBothEdge"};
    constexpr const wchar_t* states[] = {L"Normal", L"Hot", L"Selected", L"Disabled", L"Focused"};
    return {L"Tab", partId >= 1 && partId <= 8 ? parts[partId - 1] : L"", partId,
            stateId >= 1 && stateId <= 5 ? states[stateId - 1] : L"", stateId};
}
constexpr QtThemePart TabPane()
{
    return {L"Tab", L"Pane", 9, L"", 0};
}
}

bool QtDrawThemePart(QImage& image, const QRect& rect, const QtThemePart& part);

QRect QtThemeContentRect(const QRect& rect, const QtThemePart& part);

bool QtThemePartSize(const QtThemePart& part, QSize& size);
bool QtThemeContentMargins(const QtThemePart& part, QMargins& margins);

QtMenuFontSpec QtDialogFont(const std::wstring& face, int points, int weight, bool italic);

enum class QtSystemIcon
{
    Hand,
    Question,
    Exclamation,
    Asterisk,
};
bool QtDrawSystemIcon(QtSystemIcon icon, int size, SalRgb face, QImage& out);
bool QtDrawImageListSystemIcon(QtSystemIcon icon, int size, SalRgb background, QImage& out);
int QtMessageBoxFrameWidth();
bool QtDialogFrameMargins(std::uint32_t style, std::uint32_t exStyle, int& left, int& top, int& right, int& bottom);
void QtApplyFramelessBorder(std::uintptr_t nativeWindow);
bool QtMoveBorderedClientWindow(std::uintptr_t nativeWindow, int physX, int physY);
bool QtBorderedClientOrigin(std::uintptr_t nativeWindow, int& physX, int& physY);

SalRgb QtSystemGrayText();

bool QtThemeTextColor(const QtThemePart& part, SalRgb& color);
}
