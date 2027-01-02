// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtFolderTreePane.h"
#include "QtPanel.h"
#include "../controls/QtControlPainter.h"
#include "../controls/QtScrollBar.h"
#include "../platform/QtDpiImage.h"
#include "../platform/QtPlatformServices.h"
#include "../platform/QtShellIcons.h"
#include "common/PanelSort.h"
#include "common/PathModel.h"
#include "common/FolderTreeSearch.h"
#include "common/ui/DialogPalette.h"
#include "common/ui/TreeViewMetrics.h"

#include <QKeyEvent>
#include <QInputMethodEvent>
#include <QDragEnterEvent>
#include <QMimeData>
#include <QPointer>
#include <QMouseEvent>
#include <QGuiApplication>
#include <QStyleHints>
#include <QTimer>
#include <chrono>

namespace sally::qt
{
    namespace
    {
        std::uint64_t Now()
        {
            using namespace std::chrono;
            return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
        }

        QColor Color(SalRgb rgb) { return QColor(rgb.R, rgb.G, rgb.B); }

        unsigned SearchEditKey(int key)
        {
            switch (key)
            {
            case Qt::Key_Up:
                return CM_PANEL_SEARCH_PREVIOUS;
            case Qt::Key_Down:
                return CM_PANEL_SEARCH_NEXT;
            case Qt::Key_Home:
                return CM_PANEL_SEARCH_FIRST;
            case Qt::Key_End:
                return CM_PANEL_SEARCH_LAST;
            case Qt::Key_PageUp:
                return CM_PANEL_SEARCH_PAGEUP;
            case Qt::Key_PageDown:
                return CM_PANEL_SEARCH_PAGEDOWN;
            case Qt::Key_Backspace:
                return CM_PANEL_SEARCH_ERASE;
            case Qt::Key_Left:
                return CM_PANEL_SEARCH_LEFT;
            case Qt::Key_Right:
                return CM_PANEL_SEARCH_COMPLETE;
            default:
                return 0;
            }
        }
    }

    QtFolderTreePane::QtFolderTreePane(const QtPanelColors& colors, QWidget* parent)
        : QWidget(parent), vertical_(new QtScrollBar(true, this, true)), horizontal_(new QtScrollBar(false, this, true)),
          indent_(std::max(sally::ui::TreeMinimumIndent, colors.folderIcon.size + 3)), barWidth_(colors.vScrollWidth),
          validationTimer_(new QTimer(this)), text_(colors.envFont), rowHeight_(sally::ui::TreeRowHeight(text_.Metrics().height, colors.folderIcon.size))
    {
        setObjectName(QStringLiteral("folderTree"));
        setFocusPolicy(Qt::StrongFocus);
        setAcceptDrops(true);
        setAttribute(Qt::WA_InputMethodEnabled);
        setAttribute(Qt::WA_OpaquePaintEvent);
        connect(validationTimer_, &QTimer::timeout, this, [this]
                { CheckSelection(); });
        vertical_->setObjectName("vScrollBar");
        horizontal_->setObjectName("hScrollBar");
        vertical_->SetMetrics(barWidth_, ScrollBarMinThumb96);
        horizontal_->SetMetrics(colors.hScrollHeight, ScrollBarMinThumb96);
        vertical_->SetScrolled([this](PaneScroll code, int pos)
                               { ScrollVertical(code, pos); });
        horizontal_->SetScrolled([this](PaneScroll code, int pos)
                                 {
        offset_ = PaneHScrollOffset(offset_, contentWidth_, Interior().width(), rowHeight_, code, pos);
        LayoutBars(); });
        const auto& icon = colors.folderIcon;
        std::vector<SalRgb> pixels(icon.argb.size(), QtControls().Colors().window);
        if (QtDrawAlphaListIcon(icon, false, pixels))
        {
            folderIcon_ = QImage(icon.size, icon.size, QImage::Format_RGB32);
            for (int y = 0; y < icon.size; ++y)
                for (int x = 0; x < icon.size; ++x)
                    folderIcon_.setPixelColor(x, y, Color(pixels[y * icon.size + x]));
        }
    }

    QtFolderTreePane::~QtFolderTreePane()
    {
        if (service_)
            service_->CloseAndWait(std::chrono::seconds(2));
    }

    void QtFolderTreePane::Open(const tabs::TabRecord& tab, bool hideHidden)
    {
        Park();
        pair_ = tab.PairKey;
        lifetime_ = tab.Lifetime;
        ++activation_;
        hideHidden_ = hideHidden;
        if (!service_)
        {
#ifdef _WIN32
            auto reader = tree::MakeWin32TreeReader();
#else
            auto reader = tree::MakePosixTreeReader();
#endif
            service_ = std::make_unique<tree::FolderTreeService>(std::move(reader), [this]
                                                                 { QMetaObject::invokeMethod(this, [this]
                                                                                             { Drain(); }, Qt::QueuedConnection); });
        }
        follow_ = std::make_unique<tree::FollowController>(pair_, activation_);
        follow_->SetVisible(true);
        model_.SetSort({tab.SortType == stTime ? tree::SortKey::Modified : tree::SortKey::Name, tab.ReverseSort});
        model_.Reveal(tab.Primary);
        liveness_.emplace(pair_, activation_);
        liveness_->Select(model_.Selected(), Now());
        validationTimer_->start(1000);
        model_.RestoreExpansion(tab.ExpandedFolders);
        restoreTop_ = tab.TreeTopFolder;
        Render();
        if (tab.TreeTopFolder.empty())
            EnsureVisible(CurrentRow());
        RequestBranches();
    }

    void QtFolderTreePane::Capture(tabs::TabRecord& tab) const
    {
        tab.Primary = model_.Selected();
        tab.ExpandedFolders = model_.ExpandedPaths();
        const auto* first = top_ < static_cast<int>(visible_.size()) ? model_.Find(visible_[top_].id) : nullptr;
        tab.TreeTopFolder = !restoreTop_.empty() ? restoreTop_ : first ? first->Path
                                                                       : std::wstring();
    }

    std::wstring QtFolderTreePane::ActionPath(bool finishTyping)
    {
        const int row = CurrentRow();
        if (row < 0)
            return {};
        const auto path = model_.Find(visible_[row].id)->Path;
        if (finishTyping && typing_.Active)
            Select(row);
        return path;
    }

    std::wstring QtFolderTreePane::ActionPath() const
    {
        const int row = CurrentRow();
        return row < 0 ? std::wstring() : model_.Find(visible_[row].id)->Path;
    }

    void QtFolderTreePane::Park()
    {
        if (service_ && follow_)
            service_->Cancel(pair_, activation_);
        follow_.reset();
        liveness_.reset();
        validationTimer_->stop();
        validation_ = {};
        error_.clear();
        reading_.clear();
        visible_.clear();
        typing_.End();
        model_.Clear();
        restoreTop_.clear();
        top_ = offset_ = wheelDelta_ = 0;
        pressedNode_ = dropNode_ = 0;
        menuPress_ = false;
        dropPath_.clear();
        delayedResults_.clear();
        trackingDrop_ = false;
        ++hoverEpoch_;
    }

    void QtFolderTreePane::ValidateExit(std::function<void()> validated)
    {
        if (typing_.Active)
        {
            if (const auto* node = model_.Find(typing_.Node))
                model_.Reveal(node->Path);
            typing_.End();
        }
        ValidateFolder(model_.Selected(), [this, validated = std::move(validated)](DWORD code)
                       {
        if (!code)
            validated();
        else if (error)
            error(code); });
    }

    void QtFolderTreePane::RevealFolder(const std::wstring& folder)
    {
        restoreTop_.clear();
        typing_.End();
        model_.Reveal(folder);
        if (liveness_)
            liveness_->Select(model_.Selected(), Now());
        Render();
        EnsureVisible(CurrentRow());
        RequestBranches();
    }

    void QtFolderTreePane::ValidateFolder(const std::wstring& folder, std::function<void(DWORD)> completed)
    {
        if (!follow_)
            return;
        validation_ = std::move(completed);
        const auto now = Now();
        follow_->Select(folder, now, true);
        SubmitSelection(now);
    }

    void QtFolderTreePane::SubmitSelection(std::uint64_t now)
    {
        if (auto request = follow_->Due(now))
        {
            request->ValidateOnly = true;
            if (service_->Submit(*request))
                follow_->Started(*request);
            else
            {
                auto done = std::move(validation_);
                validation_ = {};
                if (done)
                    done(ERROR_NOT_ENOUGH_MEMORY);
                else if (error)
                    error(ERROR_NOT_ENOUGH_MEMORY);
            }
        }
    }

    void QtFolderTreePane::QueueSelection()
    {
        validation_ = {};
        error_.clear();
        if (validationContext)
            selectionContext_ = validationContext();
        if (liveness_)
            liveness_->Select(model_.Selected(), Now());
        const auto now = Now();
        follow_->Select(model_.Selected(), now);
        QTimer::singleShot(150, Qt::PreciseTimer, this, [this, epoch = activation_, generation = follow_->Generation(), due = now + 150]
                           {
        if (follow_ && activation_ == epoch && follow_->Generation() == generation)
            SubmitSelection(std::max(Now(), due)); });
    }

    void QtFolderTreePane::CheckSelection()
    {
        if (!liveness_ || !service_ || !validationContext)
            return;
        const auto now = Now();
        liveness_->SetContext(validationContext(), now);
        if (auto request = liveness_->Due(now); request && service_->Submit(*request))
            liveness_->Started(*request);
    }

    void QtFolderTreePane::RequestBranches()
    {
        for (const auto id : model_.BranchDemand())
        {
            if (reading_.count(id))
                continue;
            auto request = model_.Prepare(id, pair_, activation_);
            if (!service_->Submit(request))
                break;
            model_.Started(request);
            reading_.insert(id);
        }
        if (reading_.empty() && !restoreTop_.empty())
        {
            restoreTop_.clear();
            EnsureVisible(CurrentRow());
        }
    }

    void QtFolderTreePane::Drain()
    {
        if (!service_)
            return;
        if (held && held())
        {
            if (!std::exchange(drainLater_, true))
                QTimer::singleShot(100, this, [this] {
                    drainLater_ = false;
                    Drain();
                });
            return;
        }
        if (service_->TakeDeliveryFailure())
        {
            reading_.clear();
            if (error)
                error(ERROR_NOT_ENOUGH_MEMORY);
        }
        bool changed = false;
        auto results = service_->Drain();
        if (!delayedResults_.empty() && !trackingDrop_ && !sourceDragging_)
        {
            delayedResults_.insert(delayedResults_.end(), std::make_move_iterator(results.begin()), std::make_move_iterator(results.end()));
            results.clear();
            results.swap(delayedResults_);
        }
        for (auto& result : results)
        {
            if (!follow_ || result.Identity.Pair != pair_ || result.Identity.Lifetime != activation_)
                continue;
            if ((trackingDrop_ || sourceDragging_) && (!dropNode_ || result.Identity.Branch != dropNode_ || result.Identity.Files))
            {
                delayedResults_.push_back(std::move(result));
                continue;
            }
            if (!result.Identity.Files)
            {
                reading_.erase(result.Identity.Branch);
                changed |= model_.Complete(result, hideHidden_);
            }
            else if (result.Identity.Branch && liveness_ && validationContext)
            {
                liveness_->SetContext(validationContext(), Now());
                using Outcome = tree::TreeSelectionValidation::Outcome;
                const auto outcome = liveness_->Complete(result, Now());
                if (outcome == Outcome::Recovered || outcome == Outcome::Healthy)
                    error_.clear();
                if (outcome == Outcome::Recovered)
                {
                    RevealFolder(result.Identity.Path);
                    FolderChanged(result.Identity.Path);
                    QueueSelection();
                }
                else if (outcome == Outcome::ProbeParent)
                    CheckSelection();
                else if (outcome == Outcome::Failed)
                {
                    error_ = result.Identity.Path + L": " + QtPlatformErrorText(result.Error);
                    if (validationError)
                        validationError(error_);
                }
            }
            else if (!result.Identity.Branch && follow_->Complete(result))
            {
                auto done = std::move(validation_);
                validation_ = {};
                if (done)
                    done(result.Error);
                else if (result.Error != ERROR_SUCCESS)
                {
                    if (error)
                        error(result.Error);
                }
                else if (selected)
                    selected(follow_->Accepted(), selectionContext_);
            }
        }
        if (changed)
            Render();
        RequestBranches();
    }

    QRect QtFolderTreePane::Interior() const
    {
        return rect().adjusted(2, 2, -2 - (vertical_->isHidden() ? 0 : barWidth_), -2 - (horizontal_->isHidden() ? 0 : barWidth_));
    }

    void QtFolderTreePane::ScrollVertical(PaneScroll code, int position)
    {
        restoreTop_.clear();
        top_ = PaneVScrollTop(top_, static_cast<int>(visible_.size()), std::max(1, Interior().height() / rowHeight_), code, position);
        LayoutBars();
    }

    void QtFolderTreePane::LayoutBars()
    {
        const int count = static_cast<int>(visible_.size()), w = std::max(1, width() - 4), h = std::max(1, height() - 4);
        bool v = count > h / rowHeight_;
        const bool hor = contentWidth_ > w - (v ? barWidth_ : 0);
        v = count > (h - (hor ? barWidth_ : 0)) / rowHeight_;
        vertical_->setVisible(v);
        horizontal_->setVisible(hor);
        const QRect inside = Interior();
        const int page = std::max(1, inside.height() / rowHeight_);
        top_ = std::clamp(top_, 0, std::max(0, count - page));
        offset_ = std::clamp(offset_, 0, std::max(0, contentWidth_ - inside.width()));
        vertical_->setGeometry(inside.right() + 1, 2, barWidth_, inside.height());
        horizontal_->setGeometry(2, inside.bottom() + 1, inside.width(), barWidth_);
        vertical_->SetInfo({0, std::max(0, count - 1), page, top_});
        horizontal_->SetInfo(PaneHScrollInfo(offset_, contentWidth_, inside.width()));
        update();
    }

    void QtFolderTreePane::Render()
    {
        const int prior = CurrentRow();
        const bool keepVisible = prior >= top_ && prior < top_ + std::max(1, Interior().height() / rowHeight_);
        const auto anchor = top_ > 0 && top_ < static_cast<int>(visible_.size()) ? visible_[top_].id : 0;
        visible_.clear();
        contentWidth_ = 0;
        const auto saved = restoreTop_.empty() ? 0 : model_.FindPath(restoreTop_);
        int restored = -1;
        std::map<std::uint64_t, int> depths;
        for (auto id : model_.DisplayedNodes())
        {
            const auto& node = *model_.Find(id);
            int depth = node.ParentId ? depths.at(node.ParentId) + 1 : 0;
            depths.emplace(id, depth);
            auto add = [&](std::wstring label, bool retry)
            {
                contentWidth_ = std::max(contentWidth_, (depth + 1) * indent_ + folderIcon_.width() + text_.PlainWidth(label) + 4);
                visible_.push_back({id, depth, std::move(label), retry});
            };
            if (anchor && anchor == id)
                top_ = static_cast<int>(visible_.size());
            if (saved && saved == id)
                restored = static_cast<int>(visible_.size());
            add(node.ParentId ? PathLeaf(NativePathFlavor(), node.Path) : node.Path, false);
            if (node.Expanded && node.Error)
            {
                ++depth;
                add(retryLabel.toStdWString() + L": " + QtPlatformErrorText(node.Error), true);
            }
        }
        if (typing_.Active && CurrentRow() < 0)
            typing_.End();
        if (restored >= 0)
            top_ = restored;
        LayoutBars();
        if (restored >= 0 && top_ == restored)
            restoreTop_.clear();
        else if (restored < 0 && keepVisible && !trackingDrop_ && !sourceDragging_)
            EnsureVisible(CurrentRow());
    }

    int QtFolderTreePane::CurrentRow() const
    {
        const auto id = typing_.Active ? typing_.Node : model_.FindPath(model_.Selected());
        const auto it = std::find_if(visible_.begin(), visible_.end(), [id](const Row& r)
                                     { return !r.retry && r.id == id; });
        return it == visible_.end() ? -1 : static_cast<int>(it - visible_.begin());
    }

    void QtFolderTreePane::EnsureVisible(int row)
    {
        if (row < 0 || row >= static_cast<int>(visible_.size()))
            return;
        const int page = std::max(1, Interior().height() / rowHeight_);
        top_ = std::clamp(top_, row - page + 1, row);
        LayoutBars();
    }

    void QtFolderTreePane::Select(int row)
    {
        restoreTop_.clear();
        if (row < 0 || row >= static_cast<int>(visible_.size()))
            return;
        auto* node = model_.Find(visible_[row].id);
        if (!node)
            return;
        if (visible_[row].retry)
        {
            node->Dirty = true;
            RequestBranches();
            return;
        }
        typing_.End();
        model_.Reveal(node->Path);
        EnsureVisible(row);
        QueueSelection();
    }

    void QtFolderTreePane::Expand(int row, bool expanded)
    {
        restoreTop_.clear();
        if (row < 0 || row >= static_cast<int>(visible_.size()))
            return;
        auto* node = model_.Find(visible_[row].id);
        if (!node || visible_[row].retry)
            return;
        if (!expanded)
        {
            const int selected = CurrentRow();
            if (selected > row)
                for (auto* child = model_.Find(visible_[selected].id); child && child->ParentId; child = model_.Find(child->ParentId))
                    if (child->ParentId == node->Id)
                    {
                        Select(row);
                        break;
                    }
        }
        node->Expanded = expanded;
        Render();
        RequestBranches();
    }

    bool QtFolderTreePane::InputText(const QString& text, bool alt)
    {
        if (text.isEmpty() || !text.isValidUtf16() || !routeText ||
            std::any_of(text.begin(), text.end(), [](QChar ch)
                        { return ch.unicode() < 0x20 || ch.unicode() == 0x7f; }))
            return false;
        return routeText(text.toStdWString(), alt);
    }

    void QtFolderTreePane::SearchText(const std::wstring& text)
    {
        for (size_t pos = 0; pos < text.size();)
        {
            const auto character = input::NextTypingCharacter(text, pos);
            Type(character);
            pos += character.size();
        }
    }

    void QtFolderTreePane::inputMethodEvent(QInputMethodEvent* e)
    {
        if (!e->commitString().isEmpty())
            InputText(e->commitString());
        e->accept();
    }

    void QtFolderTreePane::Type(const std::wstring& added, unsigned editCommand)
    {
        restoreTop_.clear();
        const int at = CurrentRow();
        if (at < 0)
            return;
        typing_.Start(visible_[at].id, typingPolicy);
        const tree::FolderTreeSearch search(model_, typing_, QtPlatformMaskFolds().foldChar);
        if (editCommand)
            search.Edit(editCommand, Interior().height() / rowHeight_);
        search.Type(added);
        const auto* node = model_.Find(typing_.Node);
        if (node && typing_.Follow == input::TreeTypingFollow::Delayed && model_.Selected() != node->Path)
        {
            model_.Reveal(node->Path);
            QueueSelection();
        }
        EnsureVisible(CurrentRow());
    }

    void QtFolderTreePane::SetSort(tree::SortOrder order)
    {
        if (model_.Sorting() != order)
        {
            model_.SetSort(order);
            Render();
            EnsureVisible(CurrentRow());
        }
    }

    SalAccessibleNode QtFolderTreePane::AccessibleSelf() const
    {
        auto node = AccessibleSurface(SalAccessibleRole::Outline, accessibleName().toStdWString(), {0, 0, width(), height()});
        node.state.focusable = true;
        node.state.focused = hasFocus();
        return node;
    }

    SalAccessibleNode QtFolderTreePane::AccessibleChild(int index) const
    {
        if (index < 0 || index >= AccessibleChildCount())
            return {};
        const auto& row = visible_[index];
        const QRect inside = Interior();
        const QRect r(inside.x() + (row.depth + 1) * indent_ - offset_, inside.y() + (index - top_) * rowHeight_,
                      folderIcon_.width() + text_.PlainWidth(row.label) + 4, rowHeight_ - 1);
        auto node = AccessibleSurface(SalAccessibleRole::OutlineItem, row.label, {r.left(), r.top(), r.right() + 1, r.bottom() + 1});
        const auto* folder = model_.Find(row.id);
        node.state.selected = !row.retry && (typing_.Active ? row.id == typing_.Node : folder && model_.Selected() == folder->Path);
        node.state.expandable = !row.retry && folder && (!folder->Loaded || !folder->Children.empty());
        node.state.expanded = node.state.expandable && folder->Expanded;
        node.state.focused = hasFocus() && node.state.selected;
        node.state.focusable = true;
        node.state.invisible = !r.intersects(inside);
        node.defaultAction = pressAction;
        node.value = std::to_wstring(row.depth);
        return node;
    }

    bool QtFolderTreePane::AccessibleDoDefaultAction(int index)
    {
        if (index < 0 || index >= AccessibleChildCount())
            return false;
        setFocus();
        Select(index);
        return true;
    }

    void QtFolderTreePane::paintEvent(QPaintEvent*)
    {
        if (size().isEmpty())
            return;
        const auto& controls = QtControls();
        const auto& colors = controls.Colors();
        QImage image = MakePaintImage(size(), devicePixelRatioF());
        image.fill(Color(colors.window));
        controls.TreeViewFrame(image, rect());
        const QRect inner = Interior();
        if (!inner.isEmpty())
        {
            QImage cell = CopyLogicalRect(image, inner);
            cell.fill(Color(colors.window));
            const int chosen = CurrentRow();
            for (int i = top_, y = 0; i < AccessibleChildCount() && y < inner.height(); ++i, y += rowHeight_)
            {
                const auto& row = visible_[i];
                const auto* node = model_.Find(row.id);
                const int x = (row.depth + 1) * indent_ - offset_, cy = y + (rowHeight_ - 1) / 2;
                int branch = x - (indent_ + 1) / 2;
                const auto dot = Color(colors.systemGrayText).rgb();
                const int lineY = (cy + 2) & ~1;
                for (int dx = x; dx >= branch; dx -= 2)
                    SetLogicalPixel(cell, dx, lineY, dot);
                for (auto* n = node; n && n->ParentId; n = model_.Find(n->ParentId), branch -= indent_)
                {
                    const bool more = model_.Find(n->ParentId)->Children.back() != n->Id;
                    const int bottom = more ? y + rowHeight_ : lineY;
                    if (more || n == node)
                        for (int dy = y; dy < bottom; dy += 2)
                            SetLogicalPixel(cell, branch, dy, dot);
                }
                if (!row.retry)
                {
                    if (!node->Loaded || !node->Children.empty())
                        controls.TreeViewGlyph(cell, QRect(x - indent_, y, indent_, rowHeight_ - 1), node->Expanded);
                    if (!folderIcon_.isNull())
                        QPainter(&cell).drawImage(x, cy - folderIcon_.height() / 2, folderIcon_);
                }
                const bool drop = dropNode_ && !row.retry && row.id == dropNode_;
                const bool active = drop || (i == chosen && hasFocus() && !dropNode_);
                const QRect label(x + folderIcon_.width(), y, text_.PlainWidth(row.label) + 4, rowHeight_ - 1);
                if (i == chosen || drop)
                    QPainter(&cell).fillRect(label, Color(active        ? colors.highlight
                                                          : colors.dark ? DialogDarkInactiveSelection
                                                                        : colors.systemFace));
                text_.DrawPlain(cell, label.x() + 2, y + (rowHeight_ - 1 - text_.Metrics().height) / 2, row.label,
                                Color(active ? colors.highlightText : colors.windowText));
                if (active && !drop)
                    controls.FocusRect(cell, label);
            }
            QPainter(&image).drawImage(inner.topLeft(), cell);
        }
        QPainter(this).drawImage(0, 0, image);
    }

    bool QtFolderTreePane::event(QEvent* event)
    {
        if (event->type() == QEvent::KeyPress && panelKey)
        {
            auto* key = static_cast<QKeyEvent*>(event);
            if (panelKey(key))
                return true;
        }
        return QWidget::event(event);
    }

    void QtFolderTreePane::keyPressEvent(QKeyEvent* e)
    {
        const int at = CurrentRow();
        if (at < 0)
            return;
        const auto* node = model_.Find(visible_[at].id);
        const auto modifiers = e->modifiers() & ~Qt::KeypadModifier;
        if (e->key() == Qt::Key_E && e->modifiers() == (Qt::ControlModifier | Qt::ShiftModifier) && toggle)
            toggle();
        else if ((modifiers & (Qt::ControlModifier | Qt::AltModifier)) == Qt::AltModifier)
        {
            QString text = e->text();
            if (text.isEmpty() && e->key() >= Qt::Key_A && e->key() <= Qt::Key_Z)
                text = QChar(static_cast<char16_t>(((modifiers & Qt::ShiftModifier) ? 'A' : 'a') + e->key() - Qt::Key_A));
            else if (text.isEmpty() && e->key() >= Qt::Key_0 && e->key() <= Qt::Key_9 && !(modifiers & Qt::ShiftModifier))
                text = QChar(static_cast<char16_t>(e->key()));
            if (!InputText(text, true))
                e->ignore();
        }
        else if (e->modifiers() & (Qt::ControlModifier | Qt::AltModifier))
            e->ignore();
        else if (typing_.Active && e->key() == Qt::Key_Escape)
            Select(at);
        else if (const unsigned edit = SearchEditKey(e->key()); typing_.Active && edit && modifiers == Qt::NoModifier)
            Type({}, edit);
        else if (e->key() == Qt::Key_Right || e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)
            ExpandOrEnter();
        else if (e->key() == Qt::Key_Left)
            CollapseOrParent();
        else if (e->key() == Qt::Key_Up || e->key() == Qt::Key_Down)
            Select(std::clamp(at + (e->key() == Qt::Key_Up ? -1 : 1), 0, AccessibleChildCount() - 1));
        else if (e->key() == Qt::Key_Home || e->key() == Qt::Key_End)
            Select(e->key() == Qt::Key_Home ? 0 : AccessibleChildCount() - 1);
        else if (e->key() == Qt::Key_PageUp || e->key() == Qt::Key_PageDown)
        {
            const int page = std::max(1, Interior().height() / rowHeight_ - 1);
            Select(std::clamp(at + (e->key() == Qt::Key_PageUp ? -page : page), 0, AccessibleChildCount() - 1));
        }
        else if (!InputText(e->text()))
            e->ignore();
    }

    void QtFolderTreePane::mousePressEvent(QMouseEvent* e)
    {
        pressedNode_ = 0;
        menuPress_ = false;
        if ((e->button() != Qt::LeftButton && e->button() != Qt::RightButton) || !Interior().contains(e->position().toPoint()))
            return;
        setFocus(Qt::MouseFocusReason);
        menuPress_ = e->button() == Qt::RightButton;
        dragPress_ = e->position().toPoint();
        const int row = top_ + (e->position().toPoint().y() - Interior().y()) / rowHeight_;
        if (row >= AccessibleChildCount())
            return;
        const auto& item = visible_[row];
        const int x = e->position().toPoint().x() - Interior().x() + offset_;
        if (e->button() == Qt::LeftButton && !item.retry && x >= item.depth * indent_ && x < (item.depth + 1) * indent_)
            Expand(row, !model_.Find(item.id)->Expanded);
        else if (ItemAt(e->position().toPoint()) == row)
        {
            if (!item.retry && model_.Find(item.id)->ParentId)
            {
                pressedButton_ = e->button();
                pressedNode_ = item.id;
            }
            if (item.retry)
                menuPress_ = false;
            Select(row);
        }
    }

    int QtFolderTreePane::ItemAt(const QPoint& pos) const
    {
        const auto inside = Interior();
        if (!inside.contains(pos))
            return -1;
        const int row = top_ + (pos.y() - inside.y()) / rowHeight_;
        if (row >= AccessibleChildCount())
            return -1;
        const auto& item = visible_[row];
        const int x = pos.x() - inside.x() + offset_ - (item.depth + 1) * indent_;
        return x >= 0 && x < folderIcon_.width() + text_.PlainWidth(item.label) + 4 ? row : -1;
    }

    void QtFolderTreePane::FolderChanged(const std::wstring& path)
    {
        if (auto* node = model_.Find(model_.FindPath(path)))
        {
            node->Dirty = true;
            ++node->Generation;
            RequestBranches();
        }
    }

    void QtFolderTreePane::Refresh()
    {
        if (!follow_)
            return;
        model_.DirtyAll();
        error_.clear();
        if (liveness_)
            liveness_->Select(model_.Selected(), Now());
        CheckSelection();
        RequestBranches();
    }

    void QtFolderTreePane::NavigateTo(const std::wstring& folder)
    {
        if (!follow_)
            return;
        error_.clear();
        RevealFolder(folder);
        QueueSelection();
    }

    void QtFolderTreePane::ExpandOrEnter()
    {
        const int at = CurrentRow();
        if (at < 0)
            return;
        const auto* node = model_.Find(visible_[at].id);
        if (!node)
            return;
        if (node->Expanded && !node->Children.empty())
            Select(at + 1);
        else
        {
            if (typing_.Active)
                Select(at);
            if (!node->Loaded || !node->Children.empty())
                Expand(at, true);
        }
    }

    void QtFolderTreePane::CollapseOrParent()
    {
        const int at = CurrentRow();
        if (at < 0)
            return;
        const auto* node = model_.Find(visible_[at].id);
        if (!node)
            return;
        if (node->Expanded)
            Expand(at, false);
        else if (node->ParentId)
        {
            auto it = std::find_if(visible_.begin(), visible_.end(), [&](const Row& r) { return r.id == node->ParentId; });
            if (it != visible_.end())
                Select(static_cast<int>(it - visible_.begin()));
        }
    }

    void QtFolderTreePane::Refollow()
    {
        if (follow_)
            QueueSelection();
    }

    void QtFolderTreePane::EndTyping()
    {
        if (!typing_.Active)
            return;
        typing_.End();
        Render();
    }

    void QtFolderTreePane::SetHideHidden(bool hide)
    {
        if (hide == hideHidden_)
            return;
        hideHidden_ = hide;
        Refresh();
    }

    std::wstring QtFolderTreePane::Error() const
    {
        if (!error_.empty())
            return error_;
        for (const auto* node = model_.Find(model_.FindPath(model_.Selected())); node; node = model_.Find(node->ParentId))
            if (node->Error != ERROR_SUCCESS)
                return node->Path + L": " + QtPlatformErrorText(node->Error);
        return {};
    }

    void QtFolderTreePane::mouseMoveEvent(QMouseEvent* e)
    {
        if (menuPress_ && (e->buttons() & Qt::RightButton) &&
            (e->position().toPoint() - dragPress_).manhattanLength() >= QGuiApplication::styleHints()->startDragDistance())
            menuPress_ = false;
        if (!pressedNode_ || !(e->buttons() & pressedButton_) || !startDrag ||
            (e->position().toPoint() - dragPress_).manhattanLength() < QGuiApplication::styleHints()->startDragDistance())
            return;
        auto* node = model_.Find(pressedNode_);
        pressedNode_ = 0;
        menuPress_ = false;
        if (node && node->ParentId)
        {
            const auto path = node->Path;
            QTimer::singleShot(0, this, [this, epoch = activation_, id = node->Id, button = pressedButton_, path]
                               {
                const auto* current = model_.Find(id);
                if (!follow_ || epoch != activation_ || !current || current->Path != path || !(QGuiApplication::mouseButtons() & button))
                    return;
                QPointer<QtFolderTreePane> self(this);
                sourceDragging_ = true;
                startDrag(path, button);
                if (self)
                {
                    sourceDragging_ = false;
                    Drain();
                } });
        }
    }

    void QtFolderTreePane::mouseReleaseEvent(QMouseEvent* e)
    {
        pressedNode_ = 0;
        if (e->button() == Qt::RightButton && std::exchange(menuPress_, false) && contextMenu)
            contextMenu(e->globalPosition().toPoint());
    }

    QPoint QtFolderTreePane::ContextMenuPoint() const
    {
        const auto inside = Interior();
        for (int row = 0; row < AccessibleChildCount(); ++row)
            if (visible_[row].id == ActionCursor().first)
            {
                const QPoint at(inside.x() + (visible_[row].depth + 1) * indent_ - offset_, inside.y() + (row - top_ + 1) * rowHeight_);
                return mapToGlobal(QPoint(std::clamp(at.x(), inside.left(), inside.right()), std::clamp(at.y(), inside.top(), inside.bottom())));
            }
        return mapToGlobal(inside.topLeft());
    }

    void QtFolderTreePane::TrackDrop(QDropEvent* e, bool drop)
    {
        trackingDrop_ = true;
        const auto row = ItemAt(e->position().toPoint());
        const auto* node = row >= 0 && !visible_[row].retry ? model_.Find(visible_[row].id) : nullptr;
        if (drop && (!node || node->Id != dropNode_ || node->Path != dropPath_))
        {
            e->setDropAction(Qt::IgnoreAction);
            e->ignore();
            return;
        }
        const auto hit = node && tree::AcceptsDrop(*node) ? node->Id : 0;
        const auto path = hit ? node->Path : std::wstring();
        QPointer<QtFolderTreePane> self(this);
        if (dragOver)
            dragOver(e, path, drop);
        if (!self)
            return;
        const auto id = hit && e->isAccepted() ? hit : 0;
        if (id != dropNode_)
        {
            dropNode_ = id;
            dropPath_ = id ? path : std::wstring();
            const auto epoch = ++hoverEpoch_;
            if (id && !drop)
                QTimer::singleShot(700, this, [this, epoch, id]
                                   {
                    if (hoverEpoch_ != epoch || !trackingDrop_)
                        return;
                    if (auto* current = model_.Find(id); current && !current->Expanded)
                    {
                        current->Expanded = true;
                        Render();
                        RequestBranches();
                    } });
            update();
        }
    }

    void QtFolderTreePane::EndDrop()
    {
        ++hoverEpoch_;
        trackingDrop_ = false;
        dropNode_ = 0;
        dropPath_.clear();
        update();
        QTimer::singleShot(0, this, [this]
                           { Drain(); });
        if (dragEnded)
            dragEnded();
    }

    void QtFolderTreePane::dragEnterEvent(QDragEnterEvent* e)
    {
        TrackDrop(e, false);
        if (!e->isAccepted() && e->mimeData()->hasUrls())
        {
            e->setDropAction(Qt::IgnoreAction);
            e->accept();
        }
        if (!e->isAccepted())
            EndDrop();
    }
    void QtFolderTreePane::dragMoveEvent(QDragMoveEvent* e) { TrackDrop(e, false); }
    void QtFolderTreePane::dragLeaveEvent(QDragLeaveEvent* e)
    {
        EndDrop();
        e->accept();
    }
    void QtFolderTreePane::dropEvent(QDropEvent* e)
    {
        QPointer<QtFolderTreePane> self(this);
        TrackDrop(e, true);
        if (self)
            EndDrop();
    }

    void QtFolderTreePane::mouseDoubleClickEvent(QMouseEvent* e)
    {
        const int row = top_ + (e->position().toPoint().y() - Interior().y()) / rowHeight_;
        if (e->button() == Qt::LeftButton && Interior().contains(e->position().toPoint()) && row < AccessibleChildCount() &&
            !visible_[row].retry && e->position().x() >= Interior().x() + (visible_[row].depth + 1) * indent_ - offset_)
            Expand(row, !model_.Find(visible_[row].id)->Expanded);
    }

    void QtFolderTreePane::wheelEvent(QWheelEvent* e)
    {
        restoreTop_.clear();
        wheelDelta_ += e->angleDelta().y();
        top_ -= (wheelDelta_ / 120) * QGuiApplication::styleHints()->wheelScrollLines();
        wheelDelta_ %= 120;
        LayoutBars();
        e->accept();
    }

    void QtFolderTreePane::resizeEvent(QResizeEvent*) { LayoutBars(); }

    void QtFolderTreePane::focusInEvent(QFocusEvent* e)
    {
        QWidget::focusInEvent(e);
        if (activated)
            activated();
        update();
    }

    void QtFolderTreePane::focusOutEvent(QFocusEvent* e)
    {
        QWidget::focusOutEvent(e);
        if (typing_.Active && e->reason() != Qt::PopupFocusReason)
            Select(CurrentRow());
        update();
    }
}
