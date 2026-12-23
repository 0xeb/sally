// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtPackDialogs.h"

#include "QtDialogControls.h"
#include "QtMessageBox.h"
#include "common/PackNames.h"
#include "common/PathFullName.h"
#include "common/ui/StaticTextFit.h"
#include "../platform/QtPlatformServices.h"
#include "lang/lang.rh"
#include "texts.rh2"

namespace sally::qt
{
namespace
{
std::wstring String(const CLanguageCatalog& catalog, std::uint32_t id)
{
    const std::wstring* text = catalog.FindStringPointer(id);
    return text != nullptr ? *text : std::wstring();
}

bool SameNoCase(const std::wstring& a, const std::wstring& b)
{
    const auto folds = QtPlatformMaskFolds();
    return folds.compareNoCase(a.c_str(), b.c_str()) == 0;
}

void FillChoices(QtDialogCombo& combo, const std::wstring& path, const std::wstring& pathAlt)
{
    std::vector<std::wstring> rows{path};
    if (!SameNoCase(path, pathAlt))
        rows.push_back(pathAlt);
    combo.SetItems(rows);
    combo.SetCurrent(0);
}
}

void QtPackSubject(QtDialogHost& dialog, const std::wstring& subject, const std::wstring& name)
{
    QtDialogControl* control = dialog.Control(IDS_SUBJECT);
    if (control == nullptr)
        return;
    std::wstring text = subject;
    const size_t insertion = text.find(L"%s");
    if (insertion != std::wstring::npos)
    {
        text.replace(insertion, 2, name);
        const auto widths = dialog.Text().CumulativeWidths(text);
        text = StaticTextInsertionEllipsis(text, static_cast<int>(insertion), static_cast<int>(name.size()), widths.data(),
                                           widths.empty() ? 0 : widths.back(), control->Rect().width(),
                                           dialog.Text().PlainWidth(L"..."));
    }
    control->SetText(text);
}

const SalLangDialog* QtPackDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_PACK);
}

QtPackDialog::QtPackDialog(const CLanguageCatalog& catalog, const std::wstring& subject, const std::wstring& name,
                           const std::wstring& path, const std::wstring& pathAlt, std::vector<QtPackEntry> packers, int preferred,
                           bool move, const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner), path_(path), pathAlt_(pathAlt), packers_(std::move(packers)),
      preferred_(preferred), move_(move)
{
    QtPackSubject(*this, subject, name);
    if (auto* list = dynamic_cast<QtDialogListCombo*>(Control(IDC_PACKER)))
    {
        std::vector<std::wstring> titles;
        for (const QtPackEntry& entry : packers_)
            titles.push_back(entry.title);
        list->SetItems(std::move(titles));
        list->SetSelected(preferred_);
        list->SetSelChange([this](int index) { PackerChanged(index); });
    }
    if (auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDE_PATH)))
        FillChoices(*combo, path_, pathAlt_);
    if (auto* check = dynamic_cast<QtDialogCheck*>(Control(IDC_MOVEFILES)))
    {
        check->SetChecked(move_);
        if (preferred_ >= 0 && preferred_ < static_cast<int>(packers_.size()))
            check->SetEnabled(packers_[preferred_].supportsDelete);
    }
}

void QtPackDialog::SelectPath(int end)
{
    if (auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDE_PATH)))
        combo->SetEditSelection(0, end);
}

void QtPackDialog::PackerChanged(int index)
{
    if (index < 0 || index >= static_cast<int>(packers_.size()))
        return;
    constexpr PathFlavor flavor = NativePathFlavor();
    const std::wstring& ext = packers_[index].ext;
    auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDE_PATH));
    if (combo != nullptr)
    {
        const std::wstring typed = combo->Text();
        std::vector<std::wstring> rows;
        std::wstring name = path_;
        rows.push_back(archives::PackChangeExtension(flavor, name, ext) ? name : path_);
        if (!SameNoCase(path_, pathAlt_))
        {
            name = pathAlt_;
            rows.push_back(archives::PackChangeExtension(flavor, name, ext) ? name : pathAlt_);
        }
        int chosen = -1;
        const std::vector<std::wstring> before = combo->Items();
        for (size_t i = 0; i < before.size(); i++)
            if (before[i] == typed)
            {
                chosen = static_cast<int>(i);
                break;
            }
        combo->SetItems(rows);
        if (chosen >= 0 && chosen < static_cast<int>(rows.size()))
            combo->SetCurrent(chosen);
        else
        {
            std::wstring edited = typed;
            if (archives::PackChangeExtension(flavor, edited, ext))
                combo->SetText(edited);
        }
    }
    if (QtDialogControl* check = Control(IDC_MOVEFILES))
        check->SetEnabled(packers_[index].supportsDelete);
}

void QtPackDialog::TransferFromControls()
{
    if (const auto* list = dynamic_cast<const QtDialogListCombo*>(Control(IDC_PACKER)))
        preferred_ = list->Selected();
    if (const auto* combo = dynamic_cast<const QtDialogCombo*>(Control(IDE_PATH)))
        path_ = combo->Text();
    if (preferred_ >= 0 && preferred_ < static_cast<int>(packers_.size()))
        archives::PackAddExtension(NativePathFlavor(), path_, packers_[preferred_].ext);
    if (const auto* check = dynamic_cast<const QtDialogCheck*>(Control(IDC_MOVEFILES)))
        move_ = check->Enabled() && check->Checked();
}

const SalLangDialog* QtUnpackDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_UNPACK);
}

QtUnpackDialog::QtUnpackDialog(const CLanguageCatalog& catalog, const std::wstring& subject, const std::wstring& name,
                               const archives::UnpackDestination& destination, const std::wstring& mask,
                               std::vector<QtPackEntry> unpackers, int preferred, bool deleteArchive,
                               std::function<void(const QPoint&, const std::wstring&)> showHint, const QtControlPainter& painter,
                               QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner), catalog_(catalog), destination_(destination), mask_(mask), unpackers_(std::move(unpackers)),
      preferred_(preferred), deleteArchive_(deleteArchive)
{
    QtPackSubject(*this, subject, name);
    if (auto* list = dynamic_cast<QtDialogListCombo*>(Control(IDC_PACKER)))
    {
        std::vector<std::wstring> titles;
        for (const QtPackEntry& entry : unpackers_)
            titles.push_back(entry.title);
        list->SetItems(std::move(titles));
        list->SetSelected(preferred_);
        list->SetSelChange([this](int) { EnableDeleteArchive(); });
    }
    if (auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDE_PATH)))
    {
        FillChoices(*combo, destination_.Parent, destination_.AlternateParent);
        combo->SetChanged([this] { ShowTarget(); });
    }
    if (auto* check = dynamic_cast<QtDialogCheck*>(Control(IDC_UNPACK_SUBFOLDER)))
        check->SetChecked(destination_.CreateSubfolder);
    ShowTarget();
    if (auto* check = dynamic_cast<QtDialogCheck*>(Control(IDC_DELETEARCHIVEFILES)))
        check->SetChecked(deleteArchive_);
    EnableDeleteArchive();
    if (QtDialogControl* edit = Control(IDE_MASK))
        edit->SetText(mask_);
    if (auto* link = dynamic_cast<QtDialogLink*>(Control(IDC_FILEMASK_HINT)))
    {
        const std::wstring hint = String(catalog, IDS_MASKS_HINT);
        link->SetHint([showHint, hint](const QPoint& at) {
            if (showHint)
                showHint(at, hint);
        }, hint);
    }
}

void QtUnpackDialog::EnableDeleteArchive()
{
    const auto* list = dynamic_cast<const QtDialogListCombo*>(Control(IDC_PACKER));
    const int i = list != nullptr ? list->Selected() : -1;
    if (QtDialogControl* check = Control(IDC_DELETEARCHIVEFILES))
        check->SetEnabled(i >= 0 && i < static_cast<int>(unpackers_.size()) && unpackers_[i].supportsDelete);
}

archives::UnpackDestination QtUnpackDialog::Draft() const
{
    archives::UnpackDestination draft = destination_;
    if (const auto* combo = dynamic_cast<const QtDialogCombo*>(Control(IDE_PATH)))
        draft.Parent = combo->Text();
    if (const auto* check = dynamic_cast<const QtDialogCheck*>(Control(IDC_UNPACK_SUBFOLDER)))
        draft.CreateSubfolder = check->Checked();
    return draft;
}

void QtUnpackDialog::ShowTarget()
{
    const archives::UnpackDestination draft = Draft();
    std::wstring target = draft.Target(), full = target;
    if (PathFullName(NativePathFlavor(), full, draft.SourceFolder.c_str(), nullptr, nullptr, false, {}) == 0)
        target = full;
    if (QtDialogControl* shown = Control(IDE_UNPACK_TARGET))
        shown->SetText(target);
    Repaint();
}

void QtUnpackDialog::Clicked(std::uint32_t id)
{
    if (id == IDC_UNPACK_SUBFOLDER)
        ShowTarget();
}

bool QtUnpackDialog::Validate()
{
    const auto* list = dynamic_cast<const QtDialogListCombo*>(Control(IDC_PACKER));
    const int chosen = list != nullptr ? list->Selected() : -1;
    if (chosen >= 0 && chosen < static_cast<int>(unpackers_.size()))
        return true;
    QtMessageBox::Start(String(catalog_, IDS_ERRORTITLE), String(catalog_, IDS_UNPACKERSELECTIONREQUIRED), QtSystemIcon::Exclamation,
                        Painter(), this);
    SetFocusToId(IDC_PACKER);
    return false;
}

void QtUnpackDialog::TransferFromControls()
{
    if (const auto* list = dynamic_cast<const QtDialogListCombo*>(Control(IDC_PACKER)))
        preferred_ = list->Selected();
    destination_ = Draft();
    if (const auto* check = dynamic_cast<const QtDialogCheck*>(Control(IDC_DELETEARCHIVEFILES)))
        deleteArchive_ = check->Enabled() && check->Checked();
    if (const QtDialogControl* edit = Control(IDE_MASK))
        mask_ = edit->Text();
}
}
