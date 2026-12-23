// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"

#include <functional>
#include <string>

namespace sally::qt
{
// What Choose Files to Compare needs from its caller
struct QtCompareArgsDialogContext
{
    // gPrompter->ShowError: the error box over the dialog
    std::function<void(const std::wstring& title, const std::wstring& text)> showError;
    // "..." (BrowseCommand for files, GetTargetDirectoryW for folders): opened from the box's text, 'chosen'
    // with the name once one is picked (not called on a cancel)
    std::function<void(bool files, const std::wstring& text, std::function<void(const std::wstring&)> chosen)> browse;
    // the "how to revert" link's tooltip at a screen point (IDS_UMCCONFIRMHOWTOREV)
    std::function<void(const QPoint&, const std::wstring&)> showHint;
};

// CCompareArgsDlg (IDD_USERMENUCOMPAREARGS, "Choose Files to Compare"; for folders "Choose Directories to
// Compare" with its two labels): the two names a user-menu item hands to a comparison program, each with
// its "..." button; "Do not display this dialog if you have both names to compare", the reverse of
// Configuration.CnfrmShowNamesToCompare, with its "how to revert" link. OK refuses an empty name (the error,
// then that box); the names are not checked otherwise.
class QtCompareArgsDialog final : public QtDialogHost
{
public:
    QtCompareArgsDialog(const CLanguageCatalog& catalog, bool comparingFiles, const std::wstring& name1,
                        const std::wstring& name2, bool showNames, QtCompareArgsDialogContext context,
                        const QtControlPainter& painter, QWidget* owner);

    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    // after OK: the names as edited, and CnfrmShowNamesToCompare (the check box's reverse)
    const std::wstring& Name1() const { return name1_; }
    const std::wstring& Name2() const { return name2_; }
    bool ShowNames() const { return showNames_; }

protected:
    void Command(std::uint32_t id) override;
    bool Validate() override;
    void TransferFromControls() override;

private:
    std::wstring String(std::uint32_t id) const;

    const CLanguageCatalog& catalog_;
    QtCompareArgsDialogContext context_;
    bool comparingFiles_;
    std::wstring name1_, name2_;
    bool showNames_;
};
}
