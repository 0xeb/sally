// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/PaneColumnText.h"
#include "common/PaneListing.h"
#include "common/PaneSort.h"
#include "common/PaneTypeText.h"

#include <QAbstractTableModel>

#include <array>
#include <cstdint>
#include <map>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace sally::qt
{
struct QtFileListRows;
class QtPluginPanelView;

constexpr int PanePluginColumnBase = 1000;

struct QtPaneGeneration
{
    PaneRows rows;
    std::vector<std::vector<std::wstring>> cells;
    int focused = 0;
    std::wstring path;
    std::vector<std::wstring> info;
    std::shared_ptr<const QtPluginPanelView> pluginView;
    std::optional<PaneSortOptions> sortedBy;
    std::shared_ptr<const PaneCellFormats> cellFormats;
    std::shared_ptr<const PaneTypeNames> typeNames;
    mutable std::vector<std::array<std::optional<std::wstring>, 5>> lazyCells;
    mutable std::map<std::wstring, std::wstring> lazyTypeNames;
};

QtPaneGeneration GenerationFromRows(const QtFileListRows& recording);

std::shared_ptr<const QtPaneGeneration> SortedGeneration(const QtPaneGeneration& generation, const PaneSortOptions& sort,
                                                         std::vector<std::size_t>* order = nullptr);

std::shared_ptr<const QtPaneGeneration> GenerationWithFolderSizes(const QtPaneGeneration& generation,
                                                                  const std::vector<std::pair<std::size_t, std::uint64_t>>& sizes,
                                                                  const PaneCellFormats* formats);

class QtPaneModel final : public QAbstractTableModel
{
public:
    explicit QtPaneModel(QObject* parent = nullptr);

    void SetColumnCount(int count);
    void SetColumnKinds(std::vector<int> kinds) { kinds_ = std::move(kinds); }
    void SetPluginText(std::function<std::wstring(int row, int column)> text) { pluginText_ = std::move(text); }
    static std::wstring SeparateExtension(const PaneRowValue& row);
    void SetGeneration(std::shared_ptr<const QtPaneGeneration> generation);
    const QtPaneGeneration& Generation() const { return *generation_; }
    std::shared_ptr<const QtPaneGeneration> GenerationPointer() const { return generation_; }

    int RowCount() const { return static_cast<int>(generation_->rows.rows.size()); }
    const PaneRowValue& Row(int row) const { return generation_->rows.rows[static_cast<size_t>(row)]; }
    std::wstring CellText(int row, int column) const;
    size_t CellCount(int row) const;

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

private:
    std::shared_ptr<const QtPaneGeneration> generation_;
    int columns_ = 1;
    std::vector<int> kinds_;
    std::function<std::wstring(int row, int column)> pluginText_;
};
}
