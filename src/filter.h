// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <array>
#include <memory>
namespace sally::plugin_actions { class DialogActionWindow; }
#include <cstdint>

//*****************************************************************************
//
// CFilterCriteria
//
// The criteria themselves, their check and their description: common/FilterCriteria.h (shared with
// the Qt frontend); here their registry storage and their dialog

#include "common/FilterCriteria.h"

class CFilterCriteria : public SalFilterCriteria
{
public:
    // Returns a description of the set values after preparing derived criteria state.
    // 'dirty' reports whether any value differs from the defaults.
    std::wstring GetAdvancedDescription(BOOL& dirty);

    // save/load to/from the Windows Registry
    // !!! WARNING: saving is optimized-only changed values are stored; before saving into a key, this key must be cleared first
    BOOL Save(HKEY hKey);
    BOOL Load(HKEY hKey);

    friend class CFilterCriteriaDialog;
};

//*********************************************************************************
//
// CFilterCriteriaDialog
//

class CFilterCriteriaDialog : public CCommonDialog
{
protected:
    std::shared_ptr<sally::plugin_actions::DialogActionWindow> NamedDialogActions;
    unsigned NamedDialogForward = 0;
    BOOL EnableDirectory;
    CFilterCriteria* Data;
    CFilterCriteria Draft;
    CFilterCriteria* OriginalData;

public:
    CFilterCriteriaDialog(HWND hParent, CFilterCriteria* data, BOOL enableDirectory);

    virtual void Validate(CTransferInfo& ti);
    virtual void Transfer(CTransferInfo& ti);

protected:
    virtual INT_PTR DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam);

    void FillUnits(int editID, int comboID, int* units, BOOL appendSizes);
    void EnableControls();
};
