// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"
#include "common/PaneFileList.h"

#include <functional>
#include <string>
#include <vector>

namespace sally::qt
{
struct QtMenuPopupRow;

struct QtFileListContext
{
    std::function<void(const std::wstring& title, const std::wstring& text)> showError; // gPrompter->ShowError
    // gPrompter->AskYesNo, its answer (true: Yes) given later
    std::function<void(const std::wstring& title, const std::wstring& text, std::function<void(bool yes)> answered)> askYesNo;
    std::function<void(const QPoint& screenAt, const std::wstring& text)> showHint; // the line hints
    // TrackExecuteMenu: the rows right of the button (in the screen), 'chosen' once with the row's id or 0
    std::function<void(const std::vector<QtMenuPopupRow>& rows, const QRect& button, std::function<void(unsigned)> chosen)> openMenu;
    // SalGetFullNameW against the active panel's disk folder: the full name, else the error's text id
    std::function<bool(std::wstring& name, std::uint32_t& errorTextId)> fullName;
    std::function<DWORD(const std::wstring& path)> attributes; // GetFileAttributes (INVALID_FILE_ATTRIBUTES: none)
    // BrowseFileName: the Save As box from 'name' ("All files (*.*)"), 'chosen' with the full name picked
    std::function<void(const std::wstring& name, std::function<void(const std::wstring&)> chosen)> browse;
};

// CFileListDialog (IDD_FILELIST, "Make File List"): Line (the history's 15 in its list, the first the
// current one; the arrow button's variables menu, the line hints), Destination (Clipboard, Internal Viewer,
// File: with its name, "..." and Append to file, enabled only with File). OK checks the Line's syntax
// (the faulty part selected) and, with File, the name: complete, not empty, not a folder, an existing
// file replaced only after Yes; then the Line goes to the front of the history.
class QtFileListDialog final : public QtDialogHost
{
public:
    QtFileListDialog(const CLanguageCatalog& catalog, const PaneFileListKept& kept, QtFileListContext context,
                     const QtControlPainter& painter, QWidget* owner);
    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    const PaneFileListKept& Kept() const { return kept_; }

protected:
    void Command(std::uint32_t id) override;
    void Clicked(std::uint32_t id) override;
    bool Validate() override;
    void TransferFromControls() override;

private:
    void EnableControls();
    bool Checked(std::uint32_t id) const;
    std::wstring String(std::uint32_t id) const;
    void VariablesMenu();

    const CLanguageCatalog& catalog_;
    PaneFileListKept kept_;
    QtFileListContext context_;
    bool replaceAsked_ = false; // the replace question answered Yes: OK goes through
};
}
