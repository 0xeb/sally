// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtChangeAttrDialog.h"
#include "QtDialogControls.h"

#include "common/SalTimeConvert.h"
#include "lang/lang.rh"
#include "texts.rh2"

namespace sally::qt
{
namespace
{
struct DatePair
{
    std::uint32_t date, time;
};
constexpr DatePair Dates[] = {{IDC_ATTR_MODIFIED_DATE, IDC_ATTR_MODIFIED_TIME},
                              {IDC_ATTR_CREATED_DATE, IDC_ATTR_CREATED_TIME},
                              {IDC_ATTR_ACCESSED_DATE, IDC_ATTR_ACCESSED_TIME}};
}

const SalLangDialog* QtChangeAttrDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_ATTRIBUTES);
}

QtChangeAttrDialog::QtChangeAttrDialog(const CLanguageCatalog& catalog, Input input, const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner), catalog_(catalog), input_(std::move(input))
{
    // the constructor: each box from the attributes, grey where the selection differs
    auto state = [this](DWORD flag) { return (input_.attrDiff & flag) != 0 ? 2 : (input_.attr & flag) != 0 ? 1 : 0; };
    Archive = state(FILE_ATTRIBUTE_ARCHIVE);
    ReadOnly = state(FILE_ATTRIBUTE_READONLY);
    Hidden = state(FILE_ATTRIBUTE_HIDDEN);
    System = state(FILE_ATTRIBUTE_SYSTEM);
    Compressed = state(FILE_ATTRIBUTE_COMPRESSED);
    Encrypted = state(FILE_ATTRIBUTE_ENCRYPTED);
    // Transfer, ttDataToWindow
    const std::pair<std::uint32_t, int> boxes[] = {{IDC_ARCHIVE, Archive}, {IDC_READONLY, ReadOnly},     {IDC_HIDDEN, Hidden},
                                                   {IDC_SYSTEM, System},   {IDC_COMPRESSED, Compressed}, {IDC_ENCRYPTED, Encrypted}};
    for (const auto& [id, value] : boxes)
        if (auto* box = dynamic_cast<QtDialogCheck*>(Control(id)))
            box->SetCheckState(value);
    if (auto* box = Control(IDC_RECURSESUBDIRS))
        box->SetEnabled(input_.selectionContainsDirectory);
    if (auto* box = Control(IDC_COMPRESSED))
        box->SetEnabled(input_.fileBasedCompression);
    if (auto* box = Control(IDC_ENCRYPTED))
        box->SetEnabled(input_.fileBasedEncryption);
    // the dates filled, then set to "none" (unchecked); the times filled
    const SYSTEMTIME* times[] = {&input_.modified, &input_.created, &input_.accessed};
    for (int i = 0; i < 3; i++)
    {
        if (auto* date = dynamic_cast<QtDialogDateTime*>(Control(Dates[i].date)))
        {
            date->SetFormat(input_.formatDate);
            date->SetValue(*times[i], true);  // first the date (GDT_VALID) ...
            date->SetValue(*times[i], false); // ... then "none" (cannot be done in one step)
        }
        if (auto* time = dynamic_cast<QtDialogDateTime*>(Control(Dates[i].time)))
        {
            time->SetFormat(input_.formatTime);
            time->SetValue(*times[i], true);
        }
    }
    EnableWindows();
}

void QtChangeAttrDialog::EnableWindows()
{
    // a time enabled while its date is checked; Set Current while any is
    bool any = false;
    for (const DatePair& pair : Dates)
    {
        SYSTEMTIME st{};
        const auto* date = dynamic_cast<const QtDialogDateTime*>(Control(pair.date));
        const bool valid = date != nullptr && date->Value(st);
        if (auto* time = Control(pair.time))
            time->SetEnabled(valid);
        any = any || valid;
    }
    if (auto* current = Control(IDC_ATTR_CURRENT))
        current->SetEnabled(any);
    Repaint();
}

void QtChangeAttrDialog::Clicked(std::uint32_t id)
{
    auto box = [this](std::uint32_t boxId) { return dynamic_cast<QtDialogCheck*>(Control(boxId)); };
    switch (id)
    {
    case IDC_ARCHIVE: archiveDirty_ = true; break;
    case IDC_READONLY: readOnlyDirty_ = true; break;
    case IDC_HIDDEN: hiddenDirty_ = true; break;
    case IDC_SYSTEM: systemDirty_ = true; break;
    case IDC_COMPRESSED:
        compressedDirty_ = true;
        if (box(IDC_COMPRESSED) != nullptr && box(IDC_COMPRESSED)->CheckState() == 1 && box(IDC_ENCRYPTED) != nullptr)
        {
            encryptedDirty_ = true;
            box(IDC_ENCRYPTED)->SetCheckState(0); // Compressed and Encrypted exclude each other
        }
        break;
    case IDC_ENCRYPTED:
        encryptedDirty_ = true;
        if (box(IDC_ENCRYPTED) != nullptr && box(IDC_ENCRYPTED)->CheckState() == 1 && box(IDC_COMPRESSED) != nullptr)
        {
            compressedDirty_ = true;
            box(IDC_COMPRESSED)->SetCheckState(0);
        }
        break;
    case IDC_RECURSESUBDIRS:
    {
        // the boxes not touched yet grey while the contents are included, as they were when not
        const bool checked = box(IDC_RECURSESUBDIRS) != nullptr && box(IDC_RECURSESUBDIRS)->Checked();
        const struct
        {
            std::uint32_t id;
            bool dirty;
            int value;
            bool enabled;
        } boxes[] = {{IDC_ARCHIVE, archiveDirty_, Archive, true},
                     {IDC_READONLY, readOnlyDirty_, ReadOnly, true},
                     {IDC_HIDDEN, hiddenDirty_, Hidden, true},
                     {IDC_SYSTEM, systemDirty_, System, true},
                     {IDC_COMPRESSED, compressedDirty_, Compressed, input_.fileBasedCompression},
                     {IDC_ENCRYPTED, encryptedDirty_, Encrypted, input_.fileBasedEncryption}};
        for (const auto& b : boxes)
            if (!b.dirty && b.enabled && box(b.id) != nullptr)
                box(b.id)->SetCheckState(checked ? 2 : b.value);
        break;
    }
    case IDC_ATTR_CURRENT:
    {
        // the current local time into the checked dates and their times
        SYSTEMTIME now{};
        SalGetLocalTime(&now);
        for (const DatePair& pair : Dates)
        {
            SYSTEMTIME st{};
            auto* date = dynamic_cast<QtDialogDateTime*>(Control(pair.date));
            if (date != nullptr && date->Value(st))
            {
                date->SetValue(now, true);
                if (auto* time = dynamic_cast<QtDialogDateTime*>(Control(pair.time)))
                    time->SetValue(now, true);
            }
        }
        break;
    }
    default: break; // a date's check box or field (DTN_DATETIMECHANGE)
    }
    EnableWindows();
}

void QtChangeAttrDialog::Command(std::uint32_t id)
{
    if (id == IDC_ATTR_CURRENT)
        Clicked(id);
    else
        QtDialogHost::Command(id);
}

bool QtChangeAttrDialog::DateTime(std::uint32_t dateId, std::uint32_t timeId, SYSTEMTIME& value) const
{
    // GetAndValidateTime: the date's day, the time's hour, minute and second
    SYSTEMTIME st{}, st2{};
    const auto* date = dynamic_cast<const QtDialogDateTime*>(Control(dateId));
    const auto* time = dynamic_cast<const QtDialogDateTime*>(Control(timeId));
    if (date != nullptr)
        date->Value(st);
    if (time != nullptr)
    {
        time->Value(st2);
    }
    st2.wYear = st.wYear;
    st2.wMonth = st.wMonth;
    st2.wDayOfWeek = st.wDayOfWeek;
    st2.wDay = st.wDay;
    st2.wMilliseconds = 0;
    FILETIME dummy;
    if (!SalSystemTimeToFileTime(&st2, &dummy))
        return false;
    value = st2;
    return true;
}

bool QtChangeAttrDialog::Validate()
{
    for (const DatePair& pair : Dates)
    {
        SYSTEMTIME st{};
        const auto* date = dynamic_cast<const QtDialogDateTime*>(Control(pair.date));
        if (date != nullptr && date->Value(st) && !DateTime(pair.date, pair.time, st))
        {
            if (input_.showError)
            {
                const std::wstring* title = catalog_.FindStringPointer(IDS_ERRORTITLE);
                const std::wstring* text = catalog_.FindStringPointer(IDS_INVALIDDATE);
                input_.showError(title != nullptr ? *title : std::wstring(), text != nullptr ? *text : std::wstring());
            }
            SetFocusToId(pair.date);
            return false;
        }
    }
    return true;
}

void QtChangeAttrDialog::TransferFromControls()
{
    auto state = [this](std::uint32_t id, int& value) {
        if (const auto* box = dynamic_cast<const QtDialogCheck*>(Control(id)))
            value = box->CheckState();
    };
    state(IDC_ARCHIVE, Archive);
    state(IDC_READONLY, ReadOnly);
    state(IDC_HIDDEN, Hidden);
    state(IDC_SYSTEM, System);
    state(IDC_COMPRESSED, Compressed);
    state(IDC_ENCRYPTED, Encrypted);
    if (const auto* box = dynamic_cast<const QtDialogCheck*>(Control(IDC_RECURSESUBDIRS)))
        RecurseSubDirs = box->Checked();
    bool* changes[] = {&ChangeTimeModified, &ChangeTimeCreated, &ChangeTimeAccessed};
    SYSTEMTIME* times[] = {&TimeModified, &TimeCreated, &TimeAccessed};
    for (int i = 0; i < 3; i++)
    {
        SYSTEMTIME st{};
        const auto* date = dynamic_cast<const QtDialogDateTime*>(Control(Dates[i].date));
        *changes[i] = date != nullptr && date->Value(st);
        if (*changes[i])
            DateTime(Dates[i].date, Dates[i].time, *times[i]);
    }
}
}
