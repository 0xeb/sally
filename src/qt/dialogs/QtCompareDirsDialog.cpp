// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtCompareDirsDialog.h"
#include "QtDialogControls.h"

#include "common/text/MaskGroup.h"
#include "lang/lang.rh"
#include "texts.rh2"

namespace sally::qt
{
namespace
{
constexpr std::uint32_t IdOk = 1, IdCancel = 2, IdHelp = 9;

// DisplayMore's controls, hidden while the dialog is collapsed
constexpr std::uint32_t MoreIds[] = {IDC_COMPARE_SUBDIRS_ATTR,     IDC_COMPARE_SUBDIRS_ATTR_DESCR, IDC_COMPARE_ONE_PANEL_DIRS,
                                     IDC_COMPARE_MORE_OPTIONS,     IDC_COMPARE_MORE_OPTIONS_SEP,   IDC_COMPARE_IGNORE_FILES,
                                     IDE_COMPARE_IGNORE_FILES,     IDC_COMPARE_IGNORE_DIRS,        IDE_COMPARE_IGNORE_DIRS,
                                     IDC_FILEMASK_HINT};
}

const SalLangDialog* QtCompareDirsDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_COMPAREDIRS);
}

QtCompareDirsDialog::QtCompareDirsDialog(const CLanguageCatalog& catalog, const QtCompareDirsOptions& options,
                                         const QtCompareDirsEnabled& enabled, QtCompareDirsContext context,
                                         const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner), catalog_(catalog), options_(options), enabled_(enabled),
      context_(std::move(context))
{
    // WM_INITDIALOG: More a Sally button (BTF_MORE | BTF_CHECKBOX, pressed), the spacer measured, the
    // mask hints link; collapsed unless the more options were shown last time
    if (auto* more = dynamic_cast<QtDialogPushButton*>(Control(IDC_MORE)))
    {
        more->SetSallyButton(QtDialogPushButton::SallyMore | QtDialogPushButton::SallyCheckBox);
        more->SetChecked(true);
    }
    if (const QtDialogControl* spacer = Control(IDC_CM_SPACER))
        spacerHeight_ = spacer->Rect().height();
    if (auto* link = dynamic_cast<QtDialogLink*>(Control(IDC_FILEMASK_HINT)))
    {
        const std::wstring hint = String(IDS_MASKS_HINT);
        auto show = context_.showHint;
        link->SetHint([show, hint](const QPoint& at) {
            if (show)
                show(at, hint);
        }, hint);
    }
    PaneCompareDirsHideMore(options_);
    if (!options_.moreOptions)
        DisplayMore(false);
    // Transfer, ttDataToWindow: a disabled criterion's box left unchecked
    if (enabled_.bySize)
        SetChecked(IDC_COMPARE_BYSIZE, options_.bySize);
    if (enabled_.byTime)
        SetChecked(IDC_COMPARE_BYTIME, options_.byTime);
    if (enabled_.byAttrs)
        SetChecked(IDC_COMPARE_BYATTR, options_.byAttr);
    if (enabled_.byContent)
        SetChecked(IDC_COMPARE_BYCONTENT, options_.byContent);
    if (enabled_.subdirs)
    {
        SetChecked(IDC_COMPARE_SUBDIRS, options_.subdirs);
        if (enabled_.subdirsAttr)
            SetChecked(IDC_COMPARE_SUBDIRS_ATTR, options_.subdirsAttr);
    }
    SetChecked(IDC_COMPARE_ONE_PANEL_DIRS, options_.onePanelDirs);
    SetChecked(IDC_COMPARE_IGNORE_FILES, options_.ignoreFiles);
    SetChecked(IDC_COMPARE_IGNORE_DIRS, options_.ignoreDirs);
    if (QtDialogControl* edit = Control(IDE_COMPARE_IGNORE_FILES))
        edit->SetText(options_.ignoreFilesMasks);
    if (QtDialogControl* edit = Control(IDE_COMPARE_IGNORE_DIRS))
        edit->SetText(options_.ignoreDirsMasks);
    EnableControls();
}

std::wstring QtCompareDirsDialog::String(std::uint32_t id) const
{
    std::wstring s;
    catalog_.FindString(id, s);
    return s;
}

bool QtCompareDirsDialog::Checked(std::uint32_t id) const
{
    const auto* check = dynamic_cast<const QtDialogCheck*>(Control(id));
    return check != nullptr && check->Checked();
}

void QtCompareDirsDialog::SetChecked(std::uint32_t id, bool checked)
{
    if (auto* check = dynamic_cast<QtDialogCheck*>(Control(id)))
        check->SetChecked(checked);
}

void QtCompareDirsDialog::EnableControls()
{
    auto enable = [this](std::uint32_t id, bool on) {
        if (QtDialogControl* c = Control(id))
            c->SetEnabled(on);
    };
    enable(IDC_COMPARE_BYSIZE, enabled_.bySize);
    enable(IDC_COMPARE_BYTIME, enabled_.byTime);
    enable(IDC_COMPARE_BYATTR, enabled_.byAttrs);
    enable(IDC_COMPARE_BYCONTENT, enabled_.byContent);
    enable(IDC_COMPARE_SUBDIRS, enabled_.subdirs);
    const bool subdirs = enabled_.subdirsAttr && enabled_.subdirs && Checked(IDC_COMPARE_SUBDIRS);
    enable(IDC_COMPARE_ONE_PANEL_DIRS, !subdirs);
    if (subdirs)
        SetChecked(IDC_COMPARE_ONE_PANEL_DIRS, false);
    enable(IDC_COMPARE_SUBDIRS_ATTR, subdirs);
    if (!subdirs)
        SetChecked(IDC_COMPARE_SUBDIRS_ATTR, false);
    enable(IDE_COMPARE_IGNORE_FILES, Checked(IDC_COMPARE_IGNORE_FILES));
    const bool onePanelDirs = Checked(IDC_COMPARE_ONE_PANEL_DIRS);
    enable(IDC_COMPARE_IGNORE_DIRS, subdirs || onePanelDirs);
    if (!subdirs && !onePanelDirs)
        SetChecked(IDC_COMPARE_IGNORE_DIRS, false);
    enable(IDE_COMPARE_IGNORE_DIRS, Checked(IDC_COMPARE_IGNORE_DIRS));
}

void QtCompareDirsDialog::DisplayMore(bool more)
{
    // the part's controls hidden (out of the tab order; a focused one: the focus to OK), the window
    // shorter by the spacer, the buttons and their line moved; collapsed: its four boxes cleared
    const int focus = FocusIndex();
    for (std::uint32_t id : MoreIds)
    {
        QtDialogControl* control = Control(id);
        if (control == nullptr)
            continue;
        if (!more && focus >= 0 && static_cast<size_t>(focus) < ControlCount() && ControlAtIndex(static_cast<size_t>(focus)) == control)
            SetFocusToId(IdOk);
        control->SetVisible(more);
    }
    if (more != expanded_)
    {
        const int offset = more ? spacerHeight_ : -spacerHeight_;
        for (std::uint32_t id : {static_cast<std::uint32_t>(IDC_COMPARE_BUTTONS_SEP), IdOk, IdCancel, static_cast<std::uint32_t>(IDC_MORE), IdHelp})
            OffsetControl(id, offset);
        SetClientHeight(ClientHeight() + offset);
    }
    if (auto* button = dynamic_cast<QtDialogPushButton*>(Control(IDC_MORE)))
        button->SetChecked(more);
    if (!more)
        for (std::uint32_t id : {IDC_COMPARE_SUBDIRS_ATTR, IDC_COMPARE_ONE_PANEL_DIRS, IDC_COMPARE_IGNORE_FILES, IDC_COMPARE_IGNORE_DIRS})
            SetChecked(id, false);
    expanded_ = more;
    Repaint();
}

void QtCompareDirsDialog::Command(std::uint32_t id)
{
    if (id == IDC_MORE)
    {
        DisplayMore(!expanded_);
        EnableControls();
        Repaint();
        return;
    }
    QtDialogHost::Command(id);
}

void QtCompareDirsDialog::Clicked(std::uint32_t id)
{
    // BN_CLICKED: a box of the More part expands a collapsed dialog; the controls enabled again; a
    // checked ignore box moves the focus to its mask (WM_NEXTDLGCTL)
    if (!expanded_ && (id == IDC_COMPARE_IGNORE_FILES || id == IDC_COMPARE_IGNORE_DIRS || id == IDC_COMPARE_ONE_PANEL_DIRS ||
                       id == IDC_COMPARE_SUBDIRS_ATTR))
        DisplayMore(true);
    EnableControls();
    if (id == IDC_COMPARE_IGNORE_FILES && Checked(IDC_COMPARE_IGNORE_FILES))
        SetFocusToId(IDE_COMPARE_IGNORE_FILES);
    if (id == IDC_COMPARE_IGNORE_DIRS && Checked(IDC_COMPARE_IGNORE_DIRS))
        SetFocusToId(IDE_COMPARE_IGNORE_DIRS);
    Repaint();
}

bool QtCompareDirsDialog::ValidateMask(std::uint32_t box, std::uint32_t edit)
{
    // ValidateMask: a checked box's masks parsed; wrong: the error, the mask focused with the bad
    // character selected
    if (!Checked(box))
        return true;
    auto* mask = dynamic_cast<QtDialogEdit*>(Control(edit));
    MaskGroup masks;
    int errorPos = 0;
    if (mask == nullptr || masks.Prepare(mask->Text(), false, errorPos))
        return true;
    if (context_.showError)
        context_.showError(String(IDS_ERRORTITLE), String(IDS_INCORRECTSYNTAX));
    SetFocusToId(edit);
    mask->SetEditSelection(errorPos, errorPos + 1);
    return false;
}

bool QtCompareDirsDialog::Validate()
{
    return ValidateMask(IDC_COMPARE_IGNORE_FILES, IDE_COMPARE_IGNORE_FILES) &&
           ValidateMask(IDC_COMPARE_IGNORE_DIRS, IDE_COMPARE_IGNORE_DIRS);
}

void QtCompareDirsDialog::TransferFromControls()
{
    // Transfer, ttDataFromWindow: the enabled criteria's boxes, the more options, the masks' texts
    if (enabled_.bySize)
        options_.bySize = Checked(IDC_COMPARE_BYSIZE);
    if (enabled_.byTime)
        options_.byTime = Checked(IDC_COMPARE_BYTIME);
    if (enabled_.byAttrs)
        options_.byAttr = Checked(IDC_COMPARE_BYATTR);
    if (enabled_.byContent)
        options_.byContent = Checked(IDC_COMPARE_BYCONTENT);
    if (enabled_.subdirs)
    {
        options_.subdirs = Checked(IDC_COMPARE_SUBDIRS);
        if (enabled_.subdirsAttr)
            options_.subdirsAttr = Checked(IDC_COMPARE_SUBDIRS_ATTR);
    }
    options_.onePanelDirs = Checked(IDC_COMPARE_ONE_PANEL_DIRS);
    options_.ignoreFiles = Checked(IDC_COMPARE_IGNORE_FILES);
    if (enabled_.subdirs || options_.onePanelDirs)
        options_.ignoreDirs = Checked(IDC_COMPARE_IGNORE_DIRS);
    if (const QtDialogControl* edit = Control(IDE_COMPARE_IGNORE_FILES))
        options_.ignoreFilesMasks = edit->Text();
    if (const QtDialogControl* edit = Control(IDE_COMPARE_IGNORE_DIRS))
        options_.ignoreDirsMasks = edit->Text();
    options_.moreOptions = expanded_;
    PaneCompareDirsHideMore(options_);
}
}
