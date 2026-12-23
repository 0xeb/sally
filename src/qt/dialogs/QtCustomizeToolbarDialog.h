// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"
#include "common/ui/ToolBarCustomize.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace sally::qt
{
class QtDialogListBox;
class QtToolBarImages;

struct QtCustomizeToolbarContext
{
    MainToolBarKind kind = MainToolBarKind::Top;
    std::vector<MainToolBarItem> toolBar;
    std::shared_ptr<const QtToolBarImages> images;
    std::vector<std::wstring> tooltips;
    std::function<QImage(const QColor& background)> driveIcon;
    std::function<void(const std::vector<MainToolBarItem>&)> changed;
};

class QtCustomizeToolbarDialog final : public QtDialogHost
{
public:
    QtCustomizeToolbarDialog(const CLanguageCatalog& catalog, QtCustomizeToolbarContext context,
                             const QtControlPainter& painter, QWidget* owner);

    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    const ToolBarCustomizeModel& Model() const { return model_; }

protected:
    void Command(std::uint32_t id) override;

private:
    void Wire(QtDialogListBox* box, ToolBarCustomizeListBox& list);
    void DrawRow(QImage& image, const QRect& rect, int data, bool selected, bool focused) const;
    void EnableControls();
    void Publish();
    void Dragging(const QPoint& p);
    void Dropped(const QPoint& p);

    std::wstring separator_;
    QtCustomizeToolbarContext context_;
    ToolBarCustomizeModel model_;
    QtDialogListBox* available_ = nullptr;
    QtDialogListBox* current_ = nullptr;
};
}
