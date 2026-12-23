// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "qt/pane/QtPaneModel.h"
#include "qt/pane/QtPaneLister.h"

#include "qt/mainwindow/QtMainClientSpec.h"

#include <iterator>

namespace sally::qt
{
std::shared_ptr<const QtPaneGeneration> SortedGeneration(const QtPaneGeneration& generation, const PaneSortOptions& sort,
                                                         std::vector<std::size_t>* orderOut)
{
    auto sorted = std::make_shared<QtPaneGeneration>(generation);
    const std::vector<std::size_t> order = PaneSortRows(sorted->rows, sort);
    sorted->sortedBy = sort;
    sorted->lazyCells.clear();
    if (orderOut != nullptr)
        *orderOut = order;
    if (!generation.cells.empty())
        for (std::size_t i = 0; i < order.size() && order[i] < generation.cells.size(); i++)
            sorted->cells[i] = generation.cells[order[i]];
    for (std::size_t i = 0; i < order.size(); i++)
        if (order[i] == static_cast<std::size_t>(generation.focused))
            sorted->focused = static_cast<int>(i);
    return sorted;
}

std::shared_ptr<const QtPaneGeneration> GenerationWithFolderSizes(const QtPaneGeneration& generation,
                                                                  const std::vector<std::pair<std::size_t, std::uint64_t>>& sizes,
                                                                  const PaneCellFormats* formats)
{
    auto changed = std::make_shared<QtPaneGeneration>(generation);
    changed->lazyCells.clear();
    for (const auto& [row, size] : sizes)
    {
        if (row >= changed->rows.rows.size())
            continue;
        PaneRowValue& value = changed->rows.rows[row];
        value.size = size;
        value.sizeValid = true;
        if (formats != nullptr && row < changed->cells.size() && !changed->cells[row].empty())
            changed->cells[row][0] = PaneSizeCellText(value.kind, true, size, *formats);
    }
    return changed;
}

QtPaneGeneration GenerationFromRows(const QtFileListRows& recording)
{
    QtPaneGeneration g;
    g.rows.status = DiskListingStatus::Complete;
    for (const QtFileListRows::Row& r : recording.rows)
    {
        PaneRowValue row;
        row.name = r.name;
        row.kind = IsUpDirEntryName(r.name) ? PaneRowKind::UpDir : PaneRowKind::Dir;
        row.extOffset = r.name.size();
        row.attributes = FILE_ATTRIBUTE_DIRECTORY;
        g.rows.rows.push_back(std::move(row));
        g.cells.push_back(r.cells);
    }
    g.rows.dirCount = g.rows.rows.size();
    g.focused = recording.focused;
    g.info = recording.info;
    return g;
}

QtPaneModel::QtPaneModel(QObject* parent)
    : QAbstractTableModel(parent), generation_(std::make_shared<const QtPaneGeneration>())
{
}

void QtPaneModel::SetColumnCount(int count)
{
    beginResetModel();
    columns_ = count < 1 ? 1 : count;
    endResetModel();
}

void QtPaneModel::SetGeneration(std::shared_ptr<const QtPaneGeneration> generation)
{
    beginResetModel();
    generation_ = generation ? std::move(generation) : std::make_shared<const QtPaneGeneration>();
    endResetModel();
}

std::wstring QtPaneModel::CellText(int row, int column) const
{
    if (row < 0 || row >= RowCount() || column < 0)
        return std::wstring();
    if (column == 0)
        return Row(row).name;
    const auto r = static_cast<size_t>(row);
    auto c = static_cast<size_t>(column - 1);
    const int kind = static_cast<size_t>(column) < kinds_.size() ? kinds_[static_cast<size_t>(column)] : -1;
    if (kind >= PanePluginColumnBase)
        return pluginText_ ? pluginText_(row, kind - PanePluginColumnBase) : std::wstring();
    if (kind >= 0)
    {
        constexpr int cellOf[] = {-1, -1, -1, 0, 4, 1, 2, 3, -1};
        if (kind == 1)
            return SeparateExtension(Row(row));
        if (kind >= static_cast<int>(std::size(cellOf)) || cellOf[kind] < 0)
            return std::wstring();
        c = static_cast<size_t>(cellOf[kind]);
    }
    if (r < generation_->cells.size() && c < generation_->cells[r].size())
        return generation_->cells[r][c];
    if (generation_->cells.empty() && c < QtPaneLazyCellCount(*generation_))
        return QtPaneLazyCell(*generation_, r, static_cast<int>(c));
    return std::wstring();
}

std::wstring QtPaneModel::SeparateExtension(const PaneRowValue& row)
{
    if (row.kind == PaneRowKind::UpDir || row.extOffset <= 1 || row.extOffset >= row.name.size())
        return std::wstring();
    return row.name.substr(row.extOffset);
}

size_t QtPaneModel::CellCount(int row) const
{
    const auto r = static_cast<size_t>(row);
    if (row >= 0 && r < generation_->cells.size())
        return generation_->cells[r].size();
    return row >= 0 && r < generation_->rows.rows.size() && generation_->cells.empty() ? QtPaneLazyCellCount(*generation_)
                                                                                         : 0;
}

int QtPaneModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : RowCount();
}

int QtPaneModel::columnCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : columns_;
}

QVariant QtPaneModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || role != Qt::DisplayRole)
        return QVariant();
    return QString::fromStdWString(CellText(index.row(), index.column()));
}
}
