// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace sally::qt
{
class QtDialogCombo;

// CSizeResultsDlg (IDD_SIZERESULTS, "Calculate Occupied Space"): the counts, the size, the occupied
// space and its utilization, the compressed size and its ratio, each size with its bytes; the
// estimate for a cluster size typed or chosen (the other panel's disk's at first); Close. In Sally's
// dark mode the section lines are drawn in their own colour (PaintSizeResultsDialogSectionLines).
class QtSizeResultsDialog final : public QtDialogHost
{
public:
    struct Results
    {
        std::uint64_t size = 0;
        std::optional<std::uint64_t> compressed, occupied; // unknown: their lines disabled
        std::uint64_t files = 0, dirs = 0;
        std::vector<std::uint64_t> sizes; // each file's (the estimate)
        bool sizesKnown = true;
    };
    struct Formats
    {
        std::wstring thousands, decimal;
        std::wstring pluralBytes;          // IDS_PLURAL_X_BYTES
        std::array<std::wstring, 7> units; // IDS_SIZE_B..IDS_SIZE_EB
    };

    QtSizeResultsDialog(const CLanguageCatalog& catalog, Results results, Formats formats, std::uint32_t clusterSize,
                        const QtControlPainter& painter, QWidget* owner);

    static const SalLangDialog* Template(const CLanguageCatalog& catalog);

protected:
    void PaintBackground(QImage& client) const override;

private:
    std::wstring DiskSize(std::uint64_t size) const; // PrintDiskSize(size, 1)
    void UpdateEstimate();

    Results results_;
    Formats formats_;
    std::wstring unknownText_;
    QtDialogCombo* cluster_ = nullptr;
};
}
