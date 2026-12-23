// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtPathSuggestions.h"
#include "QtDialogControls.h"
#include "../platform/QtDpiImage.h"
#include "common/IFileEnumerator.h"
#include "common/PathModel.h"
#include "common/PaneViewport.h"
#include "common/unicode/helpers.h"
#ifndef _WIN32
#include "linux/PosixFileServices.h"
#endif

#include <QCoreApplication>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QScreen>
#include <QString>
#include <QWheelEvent>

#include <algorithm>
#include <utility>
#include <memory>
#include <system_error>
#include <thread>

namespace sally::qt
{
namespace
{
using namespace Sally::PathCompletion;

constexpr int VisibleRows = 12;

QColor Color(const SalRgb& c) { return QColor(c.R, c.G, c.B); }

std::wstring Folded(const std::wstring& text)
{
    std::wstring out = text;
    for (wchar_t& c : out)
        c = unicode::FoldCharW(c);
    return out;
}

Target ResolveTyped(const std::wstring& head, const std::wstring& base)
{
    if constexpr (NativePathFlavor() == PathFlavor::Windows)
        return Resolve(head, base);
    Target target;
    target.Head = head;
    const bool absolute = !head.empty() && head.front() == L'/';
    if (!absolute && base.empty())
        return target;
    target.Directory = absolute ? head : head.empty() ? base : PathJoin(PathFlavor::Posix, base, head);
    target.Complete = true;
    return target;
}

IFileEnumerator* Enumerator()
{
#ifdef _WIN32
    return GetWin32FileEnumerator();
#else
    return GetPosixFileEnumerator();
#endif
}

struct Listed
{
    std::vector<std::wstring> texts;
    size_t folders = 0;
};

Listed ReadFolder(const std::wstring& head, const std::wstring& base, bool files, bool separator,
                  const std::shared_ptr<ArchiveFolderEnumerator>& archives)
{
    Listed out;
    const Target target = ResolveTyped(head, base);
    CandidateOptions options;
    IFileEnumerator* from = Enumerator();
    if (archives && archives->Claims(target.Directory))
        from = archives.get();
    if (from == nullptr)
        return out;
    out.texts = ListCandidates(*from, target, MaxSuggestions, options);
    out.folders = out.texts.size();
    if (files && from != archives.get())
    {
        options.Kinds = CandidateKinds::FoldersAndFiles;
        std::vector<std::wstring> all = ListCandidates(*from, target, MaxSuggestions, options);
        if (all.size() > out.folders)
            out.texts.insert(out.texts.end(), all.begin() + static_cast<std::ptrdiff_t>(out.folders), all.end());
    }
    if (separator)
        for (size_t i = 0; i < out.folders; i++)
            out.texts[i] += !head.empty() && head.back() == L'/' ? L'/' : PathSeparator(NativePathFlavor());
    return out;
}

class SuggestionList final : public QWidget
{
public:
    SuggestionList(QtDialogHost& dialog, std::function<void(int)> chosen)
        : QWidget(&dialog, Qt::ToolTip | Qt::FramelessWindowHint), dialog_(dialog), chosen_(std::move(chosen))
    {
        setObjectName("pathSuggestions");
        setAttribute(Qt::WA_ShowWithoutActivating);
        setFocusPolicy(Qt::NoFocus);
        setMouseTracking(true);
    }
    void ShowRows(std::vector<std::wstring> rows, const QRect& box)
    {
        rows_ = std::move(rows);
        hot_ = -1;
        top_ = 0;
        thumb_ = false;
        wheel_ = 0;
        shown_ = std::min(VisibleRows, static_cast<int>(rows_.size()));
        const int height = shown_ * RowHeight() + 2;
        QRect place(box.left(), box.bottom() + 1, box.width(), height);
        if (const QScreen* screen = QGuiApplication::screenAt(box.center());
            screen != nullptr && place.bottom() > screen->availableGeometry().bottom())
            place.moveTop(std::max(screen->availableGeometry().top(), box.top() - height));
        setGeometry(place);
        Publish();
        show();
        raise();
    }
    const std::vector<std::wstring>& Rows() const { return rows_; }
    int Hot() const { return hot_; }
    int Page() const { return std::max(1, shown_ - 1); }
    void SetHot(int row)
    {
        hot_ = row;
        if (row >= 0 && row < top_)
            top_ = row;
        else if (row >= top_ + shown_)
            top_ = row - shown_ + 1;
        Publish();
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        const QtControlColors& c = dialog_.Painter().Colors();
        const QtGdiText& text = dialog_.Text();
        QImage image = MakePaintImage(size(), devicePixelRatioF());
        image.fill(Color(c.window));
        const int rowHeight = RowHeight(), bar = Scrolls() ? dialog_.ScrollWidth() : 0;
        for (int i = 0; i < shown_ && top_ + i < static_cast<int>(rows_.size()); i++)
        {
            const bool hot = top_ + i == hot_;
            QImage cell = MakePaintImage(QSize(std::max(1, width() - 2 - bar), rowHeight), devicePixelRatioF());
            cell.fill(Color(hot ? c.highlight : c.window));
            text.DrawPlain(cell, 2, 0, rows_[static_cast<size_t>(top_ + i)], Color(hot ? c.highlightText : c.windowText));
            QPainter(&image).drawImage(1, 1 + i * rowHeight, cell);
        }
        if (bar > 0)
        {
            QtScrollBarLook look;
            look.vertical = true;
            look.window = true;
            look.dragging = thumb_;
            const QRect place = BarRect();
            look.parts = ScrollBarLayoutFor(place.height(), bar, ScrollBarMinThumb96, BarInfo());
            dialog_.Painter().ScrollBar(image, place, look);
        }
        {
            QPainter p(&image);
            p.setPen(Color(c.windowFrame));
            p.drawRect(0, 0, width() - 1, height() - 1);
        }
        QPainter(this).drawImage(0, 0, image);
    }
    void mouseMoveEvent(QMouseEvent* event) override
    {
        const QPoint p = event->position().toPoint();
        if (thumb_ && (event->buttons() & Qt::LeftButton))
        {
            const QRect bar = BarRect();
            ScrollTo(ScrollBarThumbValue(bar.height(), bar.width(), ScrollBarMinThumb96, BarInfo(), p.y() - bar.top() - grab_));
            return;
        }
        if (const int row = RowAt(p); row >= 0 && row != hot_)
            SetHot(row);
    }
    void mousePressEvent(QMouseEvent* event) override
    {
        const QPoint p = event->position().toPoint();
        if (event->button() != Qt::LeftButton)
            return;
        if (const QRect bar = BarRect(); Scrolls() && bar.contains(p))
        {
            const ScrollBarParts parts = ScrollBarLayoutFor(bar.height(), bar.width(), ScrollBarMinThumb96, BarInfo());
            switch (ScrollBarHitTest(bar.height(), parts, p.y() - bar.top()))
            {
            case ScrollBarHit::TopArrow:
                ScrollTo(top_ - 1);
                break;
            case ScrollBarHit::BottomArrow:
                ScrollTo(top_ + 1);
                break;
            case ScrollBarHit::TopTrack:
                ScrollTo(top_ - shown_);
                break;
            case ScrollBarHit::BottomTrack:
                ScrollTo(top_ + shown_);
                break;
            case ScrollBarHit::Thumb:
                thumb_ = true;
                grab_ = p.y() - bar.top() - parts.thumbPos;
                update();
                break;
            default:
                break;
            }
            return;
        }
        if (const int row = RowAt(p); row >= 0)
            chosen_(row);
    }
    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && std::exchange(thumb_, false))
            update();
    }
    void wheelEvent(QWheelEvent* event) override
    {
        if (const int rows = PaneWheelLines(wheel_, event->angleDelta().y(), 3); rows != 0)
            ScrollTo(top_ - rows);
    }

private:
    QRect BarRect() const { return QRect(width() - 1 - dialog_.ScrollWidth(), 1, dialog_.ScrollWidth(), height() - 2); }
    ScrollBarInfo BarInfo() const { return ScrollBarNormalized(0, static_cast<int>(rows_.size()) - 1, shown_, top_, false); }
    void ScrollTo(int top)
    {
        top_ = std::clamp(top, 0, std::max(0, static_cast<int>(rows_.size()) - shown_));
        Publish();
        update();
    }
    int RowHeight() const { return dialog_.Text().Metrics().height + 2; }
    bool Scrolls() const { return static_cast<int>(rows_.size()) > shown_; }
    int RowAt(const QPoint& p) const
    {
        if (p.x() < 1 || p.x() >= width() - 1 - (Scrolls() ? dialog_.ScrollWidth() : 0) || p.y() < 1 || p.y() >= height() - 1)
            return -1;
        const int row = top_ + (p.y() - 1) / RowHeight();
        return row < static_cast<int>(rows_.size()) ? row : -1;
    }
    void Publish()
    {
        QString rows;
        for (const std::wstring& row : rows_)
            rows += QString::fromStdWString(row) + QLatin1Char('\n');
        setProperty("rows", rows);
        setProperty("hot", hot_);
        setProperty("rowHeight", RowHeight());
        setProperty("top", top_);
    }

    QtDialogHost& dialog_;
    std::function<void(int)> chosen_;
    std::vector<std::wstring> rows_;
    int hot_ = -1, top_ = 0, shown_ = 0;
    int wheel_ = 0, grab_ = 0;
    bool thumb_ = false;
};

class Suggester final : public QObject, public QtDialogCombo::Suggester
{
public:
    Suggester(QtDialogHost& dialog, QtDialogCombo& combo, QtPathSuggestionOptions options)
        : dialog_(dialog), combo_(combo), options_(std::move(options))
    {
        if (!options_.archives.empty())
            archives_ = std::make_shared<ArchiveFolderEnumerator>(std::move(options_.archives));
        dialog_.installEventFilter(this);
    }

    bool Shown() const override { return list_ != nullptr && list_->isVisible(); }
    bool WantsAllKeys() const override { return Shown() && options_.acceptOnlyWhileShown; }
    void Close() override
    {
        wanted_ = false;
        if (Shown())
            list_->hide();
    }
    void Typed() override
    {
        typed_ = combo_.Text();
        if (typed_.empty())
        {
            Close();
            return;
        }
        wanted_ = true;
        const size_t cut = typed_.find_last_of(NativePathFlavor() == PathFlavor::Windows ? L"\\/" : L"/");
        std::wstring head = cut == std::wstring::npos ? std::wstring() : typed_.substr(0, cut + 1);
        if (listed_ && head == head_)
        {
            Refill();
            return;
        }
        head_ = std::move(head);
        listed_ = false;
        if (Shown())
            list_->hide();
        Read();
    }
    bool KeyPress(int key) override
    {
        if (!Shown())
            return false;
        const int count = static_cast<int>(list_->Rows().size()), at = list_->Hot();
        switch (key)
        {
        case Qt::Key_Down: Take(at + 1 >= count ? -1 : at + 1); return true;
        case Qt::Key_Up: Take(at < 0 ? count - 1 : at - 1); return true;
        case Qt::Key_PageDown: Take(std::min(count - 1, at + list_->Page())); return true;
        case Qt::Key_PageUp: Take(std::max(0, at - list_->Page())); return true;
        case Qt::Key_Return:
        case Qt::Key_Enter:
        case Qt::Key_Escape:
            Close();
            return options_.acceptOnlyWhileShown;
        case Qt::Key_Tab:
        case Qt::Key_Backtab: Close(); return false;
        default: return false;
        }
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        switch (event->type())
        {
        case QEvent::Move:
        case QEvent::Resize:
        case QEvent::Hide:
        case QEvent::Close:
        case QEvent::WindowDeactivate: Close(); break;
        default: break;
        }
        return QObject::eventFilter(watched, event);
    }

private:
    void Read()
    {
        const QPointer<Suggester> self(this);
        try
        {
            std::thread([self, head = head_, base = options_.baseDirectory, files = options_.files, separator = options_.appendSeparator,
                         archives = archives_] {
                auto listed = std::make_shared<Listed>(ReadFolder(head, base, files, separator, archives));
                QMetaObject::invokeMethod(QCoreApplication::instance(), [self, head, listed] {
                    if (self)
                        self->Arrived(head, *listed);
                }, Qt::QueuedConnection);
            }).detach();
        }
        catch (const std::system_error&)
        {
        }
    }
    void Arrived(const std::wstring& head, Listed& listed)
    {
        if (head != head_ || listed_)
            return;
        if (options_.isArchive)
        {
            const auto files = listed.texts.begin() + static_cast<std::ptrdiff_t>(listed.folders);
            listed.texts.erase(std::remove_if(files, listed.texts.end(),
                                              [&](const std::wstring& text) { return options_.isArchive(text.substr(head.size())); }),
                               listed.texts.end());
        }
        all_.clear();
        for (std::wstring& text : listed.texts)
        {
            std::wstring folded = Folded(text);
            all_.emplace_back(std::move(folded), std::move(text));
        }
        std::sort(all_.begin(), all_.end());
        listed_ = true;
        if (wanted_)
            Refill();
    }
    void Refill()
    {
        const std::wstring begins = Folded(typed_);
        std::vector<std::wstring> rows;
        for (const auto& [folded, text] : all_)
            if (folded.compare(0, begins.size(), begins) == 0)
                rows.push_back(text);
        if (rows.empty() || (rows.size() == 1 && Folded(rows.front()) == begins))
        {
            if (Shown())
                list_->hide();
            return;
        }
        if (list_ == nullptr)
            list_ = new SuggestionList(dialog_, [this](int row) {
                Take(row);
                Close();
            });
        list_->ShowRows(std::move(rows), QRect(dialog_.mapToGlobal(combo_.Rect().topLeft()), combo_.Rect().size()));
    }
    void Take(int row)
    {
        list_->SetHot(row);
        combo_.SetSuggested(row < 0 ? typed_ : list_->Rows()[static_cast<size_t>(row)]);
    }

    QtDialogHost& dialog_;
    QtDialogCombo& combo_;
    QtPathSuggestionOptions options_;
    std::shared_ptr<ArchiveFolderEnumerator> archives_;
    SuggestionList* list_ = nullptr;
    std::wstring typed_, head_;
    bool listed_ = false, wanted_ = false;
    std::vector<std::pair<std::wstring, std::wstring>> all_;
};
}

void QtAttachPathSuggestions(QtDialogHost& dialog, std::uint32_t comboId, QtPathSuggestionOptions options)
{
    if (auto* combo = dynamic_cast<QtDialogCombo*>(dialog.Control(comboId)))
        combo->SetSuggester(std::make_unique<Suggester>(dialog, *combo, std::move(options)));
}
}
