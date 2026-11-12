// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "encoding_actions.h"

static bool BuildEncodingDescription(int encoding, int endian, BOOL performInputConversion,
                                     const std::wstring& conversionTableName,
                                     std::wstring& description) noexcept
{
    try
    {
        std::wstring staged;
        switch (encoding)
        {
        case CTextFileReader::encUnknown:
            staged = LangStr(IDS_ENCMENU_AUTO);
            break;

        case CTextFileReader::encASCII8:
            staged = L"ASCII-8";
            if (performInputConversion)
            {
                if (!conversionTableName.empty())
                {
                    staged += L", ";
                    staged += conversionTableName;
                }
                else
                    staged += LangStr(IDS_AUTOINPUTENC);
            }
            else
                staged += LangStr(IDS_NOINPUTENC);
            break;

        case CTextFileReader::encUTF8:
            staged = L"UTF-8";
            break;

        case CTextFileReader::encUTF16:
            staged = L"UTF-16";
            if (endian == CTextFileReader::endianBig)
                staged += L", big endian";
            break;

        case CTextFileReader::encUTF32:
            staged = L"UTF-32";
            if (endian == CTextFileReader::endianBig)
                staged += L", big endian";
            break;
        }
        description.swap(staged);
        return true;
    }
    catch (...)
    {
        return false;
    }
}

static void EncodingMenuLabels(CGUIMenuPopupAbstract* menu, sally::filecomp::DialogActions& actions, unsigned base, unsigned file)
{
    // Item IDs 1,3..9 are the inherited static template choices; submenu IDs
    // are headings only. All displayed aliases come from the resolved host map.
    const unsigned choice[] = {0, 0, 0, 1, 2, 3, 4, 5, 6, 7};
    const unsigned resources[] = {0, IDS_ENCMENU_AUTO, 0, IDS_ENCMENU_ASCII8NOINPUTENC,
        IDS_ENCMENU_ASCII8AUTOINPUTENC, IDS_ENCMENU_UTF8, IDS_ENCMENU_UTF16LE,
        IDS_ENCMENU_UTF16BE, IDS_ENCMENU_UTF32LE, IDS_ENCMENU_UTF32BE};
    for (int i = 0; i < menu->GetItemCount(); ++i)
    {
        if (const auto child = menu->GetSubMenu(i, TRUE)) { EncodingMenuLabels(child, actions, base, file); continue; }
        MENU_ITEM_INFO info{}; info.Mask = MENU_MASK_ID;
        if (!menu->GetItemInfo(i, TRUE, &info) || info.ID >= 10 || !resources[info.ID]) continue;
        const auto label = actions.Window.MenuLabel(base + file * 8 + choice[info.ID], LangStr(resources[info.ID]).c_str());
        info.Mask = MENU_MASK_STRING; info.String = const_cast<wchar_t*>(label.c_str()); info.StringLen = static_cast<int>(label.size());
        menu->SetItemInfo(i, TRUE, &info);
    }
}

static bool ApplyEncodingChoice(CCompareOptions& options, unsigned command, unsigned base);

bool SelectConversion(int x, int y, HWND wnd, CCompareOptions& options, int file, sally::filecomp::DialogActions* actions, unsigned base)
{
    enum
    {
        idAutomatic = 1,
        idASCII8,
        idASCII8NoInputEnc,
        idASCII8AutoInputEnc,
        idUTF8,
        idUTF16LE,
        idUTF16BE,
        idUTF32LE,
        idUTF32BE,
        idFirstASCII8InputEnc,
    };
    MENU_TEMPLATE_ITEM menuTemplate[] =
        {
            {MNTT_PB, -1, MNTS_B | MNTS_I | MNTS_A, 0, -1, 0, NULL},
            // auto
            {MNTT_IT, IDS_ENCMENU_AUTO, MNTS_B | MNTS_I | MNTS_A, idAutomatic, -1, 0, NULL},

            // ASCII-8
            {MNTT_PB, IDS_ENCMENU_ASCII8, MNTS_B | MNTS_I | MNTS_A, idASCII8, -1, 0, NULL},
            {MNTT_IT, IDS_ENCMENU_ASCII8NOINPUTENC, MNTS_B | MNTS_I | MNTS_A, idASCII8NoInputEnc, -1, 0, NULL},
            {MNTT_SP, -1, MNTS_B | MNTS_I | MNTS_A, 0, -1, 0, NULL},
            {MNTT_IT, IDS_ENCMENU_ASCII8AUTOINPUTENC, MNTS_B | MNTS_I | MNTS_A, idASCII8AutoInputEnc, -1, 0, NULL},
            //{MNTT_SP,	-1,				MNTS_B|MNTS_I|MNTS_A, 0,                        -1, 0, NULL},
            {MNTT_PE},

            // UNICODE
            {MNTT_PB, IDS_ENCMENU_UNICODE, MNTS_B | MNTS_I | MNTS_A, 0, -1, 0, NULL},
            {MNTT_IT, IDS_ENCMENU_UTF8, MNTS_B | MNTS_I | MNTS_A, idUTF8, -1, 0, NULL},
            {MNTT_SP, -1, MNTS_B | MNTS_I | MNTS_A, 0, -1, 0, NULL},
            {MNTT_IT, IDS_ENCMENU_UTF16LE, MNTS_B | MNTS_I | MNTS_A, idUTF16LE, -1, 0, NULL},
            {MNTT_IT, IDS_ENCMENU_UTF16BE, MNTS_B | MNTS_I | MNTS_A, idUTF16BE, -1, 0, NULL},
            {MNTT_SP, -1, MNTS_B | MNTS_I | MNTS_A, 0, -1, 0, NULL},
            {MNTT_IT, IDS_ENCMENU_UTF32LE, MNTS_B | MNTS_I | MNTS_A, idUTF32LE, -1, 0, NULL},
            {MNTT_IT, IDS_ENCMENU_UTF32BE, MNTS_B | MNTS_I | MNTS_A, idUTF32BE, -1, 0, NULL},
            {MNTT_PE},
            {MNTT_PE}, // terminator
        };

    if (!sally::filecomp::RefreshEncodingActions(wnd, actions)) return false;
    CGUIMenuPopupAbstract* menu = SalGUI->CreateMenuPopup();
    if (!menu) return false;
    menu->LoadFromTemplate(HLanguage, menuTemplate, NULL, NULL, NULL);

    // add ASCII-8 input conversions to the table
    CGUIMenuPopupAbstract* menuASCII8 = menu->GetSubMenu(idASCII8, FALSE);

    std::map<int, unsigned> conversionCommands;
    const auto encodingSnapshot = sally::filecomp::DialogEncodingCatalog().Read();
    int index = 0;
    const wchar_t* name;
    while (SG->EnumConversionTables(wnd, &index, &name, NULL))
    {
        MENU_ITEM_INFO mii;
        if (name)
        {
            // table
            mii.Mask = MENU_MASK_TYPE | MENU_MASK_ID | MENU_MASK_STRING;
            mii.Type = MENU_TYPE_STRING;
            mii.ID = idFirstASCII8InputEnc + index - 1;
            const auto entry = std::find_if(encodingSnapshot->Actions.begin(), encodingSnapshot->Actions.end(), [&](const auto& value) {
                return value->Context == (base == 62000 ? L"advanced" : L"configuration.defaults") && value->File == static_cast<unsigned>(file) && value->Input.Name == name;
            });
            if (entry == encodingSnapshot->Actions.end()) continue;
            conversionCommands.emplace(mii.ID, (*entry)->Command);
            const auto label = actions ? actions->Window.MenuLabel((*entry)->Command, name) : std::wstring(name);
            mii.String = const_cast<wchar_t*>(label.c_str());
            mii.StringLen = static_cast<int>(label.size());
            menuASCII8->InsertItem(menuASCII8->GetItemCount(), TRUE, &mii);
            continue;
        }
        else
        {
            // separator
            mii.Mask = MENU_MASK_TYPE;
            mii.Type = MENU_TYPE_SEPARATOR;
        }
        menuASCII8->InsertItem(menuASCII8->GetItemCount(), TRUE, &mii);
    }

    if (actions) EncodingMenuLabels(menu, *actions, base, file);
    SallyActionOriginV1 origin{};
    const bool connected = actions && actions->Window.Connected();
    if (connected && !actions->Window.CaptureMenu(origin)) { SalGUI->DestroyMenuPopup(menu); return false; }
    const auto id = menu->Track(MENU_TRACK_NONOTIFY | MENU_TRACK_RETURNCMD, x, y, wnd, NULL);
    SalGUI->DestroyMenuPopup(menu);
    if (connected) actions->Window.EndMenu();
    const unsigned choices[] = {0, 0, 0, 1, 2, 3, 4, 5, 6, 7};
    if (!id || id == idASCII8) return false;
    if (id <= idUTF32BE)
    {
        const auto command = base + file * 8 + choices[id];
        if (connected) actions->Window.Route(command, &origin);
        else return ApplyEncodingChoice(options, command, base);
        return true;
    }
    const auto selected = conversionCommands.find(id);
    if (selected == conversionCommands.end()) return false;
    if (connected) actions->Window.Route(selected->second, &origin);
    else return ApplyEncodingChoice(options, selected->second, base);
    return true;
}

static bool ApplyEncodingChoice(CCompareOptions& options, unsigned command, unsigned base)
{
    if (const auto entry = sally::filecomp::DialogEncodingCatalog().Find(base == 62000 ? L"advanced" : L"configuration.defaults", command))
    {
        char current[256]; // SDK byte-substitution protocol only.
        if (sally::plugin_actions::GetConnection() && (!SG->GetConversionTable(nullptr, current, entry->Input.Name.c_str()) ||
            memcmp(current, entry->Input.Table.data(), sizeof(current)))) return false;
        options.Encoding[entry->File] = CTextFileReader::encASCII8;
        options.PerformASCII8InputEnc[entry->File] = 1;
        options.ASCII8InputEncTableName[entry->File] = entry->Input.Name;
        return true;
    }
    if (command < base || command >= base + 16) return false;
    const auto file = (command - base) / 8, choice = (command - base) % 8;
    switch (choice)
    {
    case 0: options.Encoding[file] = CTextFileReader::encUnknown; break;
    case 1: options.Encoding[file] = CTextFileReader::encASCII8; options.PerformASCII8InputEnc[file] = 0; break;
    case 2: options.Encoding[file] = CTextFileReader::encASCII8; options.PerformASCII8InputEnc[file] = 1; options.ASCII8InputEncTableName[file].clear(); break;
    case 3: options.Encoding[file] = CTextFileReader::encUTF8; break;
    case 4: case 5: options.Encoding[file] = CTextFileReader::encUTF16; options.Endians[file] = choice == 4 ? CTextFileReader::endianLittle : CTextFileReader::endianBig; break;
    case 6: case 7: options.Encoding[file] = CTextFileReader::encUTF32; options.Endians[file] = choice == 6 ? CTextFileReader::endianLittle : CTextFileReader::endianBig; break;
    }
    return true;
}


// ****************************************************************************
//
// CAdvancedOptionsDialog
//

int crlfIDs[] = {IDC_CRLF1, IDC_CRLF2};
int crIDs[] = {IDC_CR1, IDC_CR2};
int lfIDs[] = {IDC_LF1, IDC_LF2};
int nullIDs[] = {IDC_NULL1, IDC_NULL2};

CAdvancedOptionsDialog::CAdvancedOptionsDialog(HWND parent, CCompareOptions* options,
                                               BOOL* setDefault)
    : CCommonDialog(IDD_ADVANCEDOPTIONS, IDD_ADVANCEDOPTIONS, parent)
{
    CALL_STACK_MESSAGE_NONE
    InOutOptions = options;
    SetDefault = setDefault;
    Options = *options;
}

void CAdvancedOptionsDialog::Transfer(CTransferInfo& ti)
{
    CALL_STACK_MESSAGE1("CAdvancedOptionsDialog::Transfer()");
    // ignores
    ti.CheckBox(IDC_IGNOREALLSPACE, Options.IgnoreAllSpace);
    ti.CheckBox(IDC_IGNORESPACECHANGE, Options.IgnoreSpaceChange);
    //ti.CheckBox(IDC_IGNOREBLANKS, Options->IgnoreBlankLines);
    ti.CheckBox(IDC_IGNORECASE, Options.IgnoreCase);
    // file type
    int type = 0;
    if (Options.ForceText)
        type = 1;
    if (Options.ForceBinary)
        type = 2;
    ti.RadioButton(IDR_AUTO, 0, type);
    ti.RadioButton(IDR_ALWAYSTEXT, 1, type);
    ti.RadioButton(IDR_ALWAYSBINARY, 2, type);
    switch (type)
    {
    case 0:
        Options.ForceText = 0;
        Options.ForceBinary = 0;
        break;
    case 1:
        Options.ForceText = 1;
        Options.ForceBinary = 0;
        break;
    case 2:
        Options.ForceText = 0;
        Options.ForceBinary = 1;
        break;
    }
    // line ends
    BOOL select;
    if (ti.Type == ttDataToWindow)
    {
        int i;
        for (i = 0; i < 2; i++)
        {
            select = Options.EolConversion[i] & CTextFileReader::eolCRLF;
            ti.CheckBox(crlfIDs[i], select);
            select = Options.EolConversion[i] & CTextFileReader::eolCR;
            ti.CheckBox(crIDs[i], select);
            select = TRUE;
            ti.CheckBox(lfIDs[i], select);
            select = Options.EolConversion[i] & CTextFileReader::eolNULL;
            ti.CheckBox(nullIDs[i], select);
        }
    }
    else
    {
        int i;
        for (i = 0; i < 2; i++)
        {
            Options.EolConversion[i] = 0;
            ti.CheckBox(crlfIDs[i], select);
            if (select)
                Options.EolConversion[i] |= CTextFileReader::eolCRLF;
            ti.CheckBox(crIDs[i], select);
            if (select)
                Options.EolConversion[i] |= CTextFileReader::eolCR;
            // ti.CheckBox(IDC_LF + i, select);
            // if (select) Options.EolConversion[i] |= RF_LF;
            ti.CheckBox(nullIDs[i], select);
            if (select)
                Options.EolConversion[i] |= CTextFileReader::eolNULL;
        }
    }

    ti.CheckBox(IDC_NORMALIZATION_FORM, Options.NormalizationForm);
    if (!PNormalizeString)
        EnableWindow(GetDlgItem(HWindow, IDC_NORMALIZATION_FORM), FALSE);

    ti.CheckBox(IDC_USEINFUTURE, *SetDefault);

    if (ti.Type == ttDataFromWindow)
        *InOutOptions = Options;
    else
    {
        UpdateEncodingInfo();
        SalGUI->AttachButton(HWindow, IDB_LEFTENC, BTF_RIGHTARROW);
        SalGUI->AttachButton(HWindow, IDB_RIGHTENC, BTF_RIGHTARROW);
        NamedActions.Initialize(HWindow, L"advanced", LangStr(IDS_ACTION_PALETTE).c_str(), [this] {
            auto fields = sally::plugin_actions::DialogActionWindow::Controls(HWindow,
                {IDC_IGNOREALLSPACE, IDC_IGNORESPACECHANGE, IDC_IGNORECASE, IDR_AUTO, IDR_ALWAYSTEXT, IDR_ALWAYSBINARY,
                 IDC_CRLF1, IDC_CRLF2, IDC_CR1, IDC_CR2, IDC_NULL1, IDC_NULL2, IDC_NORMALIZATION_FORM, IDC_USEINFUTURE});
            sally::filecomp::AppendEncodingFields(fields, Options);
            fields.push_back({10020, sally::filecomp::DialogEncodingCatalog().Read()->Generation, {}}); return fields;
        });
        sally::filecomp::RefreshEncodingActions(HWindow, NamedActions);
    }
}

void CAdvancedOptionsDialog::UpdateEncodingInfo()
{
    /*  bool forceText = 
    SendDlgItemMessage(HWindow, IDR_ALWAYSTEXT, BM_GETCHECK, 0, 0) == BST_CHECKED;
  bool forceBinary = 
    SendDlgItemMessage(HWindow, IDR_ALWAYSBINARY, BM_GETCHECK, 0, 0) == BST_CHECKED;*/
    int f;
    for (f = 0; f < 2; ++f)
    {
        /*    if (!forceText && !forceBinary)
      wcscpy(buffer, LangStr(IDS_ENCMENU_AUTO).c_str());
    elif (forceBinary)
      buffer[0] = 0;
    else*/
        std::wstring description;
        BuildEncodingDescription(Options.Encoding[f], Options.Endians[f],
                                 Options.PerformASCII8InputEnc[f],
                                 Options.ASCII8InputEncTableName[f], description);
        SetDlgItemTextW(HWindow, IDE_LEFTENC + f, description.c_str());
    }
}

INT_PTR
CAdvancedOptionsDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    if (uMsg == WM_DESTROY) NamedActions.Window.Close();
    if (uMsg == WM_COMMAND)
    {
        if (NamedActions.Route(LOWORD(wParam))) return TRUE;
        if (ApplyEncodingChoice(Options, LOWORD(wParam), 62000))
        {
            SendDlgItemMessage(HWindow, IDR_AUTO, BM_SETCHECK, BST_UNCHECKED, 0);
            SendDlgItemMessage(HWindow, IDR_ALWAYSTEXT, BM_SETCHECK, BST_CHECKED, 0);
            SendDlgItemMessage(HWindow, IDR_ALWAYSBINARY, BM_SETCHECK, BST_UNCHECKED, 0);
            UpdateEncodingInfo(); return TRUE;
        }
    }
    switch (uMsg)
    {
    case WM_COMMAND:
    {
        switch (LOWORD(wParam))
        {
        case IDB_LEFTENC:
        case IDB_RIGHTENC:
        {
            RECT r;
            GetWindowRect(GetDlgItem(HWindow, LOWORD(wParam)), &r);
            // Accepted semantic execution owns the mode change. A rejected stale
            // menu request must not mutate these controls after Route returns.
            const auto selected = SelectConversion(r.right, r.top, HWindow, Options, LOWORD(wParam) == IDB_LEFTENC ? 0 : 1, &NamedActions, 62000);
            if (selected && !NamedActions.Window.Connected())
            {
                SendDlgItemMessage(HWindow, IDR_AUTO, BM_SETCHECK, BST_UNCHECKED, 0);
                SendDlgItemMessage(HWindow, IDR_ALWAYSTEXT, BM_SETCHECK, BST_CHECKED, 0);
                SendDlgItemMessage(HWindow, IDR_ALWAYSBINARY, BM_SETCHECK, BST_UNCHECKED, 0);
            }
            UpdateEncodingInfo();
            return TRUE;
        }
        case IDR_AUTO:
        case IDR_ALWAYSBINARY:
        case IDR_ALWAYSTEXT:
            if (HIWORD(wParam) == BN_CLICKED)
            {
                UpdateEncodingInfo();
            }
            break;
        }
    }
    }
    return CCommonDialog::DialogProc(uMsg, wParam, lParam);
}

// ****************************************************************************
//
// CPropPageDefaultOptions
//

CPropPageDefaultOptions::CPropPageDefaultOptions(CCompareOptions* options, DWORD* changeFlag)
    : CCommonPropSheetPage(NULL, HLanguage, IDD_CFGDEFOPTIONS, IDD_CFGDEFOPTIONS, PSP_HASHELP, NULL)
{
    CALL_STACK_MESSAGE_NONE
    InOutOptions = options;
    ChangeFlag = changeFlag;
    Options = *options;
    oldOptions = Options;
}

void CPropPageDefaultOptions::Transfer(CTransferInfo& ti)
{
    CALL_STACK_MESSAGE1("CPropPageDefaultOptions::Transfer()");

    // ignores
    ti.CheckBox(IDC_IGNOREALLSPACE, Options.IgnoreAllSpace);
    ti.CheckBox(IDC_IGNORESPACECHANGE, Options.IgnoreSpaceChange);
    //ti.CheckBox(IDC_IGNOREBLANKS, Options->IgnoreBlankLines);
    ti.CheckBox(IDC_IGNORECASE, Options.IgnoreCase);
    // file type
    int type = 0;
    if (Options.ForceText)
        type = 1;
    if (Options.ForceBinary)
        type = 2;
    ti.RadioButton(IDR_AUTO, 0, type);
    ti.RadioButton(IDR_ALWAYSTEXT, 1, type);
    ti.RadioButton(IDR_ALWAYSBINARY, 2, type);
    switch (type)
    {
    case 0:
        Options.ForceText = 0;
        Options.ForceBinary = 0;
        break;
    case 1:
        Options.ForceText = 1;
        Options.ForceBinary = 0;
        break;
    case 2:
        Options.ForceText = 0;
        Options.ForceBinary = 1;
        break;
    }
    ti.CheckBox(IDC_NORMALIZATION_FORM, Options.NormalizationForm);
    // line ends
    BOOL select;
    if (ti.Type == ttDataToWindow)
    {
        int i;
        for (i = 0; i < 2; i++)
        {
            select = Options.EolConversion[i] & CTextFileReader::eolCRLF;
            ti.CheckBox(crlfIDs[i], select);
            select = Options.EolConversion[i] & CTextFileReader::eolCR;
            ti.CheckBox(crIDs[i], select);
            select = TRUE;
            ti.CheckBox(lfIDs[i], select);
            select = Options.EolConversion[i] & CTextFileReader::eolNULL;
            ti.CheckBox(nullIDs[i], select);
        }
    }
    else
    {
        int i;
        for (i = 0; i < 2; i++)
        {
            Options.EolConversion[i] = 0;
            ti.CheckBox(crlfIDs[i], select);
            if (select)
                Options.EolConversion[i] |= CTextFileReader::eolCRLF;
            ti.CheckBox(crIDs[i], select);
            if (select)
                Options.EolConversion[i] |= CTextFileReader::eolCR;
            // ti.CheckBox(lfIDs[i], select);
            // if (select) Options->EolConversion[i] |= RF_LF;
            ti.CheckBox(nullIDs[i], select);
            if (select)
                Options.EolConversion[i] |= CTextFileReader::eolNULL;
        }
        if (!(Options == oldOptions))
            *ChangeFlag |= CC_DEFOPTIONS;
    }

    if (!PNormalizeString)
        EnableWindow(GetDlgItem(HWindow, IDC_NORMALIZATION_FORM), FALSE);

    if (ti.Type == ttDataFromWindow)
        *InOutOptions = Options;
    else
    {
        UpdateEncodingInfo();
        SalGUI->AttachButton(HWindow, IDB_LEFTENC, BTF_RIGHTARROW);
        SalGUI->AttachButton(HWindow, IDB_RIGHTENC, BTF_RIGHTARROW);
    }
}

void CPropPageDefaultOptions::UpdateEncodingInfo()
{
    int f;
    for (f = 0; f < 2; ++f)
    {
        std::wstring description;
        BuildEncodingDescription(Options.Encoding[f], Options.Endians[f],
                                 Options.PerformASCII8InputEnc[f],
                                 Options.ASCII8InputEncTableName[f], description);
        SetDlgItemTextW(HWindow, IDE_LEFTENC + f, description.c_str());
    }
}

INT_PTR
CPropPageDefaultOptions::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    if (uMsg == WM_COMMAND)
    {
        if (NamedActions && NamedActions->Route(LOWORD(wParam))) return TRUE;
        if (ApplyEncodingChoice(Options, LOWORD(wParam), 62100)) { UpdateEncodingInfo(); return TRUE; }
    }
    switch (uMsg)
    {
    case WM_COMMAND:
    {
        switch (LOWORD(wParam))
        {
        case IDB_LEFTENC:
        case IDB_RIGHTENC:
        {
            RECT r;
            GetWindowRect(GetDlgItem(HWindow, LOWORD(wParam)), &r);
            SelectConversion(r.right, r.top, HWindow, Options, LOWORD(wParam) == IDB_LEFTENC ? 0 : 1, NamedActions.get(), 62100);
            UpdateEncodingInfo();
            return TRUE;
        }
        }
    }
    }
    return CCommonPropSheetPage::DialogProc(uMsg, wParam, lParam);
}

sally::plugin_actions::ActionState::Fields CPropPageDefaultOptions::ActionFields() const
{
    auto fields = CCommonPropSheetPage::ActionFields();
    sally::filecomp::AppendEncodingFields(fields, Options);
    fields.push_back({10020, sally::filecomp::DialogEncodingCatalog().Read()->Generation, {}}); return fields;
}
