// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtSizeResultsDialog.h"
#include "../platform/QtDpiImage.h"

#include "QtDialogControls.h"
#include "common/PaneColumnText.h"
#include "common/text/PluralExpander.h"
#include "common/ui/SizeResultsText.h"
#include "lang/lang.rh"

#include <algorithm>
#include <cwchar>

namespace sally::qt
{
namespace
{
constexpr std::uint32_t SectionLines[] = {1165, 1159, 1164}; // IDC_STATIC_16, IDC_STATIC_10, IDC_STATIC_15
constexpr SalRgb DarkSectionLine = {70, 70, 74}; // SIZE_RESULTS_DARK_SECTION_LINE

}

const SalLangDialog* QtSizeResultsDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_SIZERESULTS);
}

QtSizeResultsDialog::QtSizeResultsDialog(const CLanguageCatalog& catalog, Results results, Formats formats, std::uint32_t clusterSize,
                                         const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner), results_(std::move(results)), formats_(std::move(formats))
{
    // WM_INITDIALOG
    auto set = [this](std::uint32_t id, const std::wstring& text) {
        if (QtDialogControl* c = Control(id))
            c->SetText(text);
    };
    auto enable = [this](std::uint32_t id, bool on) {
        if (QtDialogControl* c = Control(id))
            c->SetEnabled(on);
    };
    if (QtDialogControl* c = Control(IDS_OCCUPIED))
        unknownText_ = c->Text();
    set(IDS_FILESCOUNT, PaneGroupedNumber(results_.files, formats_.thousands));
    set(IDS_DIRSCOUNT, PaneGroupedNumber(results_.dirs, formats_.thousands));
    if (results_.occupied)
    {
        set(IDS_OCCUPIED, DiskSize(*results_.occupied));
        set(IDS_DISKUTILIZATION, SizeResultsUtilizationText(results_.size, *results_.occupied, formats_.decimal));
    }
    else
    {
        enable(IDS_OCCUPIED, false);
        enable(IDS_DISKUTILIZATION, false);
    }
    set(IDS_SIZE, DiskSize(results_.size));
    if (results_.compressed)
    {
        set(IDS_COMPSIZE, DiskSize(*results_.compressed));
        set(IDS_COMPRATIO, SizeResultsCompressRatioText(results_.size, *results_.compressed, formats_.decimal));
    }
    else
    {
        enable(IDS_COMPSIZE, false);
        enable(IDS_COMPRATIO, false);
    }
    // the cluster sizes, the disk's selected (else typed)
    cluster_ = dynamic_cast<QtDialogCombo*>(Control(IDC_EST_CLUSTER));
    if (cluster_ != nullptr)
    {
        std::vector<std::wstring> items;
        for (std::uint32_t size : SizeResultsClusterSizes())
            items.push_back(std::to_wstring(size));
        cluster_->SetItems(items);
        cluster_->SetText(std::to_wstring(clusterSize)); // CB_SETCURSEL's text, or WM_SETTEXT
        if (!results_.sizesKnown)
            cluster_->SetEnabled(false);
        cluster_->SetChanged([this] { UpdateEstimate(); }); // CBN_EDITCHANGE, CBN_SELCHANGE
    }
    UpdateEstimate();
    // ApplySizeResultsDialogTheme: in the dark the etched lines hidden (PaintBackground draws theirs)
    if (painter.Colors().dark)
        for (std::uint32_t id : SectionLines)
            if (QtDialogControl* line = Control(id))
                line->SetVisible(false);
}

void QtSizeResultsDialog::PaintBackground(QImage& client) const
{
    // PaintSizeResultsDialogSectionLines: in the dark a line of its own across the middle of each
    // hidden line's place
    QtDialogHost::PaintBackground(client);
    if (!Painter().Colors().dark)
        return;
    for (std::uint32_t id : SectionLines)
    {
        const QtDialogControl* line = Control(id);
        if (line == nullptr)
            continue;
        const QRect& r = line->Rect();
        const int y = std::max(r.top(), std::min(r.bottom(), (r.top() + r.bottom() + 1) / 2));
        const QSize bounds = LogicalImageSize(client);
        for (int x = r.left(); x <= r.right(); x++)
            if (x >= 0 && x < bounds.width() && y >= 0 && y < bounds.height())
                SetLogicalPixel(client, x, y, qRgb(DarkSectionLine.R, DarkSectionLine.G, DarkSectionLine.B));
    }
}

std::wstring QtSizeResultsDialog::DiskSize(std::uint64_t size) const
{
    return ExpandPluralBytesW(size, PaneGroupedNumber(size, formats_.thousands), formats_.pluralBytes.c_str()) +
           PaneDiskSizeText(size, 1, formats_.units, formats_.decimal);
}

void QtSizeResultsDialog::UpdateEstimate()
{
    const int bytesPerCluster = cluster_ != nullptr ? static_cast<int>(std::wcstol(cluster_->Text().c_str(), nullptr, 10)) : 0; // _wtoi
    QtDialogControl* size = Control(IDC_EST_SIZE);
    QtDialogControl* util = Control(IDC_EST_UTIL);
    if (size == nullptr || util == nullptr)
        return;
    if (results_.sizesKnown && bytesPerCluster > 0)
    {
        const std::uint64_t estimated = SizeResultsEstimated(results_.sizes, static_cast<std::uint64_t>(bytesPerCluster));
        size->SetText(DiskSize(estimated));
        util->SetText(SizeResultsEstimateUtilizationText(results_.size, estimated, formats_.decimal));
        size->SetEnabled(true);
        util->SetEnabled(true);
    }
    else
    {
        size->SetEnabled(false);
        util->SetEnabled(false);
        size->SetText(unknownText_);
        util->SetText(unknownText_);
    }
}
}
