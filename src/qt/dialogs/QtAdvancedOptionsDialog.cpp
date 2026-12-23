// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtAdvancedOptionsDialog.h"
#include "../platform/QtDpiImage.h"
#include "QtDialogControls.h"
#include "common/SalTimeConvert.h"
#include "common/text/PluralExpander.h"
#include "common/ui/CommandLineSpec.h"
#include "common/ui/DialogPalette.h"
#include "common/ui/DrawTextEllipsis.h"
#include "common/ui/FilterDarkSkin.h"
#include "common/ui/GdiRaster.h"

#include <QPainter>

#include <utility>
#include "lang/lang.rh"
#include "texts.rh2"

namespace sally::qt
{
namespace
{
constexpr std::uint32_t WsVisible = 0x10000000, WsChild = 0x40000000;
constexpr int UpDownWidth = 16;  // UPDOWN_SetBuddy's DEFAULT_WIDTH
// the section lines (IDC_STATIC_2, _4, _6, _8: statics.rh2's IDC_STATIC_1 + 1, + 3, + 5, + 7)
constexpr std::uint32_t SectionLines[] = {1150 + 1, 1150 + 3, 1150 + 5, 1150 + 7};
constexpr int UpDownOverlap = 2; // DEFAULT_BUDDYBORDER: over the buddy's border

struct Attribute
{
    std::uint32_t id;
    DWORD attribute;
};
constexpr Attribute Attributes[] = {
    {IDC_FFA_ATTRARCHIVE, FILE_ATTRIBUTE_ARCHIVE},       {IDC_FFA_ATTRREADONLY, FILE_ATTRIBUTE_READONLY},
    {IDC_FFA_ATTRHIDDEN, FILE_ATTRIBUTE_HIDDEN},         {IDC_FFA_ATTRSYSTEM, FILE_ATTRIBUTE_SYSTEM},
    {IDC_FFA_ATTRCOMPRESSED, FILE_ATTRIBUTE_COMPRESSED}, {IDC_FFA_ATTRENCRYPTED, FILE_ATTRIBUTE_ENCRYPTED},
    {IDC_FFA_ATTRDIRECTORY, FILE_ATTRIBUTE_DIRECTORY}};

// the dark skin's GDI: FillRect, Rectangle with a null brush (its right and bottom edges left
// out), MoveToEx/LineTo, Polygon, DrawText (DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX |
// DT_END_ELLIPSIS, clipped to its rectangle)
void Put(QImage& image, int x, int y, SalRgb c)
{
    if (LogicalImageRect(image).contains(x, y))
        SetLogicalPixel(image, x, y, qRgb(c.R, c.G, c.B));
}
void FillDark(QImage& image, const FilterDarkRect& r, SalRgb c)
{
    for (int y = r.top; y < r.bottom; y++)
        for (int x = r.left; x < r.right; x++)
            Put(image, x, y, c);
}
void OutlineDark(QImage& image, const FilterDarkRect& r, SalRgb c)
{
    for (int x = r.left; x < r.right; x++)
    {
        Put(image, x, r.top, c);
        Put(image, x, r.bottom - 1, c);
    }
    for (int y = r.top; y < r.bottom; y++)
    {
        Put(image, r.left, y, c);
        Put(image, r.right - 1, y, c);
    }
}
void LineDark(QImage& image, FilterDarkPoint a, FilterDarkPoint b, SalRgb c)
{
    GdiLinePixels({a.x, a.y}, {b.x, b.y}, [&](int x, int y) { Put(image, x, y, c); });
}
void ArrowDark(QImage& image, const FilterDarkPoint p[3], SalRgb c)
{
    GdiPolygonPixels({{p[0].x, p[0].y}, {p[1].x, p[1].y}, {p[2].x, p[2].y}}, [&](int x, int y) { Put(image, x, y, c); });
}
void TextDark(QImage& image, const QtGdiText& font, const std::wstring& text, const FilterDarkRect& r, SalRgb c)
{
    if (r.right <= r.left || r.bottom <= r.top || text.empty())
        return;
    std::wstring escaped; // DT_NOPREFIX: every '&' a character
    for (wchar_t ch : text)
    {
        if (ch == L'&')
            escaped += L'&';
        escaped += ch;
    }
    const std::wstring shown = DrawTextEndEllipsis(escaped, r.right - r.left, [&font](const std::wstring& s) { return font.PlainWidth(s); });
    std::wstring plain;
    for (size_t i = 0; i < shown.size(); i++)
    {
        if (shown[i] == L'&' && i + 1 < shown.size())
            i++;
        plain += shown[i];
    }
    const QRect area(r.left, r.top, r.right - r.left, r.bottom - r.top);
    const QRect clip = area.intersected(LogicalImageRect(image));
    if (clip.isEmpty())
        return;
    QImage cell = CopyLogicalRect(image, clip);
    const int y = r.top + (r.bottom - r.top) / 2 - font.Metrics().height / 2; // DT_VCENTER
    font.DrawPlain(cell, r.left - clip.left(), y - clip.top(), plain, QColor(c.R, c.G, c.B));
    QPainter(&image).drawImage(clip.topLeft(), cell);
}
FilterDarkRect DarkRectOf(const QRect& r)
{
    return {r.left(), r.top(), r.left() + r.width(), r.top() + r.height()};
}

unsigned __int64 Number(const std::wstring& text)
{
    return StrToUInt64W(text.c_str(), static_cast<int>(text.size()), nullptr); // _wcstoui64 of the edit's text
}
}

const SalLangDialog* QtAdvancedOptionsDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_FINDADVANCED);
}

QtAdvancedOptionsDialog::QtAdvancedOptionsDialog(const CLanguageCatalog& catalog, const SalFilterCriteria& criteria,
                                                 bool enableDirectory,
                                                 std::function<void(const std::wstring&, const std::wstring&)> showError,
                                                 std::function<std::wstring(const SYSTEMTIME&)> date,
                                                 std::function<std::wstring(const SYSTEMTIME&)> time, const QtControlPainter& painter,
                                                 QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner), catalog_(catalog), data_(criteria), enableDirectory_(enableDirectory),
      showError_(std::move(showError))
{
    for (std::uint32_t id : {IDC_FFA_FROM_DATE, IDC_FFA_TO_DATE})
        if (auto* picker = dynamic_cast<QtDialogDateTime*>(Control(id)))
            picker->SetFormat(date);
    for (std::uint32_t id : {IDC_FFA_FROM_TIME, IDC_FFA_TO_TIME})
        if (auto* picker = dynamic_cast<QtDialogDateTime*>(Control(id)))
            picker->SetFormat(time);
    // WM_INITDIALOG: an up-down at each number's right (UDS_ALIGNRIGHT: the edit narrowed by its
    // width, the up-down over the edit's border; 0 - 10000, the span from 1), right after it
    const struct
    {
        std::uint32_t edit, upDown;
        int minimum;
    } numbers[] = {{IDC_FFA_SIZEMIN_VALUE, IDC_FFA_SIZEMIN_UPDOWN, 0},
                   {IDC_FFA_SIZEMAX_VALUE, IDC_FFA_SIZEMAX_UPDOWN, 0},
                   {IDC_FFA_TIMEDURING_VALUE, IDC_FFA_TIMEDURING_UPDOWN, 1}};
    for (const auto& n : numbers)
    {
        QtDialogControl* edit = Control(n.edit);
        if (edit == nullptr)
            continue;
        QRect buddy = edit->Rect();
        buddy.setRight(buddy.right() - UpDownWidth);
        SetControlRect(n.edit, buddy);
        SalLangControl row;
        row.Name = "upDown";
        row.Id = n.upDown;
        row.Class = L"msctls_updown32";
        const QRect at(buddy.right() + 1 - UpDownOverlap, buddy.top(), UpDownWidth, buddy.height());
        const std::uint32_t buddyId = n.edit;
        const int minimum = n.minimum;
        InsertControl(n.edit, row, WsChild | WsVisible, at, [this, buddyId, minimum](const DialogControlLayout& item) {
            return std::make_unique<QtDialogUpDown>(*this, item, buddyId, minimum, 10000);
        });
    }
    // the units: the sizes' (bytes in the number's form, then KB ... EB), the span's
    for (std::uint32_t edit : {IDC_FFA_SIZEMIN_VALUE, IDC_FFA_SIZEMAX_VALUE, IDC_FFA_TIMEDURING_VALUE})
        if (QtDialogControl* e = Control(edit))
            e->SetText(L"1");
    if (!enableDirectory_)
        if (QtDialogControl* directory = Control(IDC_FFA_ATTRDIRECTORY))
            directory->SetEnabled(false);
    if (Painter().Colors().dark)
        ApplyDarkSkin();
    TransferToControls();
}

void QtAdvancedOptionsDialog::ApplyDarkSkin()
{
    // ApplyFilterDarkSkin: the section lines hidden (the dialog draws them), the others without
    // their borders and edges, painted by the skin (filter.cpp's PaintFilterDark*)
    for (std::uint32_t id : SectionLines)
        if (QtDialogControl* line = Control(id))
            line->SetVisible(false);
    const QtGdiText* font = &Text();
    const int scroll = ScrollWidth();
    auto ink = [](const QtDialogControl* c) { return c->Enabled() ? DarkInputText : DialogDarkDisabledText; };
    for (std::uint32_t id : {IDC_FFA_SIZEMIN_VALUE, IDC_FFA_SIZEMAX_VALUE, IDC_FFA_TIMEDURING_VALUE})
        if (QtDialogControl* edit = Control(id))
        {
            // the edit paints itself, its frame outlined over it (PaintFilterDarkEditFrame)
            edit->SetStyle(edit->Style() & ~0x00800000u); // WS_BORDER off
            edit->SetSkin([edit](QImage& client, bool focused) {
                edit->Paint(client, focused);
                OutlineDark(client, DarkRectOf(edit->Rect()), FilterDarkFrame);
            });
        }
    for (std::uint32_t id : {IDC_FFA_SIZEMIN_UPDOWN, IDC_FFA_SIZEMAX_UPDOWN, IDC_FFA_TIMEDURING_UPDOWN})
        if (QtDialogControl* upDown = Control(id))
            upDown->SetSkin([upDown, ink](QImage& client, bool) {
                // PaintFilterDarkUpDown
                const FilterDarkRect r = DarkRectOf(upDown->Rect());
                FillDark(client, r, FilterDarkButton);
                const int mid = (r.top + r.bottom) / 2;
                LineDark(client, {r.left, mid}, {r.right, mid}, FilterDarkLine);
                FilterDarkPoint arrow[3];
                FilterDarkUpArrow({r.left, r.top, r.right, mid}, arrow);
                ArrowDark(client, arrow, ink(upDown));
                FilterDarkDownArrow({r.left, mid, r.right, r.bottom}, arrow);
                ArrowDark(client, arrow, ink(upDown));
                OutlineDark(client, r, FilterDarkFrame);
            });
    for (std::uint32_t id : {IDC_FFA_SIZEMIN_UNITS, IDC_FFA_SIZEMAX_UNITS, IDC_FFA_TIMEDURING_UNITS})
        if (QtDialogControl* combo = Control(id))
            combo->SetSkin([combo, ink, font, scroll](QImage& client, bool) {
                // PaintFilterDarkCombo: the selected unit, the button with its line and arrow
                const FilterDarkRect r = DarkRectOf(combo->Rect());
                FillDark(client, r, DarkInputBackground);
                const FilterDarkRect button = FilterDarkButtonRect(r, scroll);
                TextDark(client, *font, combo->Text(), FilterDarkTextRect(r, button), ink(combo));
                if (button.right > button.left && button.bottom > button.top)
                {
                    FillDark(client, button, FilterDarkButton);
                    LineDark(client, {button.left, button.top}, {button.left, button.bottom}, FilterDarkLine);
                    FilterDarkPoint arrow[3];
                    FilterDarkDownArrow(button, arrow);
                    ArrowDark(client, arrow, ink(combo));
                }
                OutlineDark(client, r, FilterDarkFrame);
            });
    for (std::uint32_t id : {IDC_FFA_FROM_DATE, IDC_FFA_FROM_TIME, IDC_FFA_TO_DATE, IDC_FFA_TO_TIME})
        if (auto* picker = dynamic_cast<QtDialogDateTime*>(Control(id)))
            picker->SetSkin([this, picker, ink, font, scroll](QImage& client, bool) {
                // PaintFilterDarkDateTime: the box and its check mark, the value, the button (the
                // time's split for its arrows)
                const FilterDarkRect r = DarkRectOf(picker->Rect());
                FillDark(client, r, DarkInputBackground);
                const FilterDarkRect button = FilterDarkButtonRect(r, scroll);
                FilterDarkRect text = FilterDarkTextRect(r, button);
                SYSTEMTIME st{};
                const bool hasValue = picker->Value(st);
                if (picker->ShowNone())
                {
                    const FilterDarkRect check = FilterDarkCheckRect(r);
                    FillDark(client, check, DarkInputBackground);
                    OutlineDark(client, check, FilterDarkFrame);
                    if (hasValue)
                    {
                        FilterDarkPoint mark[3];
                        FilterDarkCheckMark(check, mark);
                        LineDark(client, mark[0], mark[1], ink(picker));
                        LineDark(client, mark[1], mark[2], ink(picker));
                    }
                    text.left = check.right + 4;
                }
                if (hasValue)
                    TextDark(client, *font, picker->Text(), text, ink(picker));
                if (button.right > button.left && button.bottom > button.top)
                {
                    FillDark(client, button, FilterDarkButton);
                    LineDark(client, {button.left, button.top}, {button.left, button.bottom}, FilterDarkLine);
                    const int mid = (button.top + button.bottom) / 2;
                    if (picker->TimeFormat())
                        LineDark(client, {button.left, mid}, {button.right, mid}, FilterDarkLine);
                    FilterDarkPoint arrow[3];
                    if (picker->TimeFormat())
                    {
                        FilterDarkUpArrow({button.left, button.top, button.right, mid}, arrow);
                        ArrowDark(client, arrow, ink(picker));
                        FilterDarkDownArrow({button.left, mid, button.right, button.bottom}, arrow);
                        ArrowDark(client, arrow, ink(picker));
                    }
                    else
                    {
                        FilterDarkDownArrow(button, arrow);
                        ArrowDark(client, arrow, ink(picker));
                    }
                }
                OutlineDark(client, r, FilterDarkFrame);
                // the control's own children paint over the skin: DTS_SHOWNONE's check box (a
                // BS_AUTOCHECKBOX at (2, 2), 13 x 13: the dialog's background, the style's glyph 2
                // pixels in, clipped to the button) and the time's up-down (at the client's right less
                // 14, 15 wide, as high as the client: the style's arrows in its halves, as the light
                // picker's; never disabled with the control; the mode's ApplyEditLikeTheme outlining
                // the window after)
                const QtControlPainter& painter = Painter();
                if (picker->ShowNone())
                {
                    const QRect box(picker->Rect().left() + 2, picker->Rect().top() + 2, 13, 13);
                    FillDark(client, DarkRectOf(box), DialogDarkBackground);
                    QtCheckLook look;
                    look.checked = hasValue;
                    QImage cell = CopyLogicalRect(client, box);
                    painter.CheckGlyph(cell, QRect(2, 0, 13, 13), look);
                    QPainter(&client).drawImage(box.topLeft(), cell);
                }
                if (picker->TimeFormat())
                {
                    const QRect window(picker->Rect().right() + 1 - 14, picker->Rect().top(), 15, picker->Rect().height());
                    const QRect shown = window.intersected(picker->Rect());
                    QImage cell = CopyLogicalRect(client, shown);
                    const QRect local = window.translated(-shown.topLeft());
                    const int half = local.height() / 2;
                    painter.StyledUpDownArrow(cell, QRect(local.left(), local.top(), local.width(), half), true, QtButtonLook::Normal);
                    painter.StyledUpDownArrow(cell, QRect(local.left(), local.top() + half, local.width(), local.height() - half), false,
                                              QtButtonLook::Normal);
                    QPainter(&client).drawImage(shown.topLeft(), cell);
                    // PaintDarkControlFrame: the window's outline, the picker's edge clipping it
                    const FilterDarkRect frame = DarkRectOf(window);
                    for (int x = frame.left; x < (std::min)(frame.right, r.right); x++)
                    {
                        Put(client, x, frame.top, FilterDarkFrame);
                        Put(client, x, frame.bottom - 1, FilterDarkFrame);
                    }
                    for (int y = frame.top; y < frame.bottom; y++)
                    {
                        Put(client, frame.left, y, FilterDarkFrame);
                        if (frame.right <= r.right)
                            Put(client, frame.right - 1, y, FilterDarkFrame);
                    }
                }
            });
}

void QtAdvancedOptionsDialog::PaintBackground(QImage& client) const
{
    QtDialogHost::PaintBackground(client);
    if (!Painter().Colors().dark)
        return;
    // PaintFilterCriteriaDialogSectionLines: a line across each section line's rectangle, in its middle
    for (std::uint32_t id : SectionLines)
        if (const QtDialogControl* line = Control(id))
        {
            const FilterDarkRect r = DarkRectOf(line->Rect());
            const int y = FilterDarkLineY(r);
            LineDark(client, {r.left, y}, {r.right, y}, FilterDarkSectionLine);
        }
}

std::wstring QtAdvancedOptionsDialog::String(std::uint32_t id) const
{
    std::wstring s;
    catalog_.FindString(id, s);
    return s;
}

void QtAdvancedOptionsDialog::FillUnits(std::uint32_t editId, std::uint32_t comboId, bool sizes)
{
    // FillUnits (EN_UPDATE): each unit's name in the number's singular or plural, the selection kept
    auto* combo = dynamic_cast<QtDialogListCombo*>(Control(comboId));
    const QtDialogControl* edit = Control(editId);
    if (combo == nullptr || edit == nullptr)
        return;
    std::wstring digits = edit->Text().substr(0, 21);
    CQuadWord value;
    value.SetUI64(Number(digits));
    const std::uint32_t sizeUnits[] = {IDS_FFA_BYTES};
    const std::uint32_t timeUnits[] = {IDS_FFA_SECONDS, IDS_FFA_MINUTES, IDS_FFA_HOURS, IDS_FFA_DAYS,
                                       IDS_FFA_WEEKS,   IDS_FFA_MONTHS,  IDS_FFA_YEARS};
    std::vector<std::wstring> rows;
    if (sizes)
    {
        for (std::uint32_t id : sizeUnits)
            rows.push_back(ExpandPluralStringOwnedW(String(id).c_str(), 1, &value));
        for (std::uint32_t id : {IDS_SIZE_KB, IDS_SIZE_MB, IDS_SIZE_GB, IDS_SIZE_TB, IDS_SIZE_PB, IDS_SIZE_EB})
            rows.push_back(String(id));
    }
    else
        for (std::uint32_t id : timeUnits)
            rows.push_back(ExpandPluralStringOwnedW(String(id).c_str(), 1, &value));
    const int selected = combo->Selected();
    combo->SetItems(std::move(rows));
    combo->SetSelected(selected);
}

void QtAdvancedOptionsDialog::TransferToControls()
{
    // Transfer, ttDataToWindow
    for (const Attribute& a : Attributes) // AttributeCheckBox: indeterminate unless asked for
        if (auto* box = dynamic_cast<QtDialogCheck*>(Control(a.id)))
            box->SetCheckState((data_.AttributesMask & a.attribute) == 0 ? 2 : (data_.AttributesValue & a.attribute) != 0 ? 1 : 0);
    auto check = [this](std::uint32_t id, bool on) {
        if (auto* box = dynamic_cast<QtDialogCheck*>(Control(id)))
            box->SetChecked(on);
    };
    auto number = [this](std::uint32_t id, const CQuadWord& value) { // EM_LIMITTEXT 21
        if (QtDialogControl* edit = Control(id))
            edit->SetText(std::to_wstring(value.Value));
    };
    auto units = [this](std::uint32_t id, int index) {
        if (auto* list = dynamic_cast<QtDialogListCombo*>(Control(id)))
            list->SetSelected(index);
    };
    check(IDC_FFA_SIZEMIN, data_.UseMinSize != 0);
    number(IDC_FFA_SIZEMIN_VALUE, data_.MinSize);
    FillUnits(IDC_FFA_SIZEMIN_VALUE, IDC_FFA_SIZEMIN_UNITS, true);
    units(IDC_FFA_SIZEMIN_UNITS, data_.MinSizeUnits);
    check(IDC_FFA_SIZEMAX, data_.UseMaxSize != 0);
    number(IDC_FFA_SIZEMAX_VALUE, data_.MaxSize);
    FillUnits(IDC_FFA_SIZEMAX_VALUE, IDC_FFA_SIZEMAX_UNITS, true);
    units(IDC_FFA_SIZEMAX_UNITS, data_.MaxSizeUnits);
    if (auto* radio = dynamic_cast<QtDialogCheck*>(Control(data_.TimeMode == fctmDuring  ? IDC_FFA_TIMEDURING
                                                           : data_.TimeMode == fctmFromTo ? IDC_FFA_TIMEFROMTO
                                                                                          : IDC_FFA_TIMEIGNORE)))
        CheckRadio(radio);
    number(IDC_FFA_TIMEDURING_VALUE, data_.DuringTime);
    FillUnits(IDC_FFA_TIMEDURING_VALUE, IDC_FFA_TIMEDURING_UNITS, false);
    units(IDC_FFA_TIMEDURING_UNITS, data_.DuringTimeUnits);
    // the pickers: From's and To's date and time, each used or "none"
    auto picker = [this](std::uint32_t id, unsigned __int64 local, int use) {
        SYSTEMTIME st{};
        SalFileTimeToSystemTime(reinterpret_cast<const FILETIME*>(&local), &st);
        if (auto* p = dynamic_cast<QtDialogDateTime*>(Control(id)))
            p->SetValue(st, use != 0);
    };
    picker(IDC_FFA_FROM_DATE, data_.From, data_.UseFromDate);
    picker(IDC_FFA_FROM_TIME, data_.From, data_.UseFromTime);
    picker(IDC_FFA_TO_DATE, data_.To, data_.UseToDate);
    picker(IDC_FFA_TO_TIME, data_.To, data_.UseToTime);
    EnableControls();
}

void QtAdvancedOptionsDialog::ReadControls(SalFilterCriteria& data) const
{
    // Transfer, ttDataFromWindow
    for (const Attribute& a : Attributes)
        if (const auto* box = dynamic_cast<const QtDialogCheck*>(Control(a.id)))
        {
            const int state = box->CheckState();
            if (state == 2)
            {
                data.AttributesMask &= ~a.attribute;
                data.AttributesValue &= ~a.attribute;
            }
            else
            {
                data.AttributesMask |= a.attribute;
                if (state == 1)
                    data.AttributesValue |= a.attribute;
                else
                    data.AttributesValue &= ~a.attribute;
            }
        }
    auto checked = [this](std::uint32_t id) {
        const auto* box = dynamic_cast<const QtDialogCheck*>(Control(id));
        return box != nullptr && box->Checked();
    };
    auto number = [this](std::uint32_t id, CQuadWord& value) {
        if (const QtDialogControl* edit = Control(id))
            value.SetUI64(Number(edit->Text().substr(0, 21)));
    };
    auto units = [this](std::uint32_t id) {
        const auto* list = dynamic_cast<const QtDialogListCombo*>(Control(id));
        return list != nullptr ? list->Selected() : 0;
    };
    data.UseMinSize = checked(IDC_FFA_SIZEMIN);
    number(IDC_FFA_SIZEMIN_VALUE, data.MinSize);
    data.MinSizeUnits = static_cast<CFilterCriteriaSizeUnitsEnum>(units(IDC_FFA_SIZEMIN_UNITS));
    data.UseMaxSize = checked(IDC_FFA_SIZEMAX);
    number(IDC_FFA_SIZEMAX_VALUE, data.MaxSize);
    data.MaxSizeUnits = static_cast<CFilterCriteriaSizeUnitsEnum>(units(IDC_FFA_SIZEMAX_UNITS));
    data.TimeMode = checked(IDC_FFA_TIMEDURING) ? fctmDuring : checked(IDC_FFA_TIMEFROMTO) ? fctmFromTo : fctmIgnore;
    number(IDC_FFA_TIMEDURING_VALUE, data.DuringTime);
    data.DuringTimeUnits = static_cast<CFilterCriteriaTimeUnitsEnum>(units(IDC_FFA_TIMEDURING_UNITS));
    // a date and its time put together (the time's when used, else midnight); 0 when that fails
    auto moment = [this](std::uint32_t dateId, std::uint32_t timeId, int& useDate, int& useTime, unsigned __int64& out) {
        SYSTEMTIME st{}, st2{};
        const auto* date = dynamic_cast<const QtDialogDateTime*>(Control(dateId));
        const auto* time = dynamic_cast<const QtDialogDateTime*>(Control(timeId));
        useDate = date != nullptr && date->Value(st);
        useTime = time != nullptr && time->Value(st2);
        if (date != nullptr && !useDate)
            date->Value(st);
        st.wHour = useTime ? st2.wHour : 0;
        st.wMinute = useTime ? st2.wMinute : 0;
        st.wSecond = useTime ? st2.wSecond : 0;
        st.wMilliseconds = 0;
        if (!SalSystemTimeToFileTime(&st, reinterpret_cast<FILETIME*>(&out)))
            out = 0; // the validation's error
    };
    moment(IDC_FFA_FROM_DATE, IDC_FFA_FROM_TIME, data.UseFromDate, data.UseFromTime, data.From);
    moment(IDC_FFA_TO_DATE, IDC_FFA_TO_TIME, data.UseToDate, data.UseToTime, data.To);
}

void QtAdvancedOptionsDialog::EnableControls()
{
    // EnableControls: the sizes' numbers, up-downs and units by their boxes; a size asked for makes
    // Directory indeterminate and disabled; the span's by its radio button
    auto checked = [this](std::uint32_t id) {
        const auto* box = dynamic_cast<const QtDialogCheck*>(Control(id));
        return box != nullptr && box->Checked();
    };
    auto enable = [this](std::uint32_t id, bool on) {
        if (QtDialogControl* c = Control(id))
            c->SetEnabled(on);
    };
    const bool minimum = checked(IDC_FFA_SIZEMIN), maximum = checked(IDC_FFA_SIZEMAX);
    for (std::uint32_t id : {IDC_FFA_SIZEMIN_VALUE, IDC_FFA_SIZEMIN_UPDOWN, IDC_FFA_SIZEMIN_UNITS})
        enable(id, minimum);
    for (std::uint32_t id : {IDC_FFA_SIZEMAX_VALUE, IDC_FFA_SIZEMAX_UPDOWN, IDC_FFA_SIZEMAX_UNITS})
        enable(id, maximum);
    if (minimum || maximum)
        if (auto* directory = dynamic_cast<QtDialogCheck*>(Control(IDC_FFA_ATTRDIRECTORY)))
            directory->SetCheckState(2);
    enable(IDC_FFA_ATTRDIRECTORY, enableDirectory_ && !minimum && !maximum);
    const bool during = checked(IDC_FFA_TIMEDURING);
    for (std::uint32_t id : {IDC_FFA_TIMEDURING_VALUE, IDC_FFA_TIMEDURING_UPDOWN, IDC_FFA_TIMEDURING_UNITS})
        enable(id, during);
    // from - to: the dates by the radio button; a time only while its date is used (else "none")
    const bool fromTo = checked(IDC_FFA_TIMEFROMTO);
    for (const auto& [dateId, timeId] : {std::pair<std::uint32_t, std::uint32_t>{IDC_FFA_FROM_DATE, IDC_FFA_FROM_TIME},
                                          std::pair<std::uint32_t, std::uint32_t>{IDC_FFA_TO_DATE, IDC_FFA_TO_TIME}})
    {
        enable(dateId, fromTo);
        SYSTEMTIME st{};
        const auto* date = dynamic_cast<const QtDialogDateTime*>(Control(dateId));
        const bool used = fromTo && date != nullptr && date->Value(st);
        auto* time = dynamic_cast<QtDialogDateTime*>(Control(timeId));
        if (fromTo && !used && time != nullptr)
        {
            time->Value(st);
            time->SetValue(st, false);
        }
        enable(timeId, used);
    }
    // a control the change disabled while it had the focus: the focus to the first size's box
    const int focus = FocusIndex();
    if (focus >= 0 && focus < static_cast<int>(Layout().controls.size()) && Layout().controls[focus].control != nullptr)
        if (const QtDialogControl* focused = Control(Layout().controls[focus].control->Id); focused != nullptr && !focused->Enabled())
            SetFocusToId(IDC_FFA_SIZEMIN);
}

void QtAdvancedOptionsDialog::Clicked(std::uint32_t)
{
    EnableControls(); // BN_CLICKED
}

void QtAdvancedOptionsDialog::EditUpdated(std::uint32_t id)
{
    if (id == IDC_FFA_SIZEMIN_VALUE)
        FillUnits(IDC_FFA_SIZEMIN_VALUE, IDC_FFA_SIZEMIN_UNITS, true);
    if (id == IDC_FFA_SIZEMAX_VALUE)
        FillUnits(IDC_FFA_SIZEMAX_VALUE, IDC_FFA_SIZEMAX_UNITS, true);
    if (id == IDC_FFA_TIMEDURING_VALUE)
        FillUnits(IDC_FFA_TIMEDURING_VALUE, IDC_FFA_TIMEDURING_UNITS, false);
}

void QtAdvancedOptionsDialog::Command(std::uint32_t id)
{
    if (id == IDC_FFA_DEFAULTVALS) // Reset: the defaults, everything shown again
    {
        data_.Reset();
        TransferToControls();
        Repaint();
        return;
    }
    QtDialogHost::Command(id);
}

bool QtAdvancedOptionsDialog::Validate()
{
    // Validate on a copy: a size beyond 16 EB in its unit, a maximum below the minimum, a span of
    // less than one or beyond its limit - the error, then the number
    SalFilterCriteria data = data_;
    ReadControls(data);
    auto fail = [this](std::uint32_t textId, std::uint32_t focusId) {
        if (showError_)
            showError_(String(IDS_ERRORTITLE), String(textId));
        SetFocusToId(focusId);
        return false;
    };
    CQuadWord limit;
    if (data.UseMinSize)
    {
        MaxSizeForUnits(&limit, data.MinSizeUnits);
        if (data.MinSize > limit)
            return fail(IDS_SIZE_LIMIT_16EB, IDC_FFA_SIZEMIN_VALUE);
    }
    if (data.UseMaxSize)
    {
        MaxSizeForUnits(&limit, data.MaxSizeUnits);
        if (data.MaxSize > limit)
            return fail(IDS_SIZE_LIMIT_16EB, IDC_FFA_SIZEMAX_VALUE);
    }
    if (data.UseMinSize && data.UseMaxSize)
    {
        CQuadWord minimum, maximum;
        SizeToBytes(&minimum, &data.MinSize, data.MinSizeUnits);
        SizeToBytes(&maximum, &data.MaxSize, data.MaxSizeUnits);
        if (maximum < minimum)
            return fail(IDS_SIZE_MAX_MIN, IDC_FFA_SIZEMAX_VALUE);
    }
    if (data.TimeMode == fctmDuring)
    {
        if (data.DuringTime.Value < 1)
            return fail(IDS_TIME_MIN, IDC_FFA_TIMEDURING_VALUE);
        unsigned __int64 most = 0;
        MaxTimeForUnits(&most, data.DuringTimeUnits);
        if (data.DuringTime.Value > most)
            return fail(IDS_TIME_MAX, IDC_FFA_TIMEDURING_VALUE);
        data.PrepareForTest(); // the span back reaches an existing date
        if (!data.PreparedMinTime())
            return fail(IDS_INVALIDDATE, IDC_FFA_TIMEDURING_VALUE);
    }
    if (data.TimeMode == fctmFromTo)
    {
        if (!data.UseFromDate && !data.UseToDate)
            return fail(IDS_SPECIFY_DATE, IDC_FFA_FROM_DATE);
        if (data.UseFromTime && data.From == 0)
            return fail(IDS_INVALIDDATE, IDC_FFA_FROM_DATE);
        if (data.UseToTime && data.To == 0)
            return fail(IDS_INVALIDDATE, IDC_FFA_TO_DATE);
        if (data.UseFromDate && data.UseToDate)
        {
            data.PrepareForTest();
            if (data.PreparedMinTimeValue() > data.PreparedMaxTimeValue())
                return fail(IDS_TIME_MAX_MIN, IDC_FFA_TO_DATE);
        }
    }
    return true;
}

void QtAdvancedOptionsDialog::TransferFromControls()
{
    ReadControls(data_);
}
}
