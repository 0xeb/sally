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

class QtSizeResultsDialog final : public QtDialogHost
{
public:
    struct Results
    {
        std::uint64_t size = 0;
        std::optional<std::uint64_t> compressed, occupied;
        std::uint64_t files = 0, dirs = 0;
        std::vector<std::uint64_t> sizes;
        bool sizesKnown = true;
    };
    struct Formats
    {
        std::wstring thousands, decimal;
        std::wstring pluralBytes;
        std::array<std::wstring, 7> units;
    };

    QtSizeResultsDialog(const CLanguageCatalog& catalog, Results results, Formats formats, std::uint32_t clusterSize,
                        const QtControlPainter& painter, QWidget* owner);

    static const SalLangDialog* Template(const CLanguageCatalog& catalog);

protected:
    void PaintBackground(QImage& client) const override;

private:
    std::wstring DiskSize(std::uint64_t size) const;
    void UpdateEstimate();

    Results results_;
    Formats formats_;
    std::wstring unknownText_;
    QtDialogCombo* cluster_ = nullptr;
};
}
