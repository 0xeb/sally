// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtCommandPalette.h"
#include "QtConfigurationFont.h"
#include "QtSizedDialogPlacement.h"
#include "QtDialogControls.h"
#include "../controls/QtControlPainter.h"
#include "common/ui/CommandPaletteLayout.h"
#include "texts.rh2"

namespace sally::qt
{
    using namespace sally::ui;
    namespace
    {
        std::wstring TextOf(const CLanguageCatalog& catalog, unsigned id)
        {
            const auto* s = catalog.FindStringPointer(id);
            return s ? *s : std::wstring();
        }

        SalLangDialog PaletteTemplate(const CLanguageCatalog& catalog, int dpi)
        {
            SalLangDialog d;
            d.Name = "SallyCommandPalette";
            d.Caption = TextOf(catalog, IDS_ACTION_PALETTE);
            d.Style = {"WS_POPUP", "WS_CAPTION", "WS_SYSMENU", "WS_THICKFRAME", "WS_CLIPCHILDREN", "DS_MODALFRAME", "DS_SETFONT"};
            d.ExStyle = {"WS_EX_CONTROLPARENT"};
            d.HasFont = true;
            d.Font = QtSystemDialogFont(catalog.LangId(), dpi);
            d.Rect = {0, 0, 350, 240};
            auto add = [&](int id, const char* name, const wchar_t* type, std::vector<std::string> style, unsigned label = 0)
            {
                SalLangControl c;
                c.Name = name;
                c.Id = id;
                c.Class = type;
                c.Style = std::move(style);
                c.Style.insert(c.Style.end(), {"WS_CHILD", "WS_VISIBLE"});
                if (label)
                    c.Text = TextOf(catalog, label);
                c.Rect = {0, 0, 1, 1};
                d.Controls.push_back(std::move(c));
            };
            add(PaletteSearchLabel, "searchLabel", L"Static", {"SS_LEFT"}, IDS_ACTION_SEARCH);
            add(PaletteSearch, "search", L"Edit", {"WS_TABSTOP", "WS_BORDER", "ES_AUTOHSCROLL"});
            add(PaletteAvailable, "availableOnly", L"Button", {"WS_TABSTOP", "BS_AUTOCHECKBOX"}, IDS_ACTION_AVAILABLE_ONLY);
            add(PaletteResults, "results", L"SysListView32", {"WS_TABSTOP", "WS_BORDER", "LVS_REPORT", "LVS_SINGLESEL", "LVS_SHOWSELALWAYS"}, IDS_ACTION_COMMAND);
            add(PaletteStatus, "status", L"Edit", {"WS_TABSTOP", "WS_VSCROLL", "ES_MULTILINE", "ES_READONLY", "ES_AUTOVSCROLL"});
            add(PaletteEdit, "editShortcut", L"Button", {"WS_TABSTOP", "BS_PUSHBUTTON"}, IDS_KEY_EDIT);
            add(1, "run", L"Button", {"WS_TABSTOP", "BS_DEFPUSHBUTTON"}, IDS_ACTION_RUN);
            add(2, "cancel", L"Button", {"WS_TABSTOP", "BS_PUSHBUTTON"}, IDS_ACTION_CANCEL);
            return d;
        }
    }

    QtCommandPalette::QtCommandPalette(const CLanguageCatalog& catalog, std::vector<commands::SearchRecord> rows,
                                       std::vector<std::wstring> shortcuts, std::vector<std::wstring> recents, QWidget* owner)
        : QtDialogHost(PaletteTemplate(catalog, owner ? qRound(96 * owner->devicePixelRatioF()) : 96), QtControls(), owner), catalog_(catalog), rows_(std::move(rows)),
          shortcuts_(std::move(shortcuts)), recents_(std::move(recents))
    {
        setObjectName("commandPalette");
        for (int id : {PaletteSearch, PaletteStatus})
            static_cast<QtDialogEdit*>(Control(id))->CreatedBeforeLayout();
        list_ = ReplaceControl<QtDialogListView>(PaletteResults);
        for (auto id : {IDS_ACTION_COMMAND, IDS_ACTION_SHORTCUT, IDS_ACTION_PROVIDER})
            list_->InsertColumn(TextOf(catalog, id), false);
        providerWidth_ = std::max(Scale(120), Text().PlainWidth(TextOf(catalog, IDS_ACTION_PROVIDER)) + Scale(20));
        for (const auto& row : rows_)
            providerWidth_ = std::max(providerWidth_, Text().PlainWidth(row.Provider) + Scale(20));
        list_->SetFullRowSelect(true);
        list_->SetDisplayInfo([this](int row, int column)
                              {
            const auto index = hits_.at(row).Index;
            return column == 0 ? rows_[index].Name : column == 1 ? shortcuts_[index] : rows_[index].Provider; }, {});
        list_->SetOnChanged([this]
                            { if (!updating_) UpdateStatus(); });
        list_->SetOnDoubleClick([this](int row)
                                { if (row >= 0) Command(1); });
        MakeResizable();
        setWindowFlag(Qt::MSWindowsFixedSizeDialogHint, false);
        Filter(false);
        SetFocusToId(PaletteSearch);
        KeepOwnFocus();
    }

    int QtCommandPalette::Scale(int value) const { return (value * std::max(16, Text().Metrics().height) + 8) / 16; }

    void QtCommandPalette::PlaceOnScreen(const QRect& work, const QRect& parent, const QMargins& frame, bool nativeFrame)
    {
        PlaceResizableDialog(*this, work, parent, frame, nativeFrame, {Scale(720), Scale(500)},
                             {Scale(500), Scale(360)}, Scale(24), Scale(56));
    }

    void QtCommandPalette::ClientResized()
    {
        if (!list_)
            return;
        const auto scale = [this](int n)
        { return Scale(n); };
        PlacePaletteControls(width(), height(), scale, [this](int id, int x, int y, int w, int h)
                             { SetControlRect(id, QRect(x, y, std::max(1, w), std::max(1, h))); });
        PlacePaletteColumns(initialLayout_ ? list_->ClientWidth() : list_->RowsWidth(), providerWidth_, scale, [this](int i, int w)
                            { list_->SetColumnWidth(i, w); });
        initialLayout_ = false;
    }

    const commands::SearchRecord* QtCommandPalette::Selected() const
    {
        const int index = list_->FocusedItem();
        return index >= 0 && static_cast<size_t>(index) < hits_.size() ? &rows_[hits_[index].Index] : nullptr;
    }

    void QtCommandPalette::Filter(bool preserve)
    {
        const auto* selected = Selected();
        const auto previous = preserve && selected ? selected->Id : std::wstring();
        hits_ = commands::SearchLiteralNames(rows_, Control(PaletteSearch)->Text(),
                                             static_cast<QtDialogCheck*>(Control(PaletteAvailable))->Checked(), recents_);
        updating_ = true;
        int focus = hits_.empty() ? -1 : 0;
        for (size_t i = 0; i < hits_.size(); ++i)
            if (rows_[hits_[i].Index].Id == previous)
                focus = static_cast<int>(i);
        list_->SetItemCount(static_cast<int>(hits_.size()));
        std::vector<bool> flags(hits_.size(), false);
        if (focus >= 0)
            flags[focus] = true;
        list_->SetItemStates(flags, focus);
        updating_ = false;
        UpdateStatus();
    }

    void QtCommandPalette::UpdateStatus()
    {
        const auto* row = Selected();
        Control(1)->SetEnabled(row && row->Available);
        Control(PaletteEdit)->SetEnabled(row != nullptr);
        auto detail = TextOf(catalog_, IDS_ACTION_NO_RESULTS);
        if (row)
        {
            detail = row->Available ? row->Name + L"\r\n" + TextOf(catalog_, IDS_ACTION_PALETTE_HINT) : row->UnavailableReason + L"\r\n" + row->Name;
            const auto line = [&](unsigned label, const std::wstring& value)
            {
                auto format = TextOf(catalog_, IDS_ACTION_DETAIL_FORMAT);
                const auto at = format.find(L"%s"), next = at == std::wstring::npos ? at : format.find(L"%s", at + 2);
                if (next != std::wstring::npos)
                {
                    format.replace(next, 2, value);
                    format.replace(at, 2, TextOf(catalog_, label));
                }
                return format;
            };
            detail += L"\r\n" + line(IDS_ACTION_PROVIDER, row->Provider);
            if (!row->Category.empty() && row->Category != row->Provider)
                detail += L"\r\n" + line(IDS_KEY_CONTEXT, commands::DisplayActionText(row->Category));
        }
        Control(PaletteStatus)->SetText(detail);
        Repaint();
    }

    void QtCommandPalette::EditUpdated(uint32_t id)
    {
        if (id == PaletteSearch)
            Filter(false);
    }
    void QtCommandPalette::Clicked(uint32_t id)
    {
        if (id == PaletteAvailable)
            Filter(true);
    }
    bool QtCommandPalette::ForwardedKey(uint32_t id, int key, Qt::KeyboardModifiers modifiers)
    {
        if (id != PaletteSearch || (key != Qt::Key_Up && key != Qt::Key_Down) || modifiers != Qt::NoModifier)
            return false;
        list_->KeyPress(key, modifiers, {});
        return true;
    }
    void QtCommandPalette::Command(uint32_t id)
    {
        if (id == 1 || id == PaletteEdit)
        {
            auto* row = Selected();
            if (!row)
                return;
            if (id == PaletteEdit)
            {
                if (!Control(PaletteEdit)->Enabled())
                    return;
                chosen_ = row->Id;
                End(PaletteEdit);
                return;
            }
            if (!row->Available)
                return;
            chosen_ = row->Id;
        }
        QtDialogHost::Command(id);
    }
}
