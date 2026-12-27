// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/FolderTreeService.h"
#include "common/PanelTabs.h"
#include "common/PaneViewport.h"
#include "common/PanelTypingSearch.h"
#include "common/TreeSelectionValidation.h"
#include "common/ui/AccessibleSpec.h"
#include "../platform/QtGdiText.h"

#include <QWidget>
#include <QImage>
#include <functional>
#include <set>

namespace sally::qt
{
    struct QtPanelColors;
    class QtScrollBar;
    class QtFolderTreePane final : public QWidget, public SalAccessibleProvider
    {
    public:
        QtFolderTreePane(const QtPanelColors& colors, QWidget* parent);
        ~QtFolderTreePane() override;
        void Open(const tabs::TabRecord& tab, bool hideHidden);
        void Park();
        bool Shows(const tabs::TabRecord& tab) const { return follow_ && pair_ == tab.PairKey && lifetime_ == tab.Lifetime; }
        const std::wstring& CursorPath() const { return model_.Selected(); }
        std::wstring ActionPath(bool finishTyping);
        std::wstring ActionPath() const;
        bool SameFolder(const std::wstring& a, const std::wstring& b) const
        {
            const auto id = model_.FindPath(a);
            return id && id == model_.FindPath(b);
        }
        std::pair<uint64_t, uint64_t> ActionCursor() const
        {
            return {typing_.Active ? typing_.Node : model_.FindPath(model_.Selected()), typing_.Epoch};
        }
        bool TrackingDrop() const { return trackingDrop_; }
        void FolderChanged(const std::wstring& path);
        void Refresh();
        void NavigateTo(const std::wstring& folder);
        void ExpandOrEnter();
        void CollapseOrParent();
        void ScrollVertical(PaneScroll code, int position = 0);
        void SetHideHidden(bool hide);
        void EndTyping();
        void Refollow();
        std::wstring Error() const;
        std::function<void(const std::wstring&, Qt::MouseButton)> startDrag;
        std::function<void(const QPoint& global)> contextMenu;
        QPoint ContextMenuPoint() const;
        std::function<void(QDropEvent*, const std::wstring&, bool)> dragOver;
        std::function<void()> dragEnded;
        std::function<tree::TreeSelectionValidation::Context()> validationContext;
        std::function<void(const std::wstring&)> validationError;
        std::function<bool()> held;
        void ValidateExit(std::function<void()> validated);
        void ValidateFolder(const std::wstring& folder, std::function<void(DWORD)> completed);
        void RevealFolder(const std::wstring& folder);
        void Capture(tabs::TabRecord& tab) const;
        void SetSort(tree::SortOrder order);
        bool IsSearching() const { return typing_.Active; }
        bool InputText(const QString& text, bool alt = false);
        void SearchText(const std::wstring& text);
        std::function<bool(const std::wstring&, bool)> routeText;
        std::function<void(const std::wstring&, const tree::TreeSelectionValidation::Context&)> selected;
        std::function<void(DWORD)> error;
        std::function<void()> activated;
        std::function<void()> toggle;
        std::function<bool(QKeyEvent*)> panelKey;
        QString retryLabel;
        std::wstring pressAction;
        unsigned typingPolicy = 0;
        SalAccessibleNode AccessibleSelf() const override;
        int AccessibleChildCount() const override { return static_cast<int>(visible_.size()); }
        SalAccessibleNode AccessibleChild(int index) const override;
        bool AccessibleDoDefaultAction(int index) override;

    protected:
        bool event(QEvent* event) override;
        void paintEvent(QPaintEvent*) override;
        void mousePressEvent(QMouseEvent*) override;
        void mouseDoubleClickEvent(QMouseEvent*) override;
        void mouseMoveEvent(QMouseEvent*) override;
        void mouseReleaseEvent(QMouseEvent*) override;
        void dragEnterEvent(QDragEnterEvent*) override;
        void dragMoveEvent(QDragMoveEvent*) override;
        void dragLeaveEvent(QDragLeaveEvent*) override;
        void dropEvent(QDropEvent*) override;
        void wheelEvent(QWheelEvent*) override;
        void resizeEvent(QResizeEvent*) override;
        void keyPressEvent(QKeyEvent* event) override;
        void focusInEvent(QFocusEvent* event) override;
        void focusOutEvent(QFocusEvent* event) override;
        void inputMethodEvent(QInputMethodEvent* event) override;

    private:
        void RequestBranches();
        void SubmitSelection(std::uint64_t now);
        void Drain();
        void Render();
        void LayoutBars();
        void EnsureVisible(int row);
        int CurrentRow() const;
        void Select(int row);
        void Expand(int row, bool expanded);
        void Type(const std::wstring& text, unsigned editCommand = 0);
        void QueueSelection();
        void CheckSelection();
        int ItemAt(const QPoint& pos) const;
        void TrackDrop(QDropEvent* event, bool drop);
        void EndDrop();
        QRect Interior() const;
        struct Row
        {
            std::uint64_t id;
            int depth;
            std::wstring label;
            bool retry;
        };
        std::vector<Row> visible_;
        input::TreeTypingCursor typing_;
        QtScrollBar* vertical_;
        QtScrollBar* horizontal_;
        int top_ = 0, offset_ = 0, contentWidth_ = 0, indent_, barWidth_, wheelDelta_ = 0;
        std::wstring restoreTop_;
        QPoint dragPress_;
        bool menuPress_ = false;
        std::uint64_t pressedNode_ = 0, dropNode_ = 0, hoverEpoch_ = 0;
        Qt::MouseButton pressedButton_ = Qt::NoButton;
        bool trackingDrop_ = false;
        bool sourceDragging_ = false;
        std::wstring dropPath_;
        std::vector<tree::Listing> delayedResults_;
        bool drainLater_ = false;
        tree::FolderTreeModel model_;
        std::uint64_t pair_ = 0, lifetime_ = 0, activation_ = 0;
        bool hideHidden_ = false;
        std::wstring error_;
        std::set<std::uint64_t> reading_;
        std::unique_ptr<tree::FollowController> follow_;
        std::optional<tree::TreeSelectionValidation> liveness_;
        tree::TreeSelectionValidation::Context selectionContext_;
        QTimer* validationTimer_;
        std::function<void(DWORD)> validation_;
        std::unique_ptr<tree::FolderTreeService> service_;
        QtGdiText text_;
        QImage folderIcon_;
        int rowHeight_;
    };
}
