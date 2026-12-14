// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"

#include <commdlg.h>

#include <string>

#include "configuration_dialog.h"
#include "configuration.h"
#include "dialogs.h"
#include "dialog_action_window.h"
#include "pictview.rh2"
#include "lang/lang.rh"

namespace pictview
{
namespace
{

// The pages edit one copy of the preferences; OK hands it back.
class CConfigPage : public CPropSheetPage
{
public:
    CConfigPage(HINSTANCE instance, int resourceId, ViewerPreferences& preferences)
        : CPropSheetPage(nullptr, instance, resourceId, resourceId, PSP_HASHELP, nullptr), Preferences(preferences)
    {
    }

protected:
    ViewerPreferences& Preferences;
};

class CAppearancePage : public CConfigPage
{
public:
    CAppearancePage(HINSTANCE instance, ViewerPreferences& preferences) : CConfigPage(instance, DLG_CFGPAGE_APPEARANCE, preferences) {}

    void Transfer(CTransferInfo& ti) override
    {
        int windowSize = static_cast<int>(Preferences.WindowSizeMode);
        ti.RadioButton(IDC_CFGAPP_WINPOS_SAME, static_cast<int>(ViewerWindowSizeMode::SameAsSally), windowSize);
        ti.RadioButton(IDC_CFGAPP_WINPOS_LARGER, static_cast<int>(ViewerWindowSizeMode::LargerIfNeeded), windowSize);
        ti.RadioButton(IDC_CFGAPP_WINPOS_ANY, static_cast<int>(ViewerWindowSizeMode::AsNeeded), windowSize);
        Preferences.WindowSizeMode = static_cast<ViewerWindowSizeMode>(windowSize);

        int zoom = static_cast<int>(Preferences.DefaultZoomMode);
        ti.RadioButton(IDC_CFGAPP_ZOOM_WHOLE, static_cast<int>(ViewerDefaultZoomMode::FitWhole), zoom);
        ti.RadioButton(IDC_CFGAPP_ZOOM_WIDTH, static_cast<int>(ViewerDefaultZoomMode::FitWidth), zoom);
        ti.RadioButton(IDC_CFGAPP_ZOOM_ORIG, static_cast<int>(ViewerDefaultZoomMode::ActualSize), zoom);
        ti.RadioButton(IDC_CFGAPP_ZOOM_FSCREEN, static_cast<int>(ViewerDefaultZoomMode::FullScreen), zoom);
        Preferences.DefaultZoomMode = static_cast<ViewerDefaultZoomMode>(zoom);

        int path = Preferences.ShowFullPathInTitle ? 1 : 0;
        ti.CheckBox(IDC_CFGAPP_PATH, path);
        Preferences.ShowFullPathInTitle = path != 0;
    }
};

class CColorsPage : public CConfigPage
{
public:
    CColorsPage(HINSTANCE instance, ViewerPreferences& preferences, CSalamanderGUIAbstract* gui)
        : CConfigPage(instance, DLG_CFGPAGE_COLORS, preferences), m_gui(gui)
    {
    }

    void Transfer(CTransferInfo& ti) override
    {
        if (ti.Type == ttDataFromWindow)
        {
            for (const ColorSlot& slot : m_slots)
                Preferences.*(slot.Field) = slot.Color;
        }
    }

protected:
    INT_PTR DialogProc(UINT message, WPARAM wParam, LPARAM lParam) override
    {
        switch (message)
        {
        case WM_INITDIALOG:
            for (ColorSlot& slot : m_slots)
            {
                slot.Color = Preferences.*(slot.Field);
                if (m_gui != nullptr)
                    slot.Button = m_gui->AttachColorArrowButton(HWindow, slot.Control, TRUE);
                if (slot.Button != nullptr)
                    slot.Button->SetColor(slot.Color, slot.Color);
            }
            {
                const auto result = CConfigPage::DialogProc(message, wParam, lParam);
                m_actions.Initialize(HWindow, L"colors", ViewerText(IDS_PV_COMMAND_PALETTE),
                    [this]
                    {
                        auto fields = DialogActionWindow::Controls(HWindow, {IDC_CFGCLR_BORDER, IDC_CFGCLR_BKGND, IDC_CFGCLR_FS_BORDER, IDC_CFGCLR_FS_BKGND});
                        for (unsigned i = 0; i < std::size(m_slots); ++i) fields.push_back({i, m_slots[i].Color, {}});
                        return fields;
                    },
                    [this](unsigned command) { return m_gui && ColorSlotIndex(command) < std::size(m_slots); },
                    [this](unsigned command) { return ExecuteColorAction(command); });
                return result;
            }
        case WM_DESTROY:
            m_actions.Close();
            break;
        case WM_COMMAND:
            if (DialogActionForCommand(L"colors", LOWORD(wParam)))
            {
                m_actions.Route(LOWORD(wParam));
                return TRUE;
            }

            break;
        }
        return CConfigPage::DialogProc(message, wParam, lParam);
    }

private:
    struct ColorSlot
    {
        int Control;
        COLORREF ViewerPreferences::*Field;
        COLORREF Default;
        COLORREF Color = 0;
        CGUIColorArrowButtonAbstract* Button = nullptr;
    };

    std::size_t ColorSlotIndex(unsigned command) const
    {
        for (std::size_t i = 0; i < std::size(m_slots); ++i)
            if (command == static_cast<unsigned>(m_slots[i].Control) || command == ColorCustomCommand(static_cast<unsigned>(i)) || command == ColorAutomaticCommand(static_cast<unsigned>(i))) return i;
        return std::size(m_slots);
    }
    SallyActionStatusV1 ExecuteColorAction(unsigned command)
    {
        const auto index = ColorSlotIndex(command);
        if (index == std::size(m_slots) || !m_gui) return SALLY_ACTION_UNSUPPORTED;
        auto& slot = m_slots[index];
        if (command == static_cast<unsigned>(slot.Control)) return ChooseSlotColor(index);
        if (command == ColorCustomCommand(static_cast<unsigned>(index)))
        {
            DialogActionWindow::ModalOperation modal(m_actions);
            if (!modal) return SALLY_ACTION_UNAVAILABLE;
            static COLORREF customColors[16] = {};
            CHOOSECOLORW choose{};
            choose.lStructSize = sizeof(choose); choose.hwndOwner = GetAncestor(HWindow, GA_ROOT);
            choose.lpCustColors = customColors; choose.rgbResult = slot.Color;
            choose.Flags = CC_RGBINIT | CC_FULLOPEN | CC_SOLIDCOLOR;
            const bool accepted = ChooseColorW(&choose) != FALSE;
            if (!modal.Finish()) return SALLY_ACTION_STALE_ORIGIN;
            if (!accepted) return SALLY_ACTION_OK;
            slot.Color = choose.rgbResult;
        }
        else slot.Color = slot.Default;
        if (slot.Button) slot.Button->SetColor(slot.Color, slot.Color);
        m_actions.Invalidate();
        return SALLY_ACTION_OK;
    }
    // The actual button menu and palette/key choices share the same adapters.
    SallyActionStatusV1 ChooseSlotColor(std::size_t index)
    {
        auto& slot = m_slots[index];
        SallyActionOriginV1 origin{};
        if (!m_actions.CaptureMenu(origin)) return SALLY_ACTION_UNAVAILABLE;
        struct PopupOwner
        {
            CColorsPage& Page; CGUIMenuPopupAbstract* Popup;
            ~PopupOwner() { if (Popup) Page.m_gui->DestroyMenuPopup(Popup); Page.m_actions.EndMenu(); }
        } owner{*this, nullptr};
        auto* popup = m_gui->CreateMenuPopup();
        if (!popup) return SALLY_ACTION_UNAVAILABLE;
        owner.Popup = popup;
        MENU_ITEM_INFO item{};
        item.Mask = MENU_MASK_TYPE | MENU_MASK_STRING | MENU_MASK_ID | MENU_MASK_STATE;
        item.Type = MENU_TYPE_STRING | MENU_TYPE_RADIOCHECK;
        std::wstring custom = m_actions.MenuLabel(ColorCustomCommand(static_cast<unsigned>(index)), ViewerText(IDS_CUSTOM_COLOR));
        item.String = custom.data(); item.ID = ColorCustomCommand(static_cast<unsigned>(index));
        item.State = slot.Color != slot.Default ? MENU_STATE_CHECKED : 0;
        popup->InsertItem(0xFFFFFFFF, TRUE, &item);
        std::wstring automatic = m_actions.MenuLabel(ColorAutomaticCommand(static_cast<unsigned>(index)), ViewerText(IDS_AUTOMATIC_COLOR));
        item.String = automatic.data(); item.ID = ColorAutomaticCommand(static_cast<unsigned>(index));
        item.State = slot.Color == slot.Default ? MENU_STATE_CHECKED : 0;
        popup->InsertItem(0xFFFFFFFF, TRUE, &item);
        RECT rect{}; GetWindowRect(GetDlgItem(HWindow, slot.Control), &rect);
        popup->SetSelectedItemIndex(0);
        const auto command = popup->Track(MENU_TRACK_RETURNCMD | MENU_TRACK_RIGHTBUTTON | MENU_TRACK_SELECT, rect.right, rect.top, HWindow, &rect);
        // Destroy before invoking the selected identity; no active menu can own
        // input or permit another action to mutate the captured slot.
        m_gui->DestroyMenuPopup(popup); owner.Popup = nullptr; m_actions.EndMenu();
        if (command) m_actions.Route(command, &origin);
        return SALLY_ACTION_OK;
    }

    DialogActionWindow m_actions;
    CSalamanderGUIAbstract* m_gui;
    ColorSlot m_slots[4] = {
        {IDC_CFGCLR_BORDER, &ViewerPreferences::BackgroundColor, RGB(128, 128, 128)},
        {IDC_CFGCLR_BKGND, &ViewerPreferences::TransparentColor, RGB(255, 255, 255)},
        {IDC_CFGCLR_FS_BORDER, &ViewerPreferences::FullScreenBackgroundColor, RGB(0, 0, 0)},
        {IDC_CFGCLR_FS_BKGND, &ViewerPreferences::FullScreenTransparentColor, RGB(255, 255, 255)},
    };
};

class CKeyboardPage : public CConfigPage
{
public:
    CKeyboardPage(HINSTANCE instance, ViewerPreferences& preferences) : CConfigPage(instance, DLG_CFGPAGE_KEYBOARD, preferences) {}

    void Transfer(CTransferInfo& ti) override
    {
        int scrolls = Preferences.PageUpDownScrolls ? 1 : 0;
        ti.RadioButton(IDC_CFGKBD_PGDNUP_SCR, 1, scrolls);
        ti.RadioButton(IDC_CFGKBD_PGDNUP_PREV, 0, scrolls);
        Preferences.PageUpDownScrolls = scrolls != 0;
    }
};

class CToolsPage : public CConfigPage
{
public:
    CToolsPage(HINSTANCE instance, ViewerPreferences& preferences) : CConfigPage(instance, DLG_CFGPAGE_TOOLS, preferences) {}

    void Validate(CTransferInfo& ti) override
    {
        if (IsDlgButtonChecked(HWindow, IDC_CFGTOOLS_OTHER) != BST_CHECKED)
            return;
        for (const int control : {IDC_CFGTOOLS_RATIO_X, IDC_CFGTOOLS_RATIO_Y})
        {
            int value = 0;
            ti.EditLine(control, value);
            if (ti.IsGood() && !IsValidSelectionRatio(value))
            {
                const auto text = SPLFormatStringOwned(ViewerText(IDS_PV_NUMBER_RANGE), 1, MaxSelectionRatio);
                ViewerMessageBox(HWindow, text.c_str(), MB_OK | MB_ICONEXCLAMATION);
                ti.ErrorOn(control);
                return;
            }
        }
    }

    void Transfer(CTransferInfo& ti) override
    {
        struct Ratio
        {
            int Control, X, Y;
        };
        static constexpr Ratio presets[] = {
            {IDC_CFGTOOLS_SQUARE, 1, 1}, {IDC_CFGTOOLS_4_3, 4, 3}, {IDC_CFGTOOLS_3_2, 3, 2}, {IDC_CFGTOOLS_16_9, 16, 9}};

        int choice = IDC_CFGTOOLS_OTHER;
        for (const Ratio& preset : presets)
        {
            if (Preferences.SelectRatioX == preset.X && Preferences.SelectRatioY == preset.Y)
                choice = preset.Control;
        }
        for (const Ratio& preset : presets)
            ti.RadioButton(preset.Control, preset.Control, choice);
        ti.RadioButton(IDC_CFGTOOLS_OTHER, IDC_CFGTOOLS_OTHER, choice);

        int x = Preferences.SelectRatioX;
        int y = Preferences.SelectRatioY;
        ti.EditLine(IDC_CFGTOOLS_RATIO_X, x);
        ti.EditLine(IDC_CFGTOOLS_RATIO_Y, y);
        if (ti.Type == ttDataFromWindow)
        {
            for (const Ratio& preset : presets)
            {
                if (choice == preset.Control)
                {
                    x = preset.X;
                    y = preset.Y;
                }
            }
            Preferences.SelectRatioX = x;
            Preferences.SelectRatioY = y;
        }

        int hex = Preferences.PipetteInHex ? 1 : 0;
        ti.CheckBox(IDC_CFGTOOLS_PIPHEX, hex);
        Preferences.PipetteInHex = hex != 0;

        if (ti.Type == ttDataToWindow)
            EnableRatioEdits();
    }

protected:
    INT_PTR DialogProc(UINT message, WPARAM wParam, LPARAM lParam) override
    {
        if (message == WM_COMMAND && HIWORD(wParam) == BN_CLICKED)
            EnableRatioEdits();
        return CConfigPage::DialogProc(message, wParam, lParam);
    }

private:
    void EnableRatioEdits()
    {
        const BOOL other = IsDlgButtonChecked(HWindow, IDC_CFGTOOLS_OTHER) == BST_CHECKED;
        EnableWindow(GetDlgItem(HWindow, IDC_CFGTOOLS_RATIO_X), other);
        EnableWindow(GetDlgItem(HWindow, IDC_CFGTOOLS_RATIO_Y), other);
    }
};

class CAdvancedPage : public CConfigPage
{
public:
    CAdvancedPage(HINSTANCE instance, ViewerPreferences& preferences) : CConfigPage(instance, DLG_CFGPAGE_ADVANCED, preferences) {}

    void Validate(CTransferInfo& ti) override
    {
        int value = 0;
        ti.EditLine(IDC_CFGADV_THUMB_MP, value);
        if (ti.IsGood() && !IsValidThumbnailMegapixels(value))
        {
            const auto text = SPLFormatStringOwned(ViewerText(IDS_PV_NUMBER_RANGE), 0, MaxThumbnailMegapixels);
            ViewerMessageBox(HWindow, text.c_str(), MB_OK | MB_ICONEXCLAMATION);
            ti.ErrorOn(IDC_CFGADV_THUMB_MP);
        }
    }

    void Transfer(CTransferInfo& ti) override
    {
        int ignore = Preferences.IgnoreThumbnails ? 1 : 0;
        ti.CheckBox(IDC_CFGADV_CREATE_THUMBNAILS, ignore);
        Preferences.IgnoreThumbnails = ignore != 0;

        int megapixels = Preferences.MaxThumbImgSize;
        ti.EditLine(IDC_CFGADV_THUMB_MP, megapixels);
        if (megapixels >= 0)
            Preferences.MaxThumbImgSize = megapixels;

        int rotate = Preferences.AutoRotate ? 1 : 0;
        ti.CheckBox(IDC_CFGADV_AUTOROTATE, rotate);
        Preferences.AutoRotate = rotate != 0;

        int saveMessage = Preferences.ShowSaveSuccessMessage ? 1 : 0;
        ti.CheckBox(IDC_CFGADV_SAVE, saveMessage);
        Preferences.ShowSaveSuccessMessage = saveMessage != 0;

        int rememberPath = Preferences.RememberSavePath ? 1 : 0;
        ti.CheckBox(IDC_CFGADV_REMEMBER_PATH, rememberPath);
        Preferences.RememberSavePath = rememberPath != 0;
    }
};

DWORD LastConfigurationPage = 0;

// Centers the sheet on its parent and drops the caption's '?' button, as Sally's own sheets do.
int CALLBACK ConfigurationSheetCallback(HWND sheet, UINT message, LPARAM lParam)
{
    if (message == PSCB_PRECREATE)
    {
        auto* extended = reinterpret_cast<DLGTEMPLATE*>(lParam);
        if (reinterpret_cast<WORD*>(extended)[1] == 0xFFFF) // DLGTEMPLATEEX: style follows helpID and exStyle
            reinterpret_cast<DWORD*>(reinterpret_cast<BYTE*>(lParam) + 12)[0] &= ~DS_CONTEXTHELP;
        else
            extended->style &= ~DS_CONTEXTHELP;
    }
    else if (message == PSCB_INITIALIZED)
    {
        HWND parent = GetParent(sheet);
        if (parent != nullptr && DialogsGeneral() != nullptr)
            DialogsGeneral()->MultiMonCenterWindow(sheet, parent, TRUE);
    }
    return 0;
}

} // namespace

bool PromptViewerPreferences(HWND parent, HINSTANCE instance, ViewerPreferences& preferences)
{
    ViewerPreferences edited = preferences;
    CAppearancePage appearance(instance, edited);
    CColorsPage colors(instance, edited, DialogsGui());
    CKeyboardPage keyboard(instance, edited);
    CToolsPage tools(instance, edited);
    CAdvancedPage advanced(instance, edited);

    CPropertyDialog sheet(parent, instance, ViewerText(IDS_CONFIGURATION_TITLE), static_cast<int>(LastConfigurationPage),
                          PSH_USECALLBACK | PSH_NOAPPLYNOW | PSH_HASHELP, nullptr, &LastConfigurationPage,
                          ConfigurationSheetCallback);
    sheet.Add(&appearance);
    sheet.Add(&colors);
    sheet.Add(&keyboard);
    sheet.Add(&tools);
    sheet.Add(&advanced);
    if (sheet.Execute() != IDOK)
        return false;
    preferences = edited;
    return true;
}

} // namespace pictview
