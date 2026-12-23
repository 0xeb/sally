// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"
#include "common/SalWinTypes.h"

#include <functional>
#include <string>

namespace sally::qt
{
class QtChangeAttrDialog final : public QtDialogHost
{
public:
    struct Input
    {
        DWORD attr = 0, attrDiff = 0;
        bool selectionContainsDirectory = false;
        bool fileBasedCompression = false, fileBasedEncryption = false;
        SYSTEMTIME modified{}, created{}, accessed{};
        std::function<std::wstring(const SYSTEMTIME&)> formatDate, formatTime;
        std::function<void(const std::wstring& title, const std::wstring& text)> showError;
    };
    QtChangeAttrDialog(const CLanguageCatalog& catalog, Input input, const QtControlPainter& painter, QWidget* owner);

    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    int Archive = 0, ReadOnly = 0, Hidden = 0, System = 0, Compressed = 0, Encrypted = 0;
    bool RecurseSubDirs = false;
    bool ChangeTimeModified = false, ChangeTimeCreated = false, ChangeTimeAccessed = false;
    SYSTEMTIME TimeModified{}, TimeCreated{}, TimeAccessed{};

protected:
    void Clicked(std::uint32_t id) override;
    void Command(std::uint32_t id) override;
    bool Validate() override;
    void TransferFromControls() override;

private:
    void EnableWindows();
    bool DateTime(std::uint32_t dateId, std::uint32_t timeId, SYSTEMTIME& value) const;
    const CLanguageCatalog& catalog_;
    Input input_;
    bool archiveDirty_ = false, readOnlyDirty_ = false, hiddenDirty_ = false, systemDirty_ = false,
         compressedDirty_ = false, encryptedDirty_ = false;
};
}
