// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#include "QtImportConfigDialog.h"
#include "QtDialogControls.h"
#include "QtDialogHost.h"
#include "../controls/QtControlPainter.h"
#include "../../registry_names.h"
#include "lang/lang.rh"

#include <cwctype>

namespace sally::qt
{

namespace
{
const wchar_t* const kRoots[] = {SAL_REG_CONFIGURATION_ROOTS};
const wchar_t* const kVersions[] = {SAL_REG_CONFIGURATION_VERSIONS};

bool Contains(const std::wstring& text, const std::wstring& part)
{
    auto lower = [](std::wstring s) {
        for (wchar_t& c : s)
            c = static_cast<wchar_t>(std::towlower(c));
        return s;
    };
    return lower(text).find(lower(part)) != std::wstring::npos;
}

// native's names: "Sally", "Open Salamander", "Altap Salamander" or the old "Servant Salamander", then the version
std::wstring ConfigurationName(int index)
{
    const std::wstring root = kRoots[index];
    const wchar_t* product = Contains(root, L"Sally")              ? L"Sally"
                             : Contains(root, L"Open Salamander")  ? L"Open Salamander"
                             : Contains(root, L"Altap Salamander") ? L"Altap Salamander"
                                                                   : L"Servant Salamander";
    return std::wstring(product) + L" " + kVersions[index];
}

// the template's SysListView32 is replaced by Sally's list view (the host makes no list view by itself)
class WelcomeDialog final : public QtDialogHost
{
public:
    explicit WelcomeDialog(const SalLangDialog& dialog) : QtDialogHost(dialog, QtControls(), nullptr)
    {
        list_ = ReplaceControl<QtDialogListView>(IDC_REMOVECONFIG);
    }
    QtDialogListView* List() const { return list_; }

private:
    QtDialogListView* list_ = nullptr;
};
} // namespace

bool QtImportConfigDialog::Run(const CLanguageCatalog& catalog, const std::wstring& version,
                               const std::wstring& defaultEntry, const std::vector<int>& offered, int& load,
                               std::vector<int>& remove)
{
    const SalLangDialog* dialog = catalog.FindDialog(IDD_IMPORTCONFIG);
    if (dialog == nullptr)
        return false;
    WelcomeDialog host(*dialog);
    // CAPTION: Welcome to %s, the version filled in
    std::wstring caption = host.windowTitle().toStdWString();
    const size_t at = caption.find(L"%s");
    if (at != std::wstring::npos)
        caption.replace(at, 2, version);
    host.setWindowTitle(QString::fromStdWString(caption));
    std::vector<std::wstring> names;
    for (const int index : offered)
        names.push_back(ConfigurationName(index));
    // Import old configuration: "Do not import, start with default configuration", then the found ones, the newest
    // preselected
    if (auto* combo = dynamic_cast<QtDialogListCombo*>(host.Control(IDC_IMPORTCONFIG)))
    {
        std::vector<std::wstring> items{defaultEntry};
        items.insert(items.end(), names.begin(), names.end());
        combo->SetItems(items);
        combo->SetSelected(names.empty() ? 0 : 1);
    }
    // Remove old configurations: the same, each with a check box, none checked, the first focused
    QtDialogListView* list = host.List();
    if (list != nullptr)
    {
        list->SetNoColumnHeader(true); // the template's LVS_NOCOLUMNHEADER
        list->SetShowSelectionAlways(false); // the template has no LVS_SHOWSELALWAYS
        list->SetCheckBoxes(true);
        list->InsertColumn(std::wstring(), false);
        list->SetItemCount(static_cast<int>(names.size()));
        list->SetDisplayInfo([names](int item, int) { return names[static_cast<size_t>(item)]; }, nullptr);
        int widest = 0;
        for (const std::wstring& name : names)
            widest = std::max(widest, list->StringWidth(name));
        list->SetColumnWidth(0, widest + 24); // LVSCW_AUTOSIZE: the text and the check box
        if (!names.empty())
            list->SetItemState(0, true, true);
    }
    if (host.Execute() != 1) // IDOK: Start; Exit (IDCANCEL, or Esc) ends Sally
        return false;
    load = -1;
    if (auto* combo = dynamic_cast<QtDialogListCombo*>(host.Control(IDC_IMPORTCONFIG)))
        if (combo->Selected() > 0 && static_cast<size_t>(combo->Selected()) <= offered.size())
            load = offered[static_cast<size_t>(combo->Selected() - 1)]; // the first item is "do not import"
    remove.clear();
    if (list != nullptr)
        for (size_t i = 0; i < offered.size(); i++)
            if (list->ItemChecked(static_cast<int>(i)))
                remove.push_back(offered[i]);
    return true;
}

} // namespace sally::qt
