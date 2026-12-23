// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"

#include <string>

namespace sally::qt
{
// CFileErrorDlg (IDD_CANNOTOPEN): an operation's file that failed - the caption the case's
// (IDS_ERROROPENINGFILE, IDS_ERRORREADINGFILE, IDS_ERRORWRITINGFILE, IDS_ERRORCREATINGDIR), the name
// cut in its middle to its line (quoted when it begins or ends with a space), the system's error;
// Retry (the default), Skip, Skip All, Cancel - the dialog's result is the button's id (IDRETRY 4,
// IDB_SKIP 173, IDB_SKIPALL 174, IDCANCEL 2)
class QtFileErrorDialog final : public QtDialogHost
{
public:
    QtFileErrorDialog(const CLanguageCatalog& catalog, const std::wstring& caption, const std::wstring& file,
                      const std::wstring& error, wchar_t separator, const QtControlPainter& painter, QWidget* owner);

    // CCannotMoveDlg (IDD_CANNOTMOVE "Error Moving File", a folder's IDD_RENAMEDIR "Error Moving
    // Directory"): the source and the target, each cut in its middle, the system's error; the same
    // buttons
    QtFileErrorDialog(const CLanguageCatalog& catalog, bool folder, const std::wstring& source, const std::wstring& target,
                      const std::wstring& error, wchar_t separator, const QtControlPainter& painter, QWidget* owner);

    // CHiddenOrSystemDlg (IDD_SYSTEMORHIDDEN: "Confirm File Delete", the name, the question; Yes, All,
    // Skip, Skip All, Cancel - IDYES 6, IDB_ALL 185)
    struct SystemOrHidden
    {
    };
    QtFileErrorDialog(SystemOrHidden, const CLanguageCatalog& catalog, const std::wstring& caption, const std::wstring& file,
                      const std::wstring& question, wchar_t separator, const QtControlPainter& painter, QWidget* owner);

    // CFileErrorDlg on IDD_CANNOTOPENADS (a file time not read or not set): Retry, Ignore - a drop-down
    // button (BTF_DROPDOWN) whose menu adds Ignore All -, Skip, Skip All, Cancel
    struct Ignorable
    {
    };
    QtFileErrorDialog(Ignorable, const CLanguageCatalog& catalog, const std::wstring& caption, const std::wstring& file,
                      const std::wstring& error, wchar_t separator, const QtControlPainter& painter, QWidget* owner);

    // CErrorCopyingDirTimeDlg (IDD_CANNOTCOPYDIRTIME): a folder whose time could not be set (the
    // Copy dialog's "Preserve directory date and time") - its name cut in its middle, the system's
    // error; Ignore, Ignore All, Cancel
    struct DirTime
    {
    };
    QtFileErrorDialog(DirTime, const CLanguageCatalog& catalog, const std::wstring& folder, const std::wstring& error,
                      wchar_t separator, const QtControlPainter& painter, QWidget* owner);
    // CConfirmLinkTgtCopyDlg (IDD_CONFIRMLINKTGTCOPY, "Confirm Link Target Copy"): a link to a folder the copy
    // meets - its name cut in its middle (quoted if needed), its details (where it points); Yes, All, Skip, Skip
    // All, Cancel
    struct LinkTarget
    {
    };
    QtFileErrorDialog(LinkTarget, const CLanguageCatalog& catalog, const std::wstring& link, const std::wstring& details,
                      wchar_t separator, const QtControlPainter& painter, QWidget* owner);
    // DialogError of a plugin (the SDK's buttons): IDD_ERROR3 (OK), IDD_CREATEDIRERR (Retry, Cancel), IDD_ERROR2
    // (Skip, Skip All, Cancel) or IDD_CANNOTOPEN (Retry, Skip, Skip All, Cancel), with the caption, the name and
    // the error as the main constructor's
    struct Buttons
    {
        std::uint32_t templateId;
    };
    QtFileErrorDialog(Buttons buttons, const CLanguageCatalog& catalog, const std::wstring& caption, const std::wstring& file,
                      const std::wstring& error, wchar_t separator, const QtControlPainter& painter, QWidget* owner);
    // CConfirmADSLossDlg (IDD_CONFIRMADSLOSS): a file or folder whose alternate data streams the target cannot hold, and
    // their names; Yes, All, Skip, Skip All, Cancel
    struct StreamsLost
    {
        bool isFile;
        bool isMove;
    };
    QtFileErrorDialog(StreamsLost kind, const CLanguageCatalog& catalog, const std::wstring& file, const std::wstring& streams,
                      wchar_t separator, const QtControlPainter& painter, QWidget* owner);
    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    static const SalLangDialog* MoveTemplate(const CLanguageCatalog& catalog, bool folder);

protected:
    void Command(std::uint32_t id) override;
};
}
