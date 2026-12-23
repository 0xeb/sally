// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtCopyMoveDialog.h"
#include "QtAdvancedOptionsDialog.h"
#include "QtDialogControls.h"
#include "common/ChangeDirectoryPath.h"
#include "common/HistoryList.h"
#include "common/SpeedLimit.h"
#include "common/ui/IconPixels.h"
#include "common/ui/StaticTextFit.h"
#include "../platform/QtPlatformServices.h"
#include "lang/lang.rh"
#include "texts.rh2"

#include <QFile>
#include <QPointer>
#include <QTimer>

namespace sally::qt
{
namespace
{
constexpr std::uint32_t IdOk = 1, IdCancel = 2, IdHelp = 9;

// the options' controls, hidden while the dialog is collapsed (DisplayMore's list)
constexpr std::uint32_t OptionIds[] = {IDC_CM_NEWER, IDC_CM_STARTONIDLE, IDC_CM_SPEEDLIMIT, IDE_CM_SPEEDLIMIT,
                                       IDC_CM_SPEEDLIMITUNITS, IDC_CM_SECURITY, IDC_CM_COPYATTRS, IDC_CM_DIRTIME,
                                       IDC_CM_IGNADS, IDC_CM_EMPTY, IDC_CM_NAMED_MASK, IDC_CM_NAMED, IDC_FILEMASK_HINT,
                                       IDC_CM_ADVANCED, IDC_CM_ADVANCED_INFO, IDC_CM_SEPARATOR};

// the checkboxes whose click expands a collapsed dialog (WM_COMMAND's BN_CLICKED list)
constexpr std::uint32_t ExpandingIds[] = {IDC_CM_STARTONIDLE, IDC_CM_NEWER, IDC_CM_SPEEDLIMIT, IDC_CM_COPYATTRS, IDC_CM_SECURITY,
                                          IDC_CM_DIRTIME, IDC_CM_IGNADS, IDC_CM_EMPTY, IDC_CM_NAMED, IDC_CM_ADVANCED};

DialogControlLayout* Item(DialogLayout& layout, std::uint32_t id)
{
    for (DialogControlLayout& item : layout.controls)
        if (item.control != nullptr && item.control->Id == id)
            return &item;
    return nullptr;
}

// IDI_DIRECTORY: the 32 x 32 frame LoadIcon gives the button
const SalIconPixels& DirectoryIcon()
{
    static SalIconPixels icon;
    if (!icon.IsValid())
    {
        QFile file(":/sally/directory");
        if (file.open(QIODevice::ReadOnly))
        {
            const QByteArray data = file.readAll();
            ReadIcoFrame(reinterpret_cast<const unsigned char*>(data.constData()), static_cast<size_t>(data.size()), 32, icon);
        }
    }
    return icon;
}
}

const SalLangDialog* QtCopyMoveDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_COPYMOVEMOREDIALOG);
}

QtCopyMoveDialog::QtCopyMoveDialog(const CLanguageCatalog& catalog, const std::wstring& title, const std::wstring& subject,
                                   const std::wstring& name, const std::wstring& target, std::vector<std::wstring>& history,
                                   QtCopyMoveOptionsContext context, const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner,
                   [](DialogLayout& layout, const QtGdiText&, const DialogBaseUnits&) {
                       // ChangeToIconButton: the browse button as high as the combo before it, at its top
                       const DialogControlLayout* combo = Item(layout, IDE_PATH);
                       if (DialogControlLayout* browse = Item(layout, IDB_BROWSE); browse != nullptr && combo != nullptr)
                       {
                           browse->rect.y = combo->rect.y;
                           browse->rect.cy = combo->rect.cy;
                       }
                   }),
      catalog_(catalog), value_(target), history_(history), context_(std::move(context))
{
    setWindowTitle(QString::fromStdWString(title));
    if (auto* subjectControl = Control(IDS_SUBJECT))
    {
        // CTruncatedString: the inserted name shortened with "..." to fit the static
        const auto insertion = subject.find(L"%s");
        std::wstring text = subject;
        if (insertion != std::wstring::npos)
        {
            text.replace(insertion, 2, name);
            const auto widths = Text().CumulativeWidths(text);
            text = StaticTextInsertionEllipsis(text, static_cast<int>(insertion), static_cast<int>(name.size()), widths.data(),
                                               widths.empty() ? 0 : widths.back(), subjectControl->Rect().width(),
                                               Text().PlainWidth(L"..."));
            text = StaticTextEscapeInsertion(std::move(text), insertion, subject.size() - 2); // no SS_NOPREFIX
        }
        subjectControl->SetText(text);
    }
    if (auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDE_PATH)))
    {
        combo->SetPathOrder(true); // the target: right-to-left folders in path order
        std::vector<std::wstring> rows;
        for (const auto& entry : history_)
            if (!entry.empty())
                rows.push_back(entry);
        combo->SetItems(std::move(rows));
        combo->SetText(value_);
    }
    if (auto* browse = dynamic_cast<QtDialogPushButton*>(Control(IDB_BROWSE)))
        browse->SetSallyButton(QtDialogPushButton::SallyRightArrow, &DirectoryIcon());
    // WM_INITDIALOG: the permissions' and the streams' boxes by the source volume, the Options
    // button (BTF_MORE | BTF_CHECKBOX, pressed: the dialog is at its full size), the masks' hint
    // link; the spacer measured, the dialog collapsed while the options hold their defaults
    if (QtDialogControl* security = Control(IDC_CM_SECURITY))
        security->SetEnabled(context_.havePermissions);
    if (QtDialogControl* ads = Control(IDC_CM_IGNADS))
        ads->SetEnabled(context_.supportsADS);
    if (auto* more = dynamic_cast<QtDialogPushButton*>(Control(IDC_MORE)))
        more->SetDropDown([this](const QRect& button, bool keyboard) { DropMenu(button, keyboard); });
    SetOptionsButtonState(true);
    if (auto* link = dynamic_cast<QtDialogLink*>(Control(IDC_FILEMASK_HINT)))
    {
        const std::wstring hint = String(IDS_MASKS_HINT);
        auto show = context_.showHint;
        link->SetHint([show, hint](const QPoint& at) {
            if (show)
                show(at, hint);
        }, hint);
    }
    if (const QtDialogControl* spacer = Control(IDC_CM_SPACER))
        spacerHeight_ = spacer->Rect().height();
    if (!context_.options.IsDirty())
        DisplayMore(false, true);
    TransferCriteriaToWindow(); // CCommonDialog's TransferData(ttDataToWindow)
}

std::wstring QtCopyMoveDialog::String(std::uint32_t id) const
{
    std::wstring s;
    catalog_.FindString(id, s);
    return s;
}

bool QtCopyMoveDialog::Checked(std::uint32_t id) const
{
    const auto* check = dynamic_cast<const QtDialogCheck*>(Control(id));
    return check != nullptr && check->Checked();
}

void QtCopyMoveDialog::SetChecked(std::uint32_t id, bool checked)
{
    if (auto* check = dynamic_cast<QtDialogCheck*>(Control(id)))
        check->SetChecked(checked);
}

void QtCopyMoveDialog::SetOptionsButtonState(bool more)
{
    // pressed while the options show; then it is not MORE but DROPDOWN (and back)
    if (auto* button = dynamic_cast<QtDialogPushButton*>(Control(IDC_MORE)))
    {
        button->SetSallyButton((more ? QtDialogPushButton::SallyDropDown : QtDialogPushButton::SallyMore) |
                               QtDialogPushButton::SallyCheckBox);
        button->SetChecked(more);
    }
}

void QtCopyMoveDialog::DisplayMore(bool more, bool fast)
{
    // the hidden controls hidden (out of the tab order), the window shorter by the spacer, the
    // buttons moved with it; a focused control hidden: the focus to the target, OK the default
    const int height = Layout().clientHeight + (more == expanded_ ? 0 : more ? spacerHeight_ : -spacerHeight_);
    const int focus = FocusIndex();
    for (std::uint32_t id : OptionIds)
    {
        QtDialogControl* control = Control(id);
        if (control == nullptr)
            continue;
        if (!more && focus >= 0 && focus < static_cast<int>(Layout().controls.size()) && Layout().controls[focus].control != nullptr &&
            Layout().controls[focus].control->Id == id)
            SetFocusToId(IDE_PATH);
        control->SetVisible(more);
    }
    if (more != expanded_)
    {
        const int offset = more ? spacerHeight_ : -spacerHeight_;
        for (std::uint32_t id : {IdOk, IdCancel, static_cast<std::uint32_t>(IDC_MORE), IdHelp})
            OffsetControl(id, offset);
        SetClientHeight(height);
    }
    SetOptionsButtonState(more);
    if (!more && !fast) // fast: the controls hold the defaults already
    {
        context_.options.Reset();
        TransferCriteriaToWindow();
    }
    expanded_ = more;
    Repaint();
}

void QtCopyMoveDialog::EnableControls()
{
    if (QtDialogControl* mask = Control(IDC_CM_NAMED_MASK))
        mask->SetEnabled(Checked(IDC_CM_NAMED));
    const bool speedLimit = Checked(IDC_CM_SPEEDLIMIT);
    if (QtDialogControl* edit = Control(IDE_CM_SPEEDLIMIT))
        edit->SetEnabled(speedLimit);
    if (QtDialogControl* units = Control(IDC_CM_SPEEDLIMITUNITS))
        units->SetEnabled(speedLimit);
}

void QtCopyMoveDialog::UpdateAdvancedText()
{
    // the Advanced Options' description (GetAdvancedDescription): "None", and disabled, while they
    // hold their defaults
    if (QtDialogControl* advanced = Control(IDC_CM_ADVANCED_INFO))
    {
        BOOL dirty = FALSE;
        const SalFilterCriteriaTexts texts{String(IDS_FFA_OPTIONS), String(IDS_FFA_ATTRIBUTES), String(IDS_FFA_SIZE),
                                           String(IDS_FFA_DATE),    String(IDS_FFA_TIME),       String(IDS_FFA_NONE)};
        advanced->SetText(context_.options.criteria.Description(texts, dirty));
        advanced->SetEnabled(dirty != FALSE);
    }
}

void QtCopyMoveDialog::TransferCriteriaToWindow()
{
    // TransferCriteriaControls, ttDataToWindow: the boxes, the masks, the speed limit's number in its
    // largest unit (the criteria's limit when it is on, else the one used last), the units' list
    const PaneCopyOptions& o = context_.options;
    SetChecked(IDC_CM_NEWER, o.overwriteOlder);
    SetChecked(IDC_CM_STARTONIDLE, o.startOnIdle);
    SetChecked(IDC_CM_SECURITY, o.copySecurity);
    SetChecked(IDC_CM_COPYATTRS, o.copyAttrs);
    SetChecked(IDC_CM_DIRTIME, o.preserveDirTime);
    SetChecked(IDC_CM_IGNADS, o.ignoreADS);
    SetChecked(IDC_CM_EMPTY, o.skipEmptyDirs);
    SetChecked(IDC_CM_NAMED, o.useMasks);
    SetChecked(IDC_CM_SPEEDLIMIT, o.useSpeedLimit);
    if (QtDialogControl* mask = Control(IDC_CM_NAMED_MASK))
        mask->SetText(o.masks);
    DWORD number = 0;
    int units = 0;
    SalSpeedLimitToText(o.useSpeedLimit ? o.speedLimit : context_.lastUsedSpeedLimit, number, units);
    if (auto* list = dynamic_cast<QtDialogListCombo*>(Control(IDC_CM_SPEEDLIMITUNITS)))
    {
        list->SetItems({String(IDS_SPEED_B_per_s), String(IDS_SPEED_KB_per_s), String(IDS_SPEED_MB_per_s), String(IDS_SPEED_GB_per_s)});
        list->SetSelected(units);
    }
    if (QtDialogControl* edit = Control(IDE_CM_SPEEDLIMIT))
        edit->SetText(std::to_wstring(number)); // EM_LIMITTEXT 19
    UpdateAdvancedText();
    EnableControls();
}

void QtCopyMoveDialog::CriteriaFromWindow()
{
    // TransferCriteriaControls, ttDataFromWindow: the boxes, the masks prepared (wrong ones: off),
    // the speed limit read (wrong: off; right: the one used last)
    PaneCopyOptions& o = context_.options;
    o.overwriteOlder = Checked(IDC_CM_NEWER);
    o.startOnIdle = Checked(IDC_CM_STARTONIDLE);
    o.copySecurity = Checked(IDC_CM_SECURITY);
    o.copyAttrs = Checked(IDC_CM_COPYATTRS);
    o.preserveDirTime = Checked(IDC_CM_DIRTIME);
    o.ignoreADS = Checked(IDC_CM_IGNADS);
    o.skipEmptyDirs = Checked(IDC_CM_EMPTY);
    o.useMasks = Checked(IDC_CM_NAMED);
    o.useSpeedLimit = Checked(IDC_CM_SPEEDLIMIT);
    if (const QtDialogControl* mask = Control(IDC_CM_NAMED_MASK))
        o.masks = mask->Text();
    MaskGroup masks;
    int errorPos = 0;
    if (!masks.Prepare(o.masks, false, errorPos))
        o.useMasks = false;
    BOOL dirty = FALSE; // GetAdvancedDescription(UseAdvanced): on while any is set
    const SalFilterCriteriaTexts texts{String(IDS_FFA_OPTIONS), String(IDS_FFA_ATTRIBUTES), String(IDS_FFA_SIZE),
                                       String(IDS_FFA_DATE),    String(IDS_FFA_TIME),       String(IDS_FFA_NONE)};
    o.criteria.Description(texts, dirty);
    o.useAdvanced = dirty != FALSE;
    if (o.useSpeedLimit)
    {
        const auto* list = dynamic_cast<const QtDialogListCombo*>(Control(IDC_CM_SPEEDLIMITUNITS));
        const QtDialogControl* edit = Control(IDE_CM_SPEEDLIMIT);
        DWORD limit = 0;
        if (list != nullptr && edit != nullptr && SalSpeedLimitFromText(list->Selected(), edit->Text().c_str(), &limit))
        {
            o.speedLimit = limit;
            context_.lastUsedSpeedLimit = limit;
        }
        else
            o.useSpeedLimit = false;
    }
}

void QtCopyMoveDialog::Clicked(std::uint32_t id)
{
    // BN_CLICKED on a box: a collapsed dialog expanded; the controls enabled by the boxes; the
    // masks' box focuses the masks (unchecked: "*.*" again), the speed limit's box its number
    for (std::uint32_t expanding : ExpandingIds)
        if (id == expanding && !expanded_)
            DisplayMore(true, false);
    EnableControls();
    if (id == IDC_CM_NAMED)
    {
        if (Checked(IDC_CM_NAMED))
            SetFocusToId(IDC_CM_NAMED_MASK); // WM_NEXTDLGCTL: the next control
        else if (QtDialogControl* mask = Control(IDC_CM_NAMED_MASK))
            mask->SetText(L"*.*");
    }
    if (id == IDC_CM_SPEEDLIMIT && Checked(IDC_CM_SPEEDLIMIT))
        SetFocusToId(IDE_CM_SPEEDLIMIT);
    Repaint();
}

bool QtCopyMoveDialog::ForwardedKey(std::uint32_t id, int key, Qt::KeyboardModifiers modifiers)
{
    // WM_USER_KEYDOWN: OnDirectoryKeyDownW in the target box (sally_path_utils.cpp:3252-3292 at da5ec8ab) - Alt+Right
    // the browse button's menu (its first row selected), Ctrl+B Browse..., Ctrl+[ and Ctrl+] the panels' paths,
    // Ctrl+1..Ctrl+0 the hot paths
    if (id != IDE_PATH)
        return false;
    const Qt::KeyboardModifiers held = modifiers & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier);
    if (held == Qt::AltModifier && key == Qt::Key_Right)
    {
        DirectoryMenu(true);
        return true;
    }
    if (held != Qt::ControlModifier)
        return false;
    if (key == Qt::Key_B)
        DirectoryCommand(ChangeDirMenuBrowse);
    else if (key == Qt::Key_BracketLeft || key == Qt::Key_BracketRight)
        DirectoryCommand(key == Qt::Key_BracketLeft ? ChangeDirMenuLeft : ChangeDirMenuRight);
    else if (key >= Qt::Key_0 && key <= Qt::Key_9)
        DirectoryCommand(ChangeDirMenuHotPath + static_cast<unsigned>(key == Qt::Key_0 ? 9 : key - Qt::Key_1));
    else
        return false;
    return true;
}

void QtCopyMoveDialog::DirectoryMenu(bool keyboard)
{
    // TrackDirectoryMenu at the button's right top; the command then carried out
    if (!context_.openDirectoryMenu)
        return;
    const QtDialogControl* button = Control(IDB_BROWSE);
    if (button == nullptr)
        return;
    const QRect global(mapToGlobal(button->Rect().topLeft()), button->Rect().size());
    QPointer<QtCopyMoveDialog> self(this);
    context_.openDirectoryMenu(global, keyboard, [self](unsigned command) {
        if (self != nullptr && command != 0)
            self->DirectoryCommand(command);
    });
}

void QtCopyMoveDialog::DirectoryCommand(unsigned command)
{
    // every command replaces the box's whole text (SetWindowTextW); the dialog stays open
    auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDE_PATH));
    if (combo != nullptr && command == ChangeDirMenuBrowse && context_.browse)
    {
        QPointer<QtCopyMoveDialog> self(this);
        context_.browse(combo->Text(), [self](const std::wstring& path) {
            auto* box = self != nullptr ? dynamic_cast<QtDialogCombo*>(self->Control(IDE_PATH)) : nullptr;
            if (box == nullptr || path.empty())
                return;
            box->SetText(path);
            self->Repaint();
        });
        return;
    }
    std::wstring path;
    if (combo == nullptr || !context_.directoryCommand || !context_.directoryCommand(command, combo->Text(), path))
        return;
    combo->SetText(path);
    Repaint();
}

void QtCopyMoveDialog::Command(std::uint32_t id)
{
    if (id == IDB_BROWSE) // WM_USER_BUTTON: the browse button's menu
    {
        DirectoryMenu(false);
        return;
    }
    if (id == IDC_MORE)
    {
        DisplayMore(!expanded_, false);
        return;
    }
    if (id == IDC_CM_ADVANCED)
    {
        // a push button among the expanding ones: CFilterCriteriaDialog (Find's Advanced Options,
        // its Directory box disabled) over this dialog; on OK the criteria taken, their description
        if (!expanded_)
            DisplayMore(true, false);
        if (QtAdvancedOptionsDialog::Template(catalog_) == nullptr)
            return;
        auto* dialog = new QtAdvancedOptionsDialog(catalog_, context_.options.criteria, false, context_.showError, context_.formatDate,
                                                   context_.formatTime, Painter(), this);
        dialog->setObjectName("advancedOptionsDialog");
        dialog->Open([this, dialog](int result) {
            dialog->deleteLater();
            if (result == 1) // IDOK
            {
                context_.options.criteria = dialog->Criteria();
                UpdateAdvancedText();
                Repaint();
            }
        });
        return;
    }
    QtDialogHost::Command(id);
}

bool QtCopyMoveDialog::Validate()
{
    // Validate: no target, which must not turn into the source folder; then the options
    const auto* target = dynamic_cast<const QtDialogCombo*>(Control(IDE_PATH));
    if (target != nullptr && target->Text().empty())
    {
        if (context_.showError)
            context_.showError(String(IDS_ERRORTITLE), String(IDS_EMPTYNAMENOTALLOWED));
        SetFocusToId(IDE_PATH);
        return false;
    }
    return ValidateCriteria();
}

bool QtCopyMoveDialog::ValidateCriteria()
{
    // ValidateCriteriaControls: a speed limit that is on and not a number in range, masks that are on and wrong -
    // the error, then the control (the masks with the wrong character selected)
    if (Checked(IDC_CM_SPEEDLIMIT))
    {
        const auto* list = dynamic_cast<const QtDialogListCombo*>(Control(IDC_CM_SPEEDLIMITUNITS));
        const QtDialogControl* edit = Control(IDE_CM_SPEEDLIMIT);
        if (list == nullptr || edit == nullptr || !SalSpeedLimitFromText(list->Selected(), edit->Text().c_str(), nullptr))
        {
            if (context_.showError)
                context_.showError(String(IDS_ERRORTITLE), String(IDS_SPEEDLIMITSIZE));
            SetFocusToId(IDE_CM_SPEEDLIMIT);
            return false;
        }
    }
    if (Checked(IDC_CM_NAMED))
    {
        auto* mask = dynamic_cast<QtDialogEdit*>(Control(IDC_CM_NAMED_MASK));
        MaskGroup masks;
        int errorPos = 0;
        if (mask != nullptr && !masks.Prepare(mask->Text(), false, errorPos))
        {
            if (context_.showError)
                context_.showError(String(IDS_ERRORTITLE), String(IDS_INCORRECTSYNTAX));
            SetFocusToId(IDC_CM_NAMED_MASK);
            mask->SetEditSelection(errorPos, errorPos + 1);
            return false;
        }
    }
    return true;
}

void QtCopyMoveDialog::DropMenu(const QRect& button, bool keyboard)
{
    // WM_USER_BUTTONDROPDOWN on the expanded Options button: Reset and Hide, Save as Default, Reset
    // Defaults; the menu at the button's lower left (opened from the keyboard: its first row selected)
    if (!expanded_ || !context_.openMenu)
        return;
    auto* more = dynamic_cast<QtDialogPushButton*>(Control(IDC_MORE));
    if (more != nullptr)
        more->SetDropPressed(true);
    const QRect global(mapToGlobal(button.topLeft()), button.size());
    context_.openMenu({String(IDS_COPYMOVE_RESETHIDE), String(IDS_COPYMOVE_SAVEASDEF), String(IDS_COPYMOVE_RESETDEFS)}, global, keyboard,
                      [this, more](unsigned id) {
                          if (more != nullptr)
                              more->SetDropPressed(false);
                          switch (id)
                          {
                          case 1: // Reset and Hide: Options clicked (posted)
                              QTimer::singleShot(0, this, [this] { Command(IDC_MORE); });
                              break;
                          case 2: // Save as Default: only options that pass the validation
                              if (ValidateCriteria())
                              {
                                  CriteriaFromWindow(); // not the target, nor its history
                                  if (context_.setDefaults)
                                      context_.setDefaults(context_.options.IsDirty() ? &context_.options : nullptr);
                              }
                              break;
                          case 3: // Reset Defaults: none saved, the dialog cleared
                              if (context_.setDefaults)
                                  context_.setDefaults(nullptr);
                              context_.options.Reset();
                              if (auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDE_PATH)))
                              {
                                  std::vector<std::wstring> rows;
                                  for (const auto& entry : history_)
                                      if (!entry.empty())
                                          rows.push_back(entry);
                                  const std::wstring typed = combo->Text();
                                  combo->SetItems(std::move(rows));
                                  combo->SetText(typed); // the target is not one of the options
                              }
                              TransferCriteriaToWindow();
                              break;
                          default: break;
                          }
                          Repaint();
                      });
}

void QtCopyMoveDialog::CaretAtStart()
{
    if (auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDE_PATH)))
        combo->SetEditSelection(0, 0);
}

SalAccessibleNode QtCopyMoveDialog::AccessibleSelf() const
{
    auto node = QtDialogHost::AccessibleSelf();
    node.name = windowTitle().toStdWString();
    return node;
}

void QtCopyMoveDialog::TransferFromControls()
{
    if (auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDE_PATH)))
    {
        value_ = combo->Text();
        const auto folds = QtPlatformMaskFolds();
        HistoryAddToFront(history_, 20, value_, [folds](const std::wstring& a, const std::wstring& b) {
            return folds.compareNoCase(a.c_str(), b.c_str()) == 0; // COPY_HISTORY_SIZE
        });
    }
    CriteriaFromWindow();
}
}
