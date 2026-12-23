// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QFileDialog>
#include <QFileSystemModel>
#include <QHeaderView>
#include <QTreeView>

namespace sally::qt
{
inline void QtFitFileDialogColumns(QFileDialog* dialog)
{
    auto* view = dialog->findChild<QTreeView*>(QStringLiteral("treeView"));
    auto* model = dialog->findChild<QFileSystemModel*>();
    if (view == nullptr || model == nullptr)
        return;
    auto fit = [view] {
        for (int column = 1; column < view->header()->count(); column++)
            view->resizeColumnToContents(column);
    };
    QObject::connect(model, &QFileSystemModel::directoryLoaded, view, fit);
    QObject::connect(model, &QFileSystemModel::layoutChanged, view, fit);
}
}
