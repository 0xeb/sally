// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtFindWindow.h"
#include "../platform/QtDpiImage.h"
#include "../dialogs/QtMessageBox.h"
#include "../dialogs/QtAdvancedOptionsDialog.h"
#include "QtFindSearch.h"
#include "QtFindLogDialog.h"
#include "QtFindIgnoreDialog.h"
#include "QtFindSettingsDialog.h"
#include "../controls/QtFileDialogColumns.h"
#include <atomic>
#include "app/QtMainMenuPopups.h"
#include "dialogs/QtDialogControls.h"
#include "dialogs/QtActionKeys.h"
#include "common/commands/CoreActionCatalog.h"
#include "dialogs/QtRegularExpressionItems.h"
#include "mainwindow/QtMenuBar.h"
#include "mainwindow/QtMainFrame.h"
#include "mainwindow/QtMainClient.h"
#include "mainwindow/QtToolBarImages.h"
#include "platform/QtGdiText.h"
#include "common/ui/MainToolBarButtons.h"
#include "common/ui/ToolBarLayout.h"
#include "common/find/FindColumns.h"
#include "common/find/FindActionPaths.h"
#include "common/PathModel.h"
#include "common/find/FindDialogSeed.h"
#include "common/ui/FindMenuTemplate.h"
#include "common/find/FindSort.h"
#include "common/find/FindRefine.h"
#include "common/find/FindDuplicates.h"
#include "common/find/FindRunner.h"
#include "common/ui/DialogPalette.h"
#include "common/SalText.h"
#include "common/text/WideCollation.h"
#include "platform/QtPlatformServices.h"
#include "common/text/LegacySearchTextEncoding.h"
#include "common/text/MaskGroup.h"
#include "common/text/PluralExpander.h"
#include "common/unicode/HexPattern.h"
#include "dialogs/QtMessageBox.h"
#include "dialogs/QtSallyMessageBox.h"
#include "common/IFileSystem.h"
#include "common/find/FindResultPersistence.h"
#include "common/PaneDelete.h"
#include "common/HistoryList.h"

#include <array>

#include <QApplication>
#include <QClipboard>
#include <QFile>
#include <QFileDialog>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QPainter>
#include <QPointer>
#include <QTimer>

#include <algorithm>

#include "lang/lang.rh"
#include "resource.rh2"
#include "texts.rh2"

namespace sally::qt
{
namespace
{
constexpr std::uint32_t WsVisible = 0x10000000, WsChild = 0x40000000;
constexpr std::uint32_t IdOk = 1;     // IDOK: Find Now
constexpr std::uint32_t IdCancel = 2; // IDCANCEL: Esc, the close box

QColor Color(SalRgb c)
{
    return QColor(c.R, c.G, c.B);
}

void Fill(QImage& image, const QRect& r, SalRgb c)
{
    if (!r.isEmpty())
        QPainter(&image).fillRect(r, Color(c));
}

// a text drawn into 'rect' only (DrawText without DT_NOCLIP)
template <class Draw>
void DrawClipped(QImage& client, const QRect& rect, Draw draw)
{
    const QRect r = rect.intersected(LogicalImageRect(client));
    if (r.isEmpty())
        return;
    QImage cell = CopyLogicalRect(client, r);
    draw(cell, rect.left() - r.left(), rect.top() - r.top());
    QPainter(&client).drawImage(r.topLeft(), cell);
}

// the dark skin's colours (find_dialog_results.cpp)
constexpr SalRgb FindDarkLine{55, 55, 58};         // FIND_DARK_LINE: the size grip
constexpr SalRgb FindDarkSectionLine{82, 82, 86};  // FIND_DARK_SECTION_LINE: the separator lines

// a window CFindDialog makes in code (the menu bar, the status bar): drawn by its own task
class QtFindPart final : public QtDialogControl
{
public:
    using QtDialogControl::QtDialogControl;
    void Paint(QImage&, bool) const override {}
};

// the status bar (ApplyFindStatusBarColors): in Sally's dark mode no style, FindStatusSkinSubclassProc
// paints it (PaintFindDarkStatusBar): the dialog's face, each part's text 4 pixels in (DT_VCENTER,
// the dialog's text colour), the size grip's three lines
class QtFindStatusBar final : public QtDialogStatusBar
{
public:
    using QtDialogStatusBar::QtDialogStatusBar;
    void Paint(QImage& client, bool focused) const override
    {
        const QtControlColors& c = host_.Painter().Colors();
        if (!c.dark)
        {
            QtDialogStatusBar::Paint(client, focused);
            return;
        }
        Fill(client, rect_, c.face);
        const QtGdiText& text = host_.Text();
        const std::vector<QRect> bounds = PartBounds();
        const std::vector<std::wstring>& texts = PartTexts();
        for (size_t i = 0; i < bounds.size() && i < texts.size(); i++)
        {
            const QRect part = bounds.size() > 1 ? bounds[i] : rect_; // SB_GETRECT
            const QRect r = part.adjusted(4, 0, -4, 0);
            if (r.width() <= 0 || texts[i].empty())
                continue;
            // DrawText(DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_PATH_ELLIPSIS), clipped to the part
            const int y = r.height() / 2 - text.Metrics().height / 2;
            DrawClipped(client, r, [&](QImage& cell, int ox, int oy) { text.DrawPlain(cell, ox, oy + y, texts[i], Color(c.text)); });
        }
        // DrawFindStatusSizeGrip: three diagonals from the bottom right, 4 pixels in, 4 apart
        QPainter p(&client);
        const int right = rect_.left() + rect_.width() - 4, bottom = rect_.top() + rect_.height() - 4;
        for (int i = 0; i < 3; i++)
        {
            const int length = i * 4 + 8; // LineTo leaves out its end
            for (int k = 0; k < length; k++)
                p.fillRect(right - length + k, bottom - k, 1, 1, Color(FindDarkLine));
        }
    }
};

// CFindTBHeader over IDC_FIND_FOUND_FILES: a static with WS_EX_STATICEDGE whose WM_ERASEBKGND fills
// the face and draws its text (the window text with the found count, DT_RIGHT | DT_VCENTER, 7 pixels
// from the right), and the toolbar at its client's top left (CToolBar, TLB_STYLE_IMAGE | TEXT: Focus
// with its text, View, Edit, Delete, User Menu, Properties, Cut, Copy, Stop as images), greyed while
// there is nothing to act on
class QtFindHeader final : public QtDialogControl
{
public:
    QtFindHeader(QtDialogHost& host, const DialogControlLayout& item, const QtMenuFontSpec& envFont, std::wstring focusText)
        : QtDialogControl(host, item), font_(envFont), images_(QtToolBarImages::Build(host.Painter().Colors().dark ? ToolBarDarkColors.Face : host.Painter().Colors().systemFace)),
          focusText_(std::move(focusText))
    {
        format_ = text_;
        SetFoundCount(0);
    }
    // CFindTBHeader::GetNeededHeight: the toolbar's and the edge
    int NeededHeight() const { return BarHeight() + 2; }
    // EnableItem: a button by its command, greyed when disabled
    void EnableItem(unsigned id, bool enabled)
    {
        for (size_t i = 0; i < std::size(Buttons); i++)
            if (Buttons[i].id == id && enabled_[i] != enabled)
            {
                enabled_[i] = enabled;
                host_.Repaint();
            }
    }
    // a static named by its text with the count
    SalAccessibleNode Accessible(bool focused) const override
    {
        SalAccessibleNode node = QtDialogControl::Accessible(focused);
        node.role = SalAccessibleRole::StaticText;
        std::wstring name;
        for (wchar_t ch : shown_)
            if (ch != L'&')
                name.push_back(ch);
        node.name = name;
        // its mnemonic, the list's (Fo&und Items), as a label's: MSAA tells it on the label too
        for (size_t i = 0; i + 1 < format_.size(); i++)
        {
            if (format_[i] != L'&')
                continue;
            if (format_[i + 1] != L'&')
            {
                node.keyboardShortcut = L"Alt+" + std::wstring(1, format_[i + 1]);
                break;
            }
            i++;
        }
        return node;
    }
    void SetFoundCount(int count)
    {
        if (count == foundCount_)
            return;
        foundCount_ = count;
        // swprintf(Text, window text, count): the "%d" replaced
        std::wstring t = format_;
        const size_t at = t.find(L"%d");
        if (at != std::wstring::npos)
            t.replace(at, 2, std::to_wstring(count));
        shown_ = t;
        host_.Repaint();
    }
    // SetErrorsInfosCount: the log's toolbar at the right while there are messages - the warning icon with errors,
    // else the information icon (CreateLogToolbar, find_dialog_actions.cpp:517-545); its click is CM_FIND_MESSAGES
    void SetLogCounts(int errors, int infos)
    {
        if (errors == errors_ && infos == infos_)
            return;
        // CreateLogToolbar's change: the toolbar made, or its icon changed (warning <-> information): the icon
        // flashes (StartFlashIcon)
        const bool shown = errors != 0 || infos != 0;
        const bool changed = shown && (!HasLog() || (errors != 0) != (errors_ != 0));
        errors_ = errors;
        infos_ = infos;
        if (!shown)
            StopTimer(), flashCounter_ = 0, blank_ = false;
        if (changed)
            StartFlash();
        host_.Repaint();
    }
    ~QtFindHeader() override { StopTimer(); }
    // CFindTBHeader::StartFlashIcon: 20 phases 333 ms apart, the icon and an empty one in turn, ending on the icon;
    // postponed to the window's next activation while another window is in front (WM_USER_FLASHICON)
    void StartFlash()
    {
        stopFlash_ = false;
        flashCounter_ = 20;
        if (!host_.isActiveWindow())
        {
            flashOnActivation_ = true;
            return;
        }
        if (timer_ == nullptr)
        {
            timer_ = new QTimer(&host_);
            QObject::connect(timer_, &QTimer::timeout, [this] { FlashTick(); });
        }
        timer_->start(333);
    }
    // StopFlashIcon (CM_FIND_MESSAGES: the log opened): the flashing ends at its next phase with the icon
    void StopFlash() { stopFlash_ = true; }
    // the window activated (WM_ACTIVATE: FlashIconsOnActivation)
    void Activated()
    {
        if (flashOnActivation_ && HasLog())
        {
            flashOnActivation_ = false;
            StartFlash();
        }
    }
    bool FlashBlank() const { return blank_; }
    bool HasLog() const { return errors_ != 0 || infos_ != 0; }
    // WM_TIMER IDT_FLASHICON
    void FlashTick()
    {
        bool stopped = false;
        if (flashCounter_ > 0 && HasLog())
        {
            blank_ = (flashCounter_ & 1) == 0;
            host_.setProperty("logIconPhases", host_.property("logIconPhases").toInt() + 1); // the automation's count
            if (!blank_ && stopFlash_)
            {
                flashCounter_ = 1;
                stopFlash_ = false;
                stopped = true; // not again at the next activation
            }
            host_.Repaint();
            flashCounter_--;
        }
        if (flashCounter_ <= 0)
        {
            StopTimer();
            blank_ = false;
            if (!stopped && !host_.isActiveWindow())
                flashOnActivation_ = true; // not seen: again on the next activation
        }
    }
    void StopTimer()
    {
        if (timer_ != nullptr)
            timer_->stop();
    }
    void Paint(QImage& client, bool) const override
    {
        const QtControlColors& c = host_.Painter().Colors();
        const SalRgb shadow{166, 166, 166}; // COLOR_BTNSHADOW (the oracle's)
        QRect inner = rect_;
        if (c.dark)
        {
            // ApplyFindTBHeaderFrameStyle: no WS_EX_STATICEDGE; the dialog's face and an outline in
            // the border's colour (DrawRectOutline)
            Fill(client, rect_, c.face);
            Fill(client, QRect(rect_.left(), rect_.top(), rect_.width(), 1), MainFrameDarkPalette.Border);
            Fill(client, QRect(rect_.left(), rect_.top(), 1, rect_.height()), MainFrameDarkPalette.Border);
            Fill(client, QRect(rect_.left(), rect_.bottom(), rect_.width(), 1), MainFrameDarkPalette.Border);
            Fill(client, QRect(rect_.right(), rect_.top(), 1, rect_.height()), MainFrameDarkPalette.Border);
        }
        else
        {
            // WS_EX_STATICEDGE: the shadow above and left, the highlight below and right
            Fill(client, QRect(rect_.left(), rect_.top(), rect_.width(), 1), shadow);
            Fill(client, QRect(rect_.left(), rect_.top(), 1, rect_.height()), shadow);
            Fill(client, QRect(rect_.left(), rect_.bottom(), rect_.width(), 1), c.systemHighlight);
            Fill(client, QRect(rect_.right(), rect_.top(), 1, rect_.height()), c.systemHighlight);
            inner = rect_.adjusted(1, 1, -1, -1);
            Fill(client, inner, c.systemFace);
        }
        // the text: the static's font, right-aligned 7 pixels in, centred in the height
        const QtGdiText& text = host_.Text();
        QRect tr = inner;
        tr.setRight(tr.right() - 7 - (HasLog() ? LogBarWidth() : 0)); // WM_ERASEBKGND: left of the log's toolbar
        const int width = text.TextWidth(shown_);
        const int y = tr.height() / 2 - text.Metrics().height / 2;
        DrawClipped(client, tr, [&](QImage& cell, int ox, int oy) {
            text.Draw(cell, ox + tr.width() - width, oy + y, shown_, Color(c.dark ? c.text : c.systemText), false);
        });
        // the toolbar
        const ToolBarPaddingSpec padding;
        const int barHeight = BarHeight();
        int offset = 0;
        for (size_t i = 0; i < std::size(Buttons); i++)
        {
            ToolBarItemSpec spec;
            spec.image = true;
            spec.imageWidth = spec.imageHeight = images_.IconSize();
            spec.text = i == 0 && !focusText_.empty();
            spec.textWidth = spec.text ? font_.PlainWidth(focusText_) : 0;
            spec.fontHeight = font_.Metrics().height;
            const ToolBarItemLayout item = ComputeToolBarItem(spec, padding);
            const int top = ToolBarItemTop(barHeight, item.height);
            const int x = inner.left() + offset, y0 = inner.top();
            if (c.dark) // CToolBar::DrawItem: the item's cell in the toolbar's colour
                Fill(client, QRect(x, y0, item.width, barHeight), ToolBarDarkColors.Face);
            const bool grayed = !enabled_[i];
            images_.Draw(client, Buttons[i].image, x + item.iconX, y0 + ToolBarImageY(top, item.height, images_.IconSize(), false), grayed);
            if (spec.text && !grayed)
            {
                // GetToolBarTextColor: COLOR_BTNTEXT (dark: the toolbar's text)
                const int ty = y0 + top + item.height / 2 - font_.Metrics().height / 2;
                font_.DrawPlain(client, x + item.textX, ty, focusText_, Color(c.dark ? ToolBarDarkColors.Text : c.systemText));
            }
            else if (spec.text)
            {
                // a greyed text: COLOR_BTNHILIGHT a pixel right and down, then COLOR_BTNSHADOW (dark: the
                // toolbar's own pair)
                const int ty = y0 + top + item.height / 2 - font_.Metrics().height / 2;
                font_.DrawPlain(client, x + item.textX + 1, ty + 1, focusText_,
                                Color(c.dark ? ToolBarDarkColors.TextHilight : c.systemHighlight));
                font_.DrawPlain(client, x + item.textX, ty, focusText_, Color(c.dark ? ToolBarDarkColors.TextShadow : shadow));
            }
            offset += item.width;
        }
        if (HasLog())
        {
            // the log's toolbar (TLB_STYLE_IMAGE, one item): at the client's right, its top (WM_SIZE)
            const QRect bar = LogBarRect(inner);
            if (c.dark)
                Fill(client, bar, ToolBarDarkColors.Face);
            const ToolBarLayoutOnly layout = LogItem();
            QImage icon;
            const SalRgb face = c.dark ? ToolBarDarkColors.Face : c.systemFace;
            if (!blank_ && QtDrawSystemIcon(errors_ != 0 ? QtSystemIcon::Exclamation : QtSystemIcon::Asterisk, 16, face, icon))
                QPainter(&client).drawImage(bar.left() + layout.iconX,
                                            bar.top() + ToolBarImageY(ToolBarItemTop(bar.height(), layout.height), layout.height, 16, false), icon);
        }
    }

    // a click on an enabled button: its command (CToolBar's WM_LBUTTONUP over the item pressed)
    void MousePress(const QPoint& p, Qt::MouseButton button) override
    {
        if (button != Qt::LeftButton)
            return;
        const QRect inner = host_.Painter().Colors().dark ? rect_ : rect_.adjusted(1, 1, -1, -1);
        if (HasLog() && LogBarRect(inner).contains(p))
        {
            host_.Command(CM_FIND_MESSAGES); // OnShowLog
            return;
        }
        const ToolBarPaddingSpec padding;
        int offset = 0;
        for (size_t i = 0; i < std::size(Buttons); i++)
        {
            ToolBarItemSpec spec;
            spec.image = true;
            spec.imageWidth = spec.imageHeight = images_.IconSize();
            spec.text = i == 0 && !focusText_.empty();
            spec.textWidth = spec.text ? font_.PlainWidth(focusText_) : 0;
            spec.fontHeight = font_.Metrics().height;
            const ToolBarItemLayout item = ComputeToolBarItem(spec, padding);
            const QRect r(inner.left() + offset, inner.top(), item.width, BarHeight());
            if (r.contains(p))
            {
                if (enabled_[i])
                    host_.Command(Buttons[i].id);
                return;
            }
            offset += item.width;
        }
    }

private:
    QTimer* timer_ = nullptr;      // IDT_FLASHICON
    int flashCounter_ = 0;         // FlashIconCounter
    bool stopFlash_ = false;       // StopFlash
    bool blank_ = false;           // the empty icon's phase
    bool flashOnActivation_ = false; // FlashIconsOnActivation
    struct ToolBarLayoutOnly
    {
        int width = 0, height = 0, iconX = 0;
    };
    ToolBarLayoutOnly LogItem() const
    {
        ToolBarItemSpec spec;
        spec.image = true;
        spec.imageWidth = spec.imageHeight = 16; // IconSizes[ICONSIZE_16]
        spec.fontHeight = font_.Metrics().height;
        const ToolBarItemLayout item = ComputeToolBarItem(spec, ToolBarPaddingSpec{});
        return ToolBarLayoutOnly{item.width, item.height, item.iconX};
    }
    int LogBarWidth() const { return LogItem().width; } // CToolBar::GetNeededWidth of the one item
    QRect LogBarRect(const QRect& inner) const
    {
        const int w = LogBarWidth();
        return QRect(inner.right() + 1 - w, inner.top(), w, BarHeight());
    }
    int errors_ = 0, infos_ = 0;
    int BarHeight() const
    {
        // CToolBar::GetNeededHeight: the text's and the images' with their margins, no padding
        return ToolBarNeededHeight(true, font_.Metrics().height, true, images_.IconSize(), false, 0, 0);
    }
    struct Button
    {
        unsigned id;
        int image;
    };
    static constexpr Button Buttons[] = {{CM_FIND_FOCUS, IDX_TB_FOCUS},        {CM_FIND_VIEW, IDX_TB_VIEW},
                                         {CM_FIND_EDIT, IDX_TB_EDIT},          {CM_FIND_DELETE, IDX_TB_DELETE},
                                         {CM_FIND_USERMENU, IDX_TB_USERMENU},  {CM_FIND_PROPERTIES, IDX_TB_PROPERTIES},
                                         {CM_FIND_CLIPCUT, IDX_TB_CLIPBOARDCUT}, {CM_FIND_CLIPCOPY, IDX_TB_CLIPBOARDCOPY},
                                         {IDC_FIND_STOP, IDX_TB_STOP}};
    QtGdiText font_; // EnvFont: the toolbar's
    QtToolBarImages images_;
    bool enabled_[std::size(Buttons)] = {}; // all greyed at first
    std::wstring focusText_;
    std::wstring format_; // "Fo&und Items: (%d)"
    int foundCount_ = -1;
    std::wstring shown_;
};

// a bundled stock icon's 16 x 16 frame (SalLoadImage)
SalIconPixels StockIcon16(const char* resource)
{
    QFile file(QString::fromLatin1(resource));
    SalIconPixels icon;
    if (file.open(QIODevice::ReadOnly))
    {
        const QByteArray data = file.readAll();
        ReadIcoFrame(reinterpret_cast<const unsigned char*>(data.constData()), static_cast<size_t>(data.size()), 16, icon);
    }
    return icon;
}

QRect QtRectOf(const sally::find::FindLayoutRect& r)
{
    return QRect(r.left, r.top, r.Width(), r.Height());
}

sally::find::FindLayoutRect RectOf(const QtDialogControl* control)
{
    if (control == nullptr)
        return {};
    const QRect r = control->Rect();
    return {r.left(), r.top(), r.left() + r.width(), r.top() + r.height()};
}

// a found item with its row's state, as SortItems keeps them across a sort (StoreItemsState,
// RestoreItemsState); read by common/find/FindSort.h
struct FoundRow
{
    sally::find::FindFoundItem item;
    bool selected = false, focused = false;
};
bool FindItemIsDir(const FoundRow& row) { return row.item.isDir; }
const std::wstring& FindItemName(const FoundRow& row) { return row.item.name; }
const std::wstring& FindItemPath(const FoundRow& row) { return row.item.path; }
std::uint64_t FindItemSize(const FoundRow& row) { return row.item.size; }
std::uint64_t FindItemTime(const FoundRow& row) { return row.item.lastWrite; }
std::uint64_t FindItemGroup(const FoundRow& row) { return row.item.group; }
int FindItemDifferent(const FoundRow& row) { return row.item.different; }
void FindSetDifferent(FoundRow& row, int different) { row.item.different = different; }

// CompareFindTextW: Configuration.SortDetectNumbers (on: the natural order), else SortUsesLocale (on:
// the locale's comparison without case), else ordinal without case; the panels' defaults, the
// platform's locale comparison
int CompareFindText(const std::wstring& left, const std::wstring& right)
{
    CWideCollationOptions options; // UsesLocale, DetectNumbers: on, as the panels' until the configuration
    options.LocaleCompare = QtPlatformLocaleCompare();
    if (options.DetectNumbers)
        return SalStrCmpLogical(left.c_str(), right.c_str());
    if (options.UsesLocale)
        return WideLocaleCompare(left.c_str(), static_cast<int>(left.size()), right.c_str(), static_cast<int>(right.size()),
                                 TRUE, options);
    return WideICmpEx(left.c_str(), static_cast<int>(left.size()), right.c_str(), static_cast<int>(right.size()));
}

// CFindDuplicatesDialog (IDD_FIND_DUPLICATE): what makes files the same - Name, Size, Content (only with
// the size: unticked and disabled without it); at least a name or a size (IDS_FIND_DUPS_NO_OPTION); the
// choices kept for the session
class QtFindDuplicatesDialog final : public QtDialogHost
{
public:
    QtFindDuplicatesDialog(const CLanguageCatalog& catalog, const SalLangDialog& dialog, const QtControlPainter& painter,
                           QWidget* owner, QtFindKept& kept)
        : QtDialogHost(dialog, painter, owner), catalog_(catalog), kept_(kept)
    {
        SetCheck(IDC_FD_SAME_NAME, kept_.sameName);
        SetCheck(IDC_FD_SAME_SIZE, kept_.sameSize);
        SetCheck(IDC_FD_SAME_CONTENT, kept_.sameContent);
        EnableControls();
    }

protected:
    void Clicked(std::uint32_t) override { EnableControls(); }
    bool Validate() override
    {
        if (IsChecked(IDC_FD_SAME_NAME) || IsChecked(IDC_FD_SAME_SIZE))
            return true;
        std::wstring title, text;
        catalog_.FindString(IDS_ERRORTITLE, title);
        catalog_.FindString(IDS_FIND_DUPS_NO_OPTION, text);
        QtMessageBox::Start(title, text, QtSystemIcon::Exclamation, Painter(), this);
        SetFocusToId(IDC_FD_SAME_NAME);
        return false;
    }
    void TransferFromControls() override
    {
        kept_.sameName = IsChecked(IDC_FD_SAME_NAME);
        kept_.sameSize = IsChecked(IDC_FD_SAME_SIZE);
        kept_.sameContent = IsChecked(IDC_FD_SAME_CONTENT);
    }

private:
    bool IsChecked(std::uint32_t id) const
    {
        const auto* box = dynamic_cast<const QtDialogCheck*>(Control(id));
        return box != nullptr && box->Checked();
    }
    void SetCheck(std::uint32_t id, bool checked)
    {
        if (auto* box = dynamic_cast<QtDialogCheck*>(Control(id)))
            box->SetChecked(checked);
    }
    // EnableControls: Content only with Size
    void EnableControls()
    {
        const bool sameSize = IsChecked(IDC_FD_SAME_SIZE);
        if (!sameSize)
            SetCheck(IDC_FD_SAME_CONTENT, false);
        if (QtDialogControl* content = Control(IDC_FD_SAME_CONTENT))
            content->SetEnabled(sameSize);
        Repaint();
    }
    const CLanguageCatalog& catalog_;
    QtFindKept& kept_;
};

// FormatStrW of a text with its "%s" taken by the values in order ("%%" one '%')
std::wstring FormatValues(const std::wstring& format, const std::vector<std::wstring>& values)
{
    std::wstring out;
    size_t next = 0;
    for (size_t i = 0; i < format.size(); i++)
    {
        if (format[i] == L'%' && i + 1 < format.size() && format[i + 1] == L'%')
        {
            out += L'%';
            i++;
        }
        else if (format[i] == L'%' && i + 1 < format.size() && format[i + 1] == L's')
        {
            out += next < values.size() ? values[next] : std::wstring();
            next++;
            i++;
        }
        else
            out += format[i];
    }
    return out;
}

// the content search's controls (SetContentVisible shows and enables them with the part)
constexpr std::uint32_t ContentIds[] = {IDC_FIND_CONTAINING_TEXT, IDC_FIND_CONTAINING, IDC_FIND_REGEXP_BROWSE, IDC_FIND_HEX,
                                        IDC_FIND_CASE, IDC_FIND_WHOLE, IDC_FIND_REGULAR};
}

const SalLangDialog* QtFindWindow::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_FIND);
}

QtFindWindow::QtFindWindow(const CLanguageCatalog& catalog, const std::wstring& lookIn, const QtControlPainter& painter,
                           QtFindWindowContext context, QWidget* centreOn)
    : QtDialogHost(*Template(catalog), painter, centreOn), catalog_(catalog), context_(std::move(context))
{
    const QtMenuFontSpec& envFont = context_.envFont;
    actionHost_ = dynamic_cast<QtMainFrame*>(centreOn);
    MakeModelessWindow();
    setWindowTitle(QString::fromStdWString(String(IDS_FF_NAME))); // SetWindowTextW(IDS_FF_NAME)
    if (QtDialogControl* named = Control(IDC_FIND_NAMED))
        named->SetText(L"*.*");
    if (QtDialogControl* look = Control(IDC_FIND_LOOKIN))
    {
        if (auto* combo = dynamic_cast<QtDialogCombo*>(look))
            combo->SetPathOrder(true); // right-to-left folders in path order
        look->SetText(lookIn);
    }
    if (auto* subdirs = dynamic_cast<QtDialogCheck*>(Control(IDC_FIND_INCLUDE_SUBDIR)))
        subdirs->SetChecked(true);
    if (auto* type = dynamic_cast<QtDialogListCombo*>(Control(IDC_FIND_FILETYPE)))
    {
        type->SetItems({String(IDS_FIND_TYPE_ALL), String(IDS_FIND_TYPE_FILES), String(IDS_FIND_TYPE_FOLDERS)});
        // Type from the last search (Configuration.FindFileTypeMode)
        type->SetSelected(context_.kept != nullptr ? context_.kept->fileTypeMode : 0);
    }
    // the histories in the combo boxes' lists (HistoryComboBox, ttDataToWindow)
    if (context_.kept != nullptr)
    {
        const std::pair<std::uint32_t, const std::vector<std::wstring>*> histories[] = {
            {IDC_FIND_NAMED, &context_.kept->namedHistory},
            {IDC_FIND_LOOKIN, &context_.kept->lookInHistory},
            {IDC_FIND_CONTAINING, &context_.kept->grepHistory}};
        for (const auto& [id, history] : histories)
            if (auto* combo = dynamic_cast<QtDialogCombo*>(Control(id)))
                combo->SetItems(*history);
    }
    // WS_TABSTOP off the description (an edit the tab order skips)
    if (QtDialogControl* advanced = Control(IDC_FIND_ADVANCED_TEXT))
        advanced->SetStyle(advanced->Style() & ~0x00010000u);
    if (painter.Colors().dark)
    {
        // ApplyFindSeparatorLines: the etched lines hidden (PaintBackground draws them);
        // ApplyFindAdvancedTextSkin: the description without its border (its outline painted)
        for (std::uint32_t id : {IDC_FIND_LINE1, IDC_FIND_LINE2})
            if (QtDialogControl* line = Control(id))
                line->SetVisible(false);
        if (QtDialogControl* advanced = Control(IDC_FIND_ADVANCED_TEXT))
            advanced->SetStyle(advanced->Style() & ~0x00800000u);
    }
    UpdateAdvancedText();
    // CBN_EDITUPDATE of Containing in HEX-mode (not with an expression): the text kept hex as typed
    // (DoHexValidation)
    if (auto* containing = dynamic_cast<QtDialogCombo*>(Control(IDC_FIND_CONTAINING)))
        containing->SetChanged([this, containing] {
            if (regular_ || !hexMode_)
                return;
            int start = containing->SelectionStart(), end = containing->SelectionEnd();
            std::wstring text = containing->Text();
            Sally::Unicode::NormalizeHexPatternInput(text, start, end);
            if (text != containing->Text())
            {
                containing->SetText(text);
                containing->SetEditSelection(start, end);
            }
        });
    // the expression engine's messages in this language (RegExpErrorText)
    std::vector<std::wstring> regExpTexts;
    for (std::uint32_t id = IDS_REGEXPERROR1; id <= IDS_REGEXPERROR13; id++)
        regExpTexts.push_back(String(id));
    QtFindSetRegExpErrorTexts(regExpTexts);
    // Not supported yet: IDC_FIND_INCLUDE_ARCHIVES stays for the code, hidden (its slot the type's)
    if (QtDialogControl* archives = Control(IDC_FIND_INCLUDE_ARCHIVES))
        archives->SetVisible(false);
    // CButton(IDOK, BTF_DROPDOWN), CButton(IDC_FIND_LOOKIN_BROWSE, BTF_RIGHTARROW)
    if (auto* findNow = dynamic_cast<QtDialogPushButton*>(Control(IdOk)))
    {
        findNow->SetSallyButton(QtDialogPushButton::SallyDropDown);
        // WM_USER_BUTTONDROPDOWN: the menu's Find popup below the button (from the keyboard, its first row
        // selected); none while searching
        findNow->SetDropDown([this](const QRect& button, bool keyboard) {
            if (searchInProgress_ || menuBar_ == nullptr)
                return;
            const QRect global(mapToGlobal(button.topLeft()), button.size());
            QPointer<QtFindWindow> self(this);
            menuBar_->OpenDropDown(findPopupRows_, global, L"findNowMenu", {}, false, keyboard ? 0 : -1,
                                   [self](unsigned id) {
                                       if (self != nullptr)
                                           self->Command(id);
                                   });
        });
    }
    if (auto* add = dynamic_cast<QtDialogPushButton*>(Control(IDC_FIND_LOOKIN_BROWSE)))
        add->SetSallyButton(QtDialogPushButton::SallyRightArrow);
    // ChangeToArrowButton(IDC_FIND_REGEXP_BROWSE): the expressions' menu button, an arrow
    if (auto* browse = dynamic_cast<QtDialogPushButton*>(Control(IDC_FIND_REGEXP_BROWSE)))
        browse->SetSallyButton(QtDialogPushButton::SallyRightArrow);
    // the found items (CFoundFilesListView over IDC_FIND_RESULTS, the report view)
    auto* list = static_cast<QtDialogListView*>(ReplaceControl(
        IDC_FIND_RESULTS, [this](const DialogControlLayout& item) { return std::make_unique<QtDialogListView>(*this, item); }));
    if (list != nullptr)
    {
        // HFindSymbolsImageList: the folder and the file without an association (symbolsDirectory,
        // symbolsNonAssociated: the bundled folder and file icons)
        list->SetSmallImages({StockIcon16(":/sally/stock/folder"), StockIcon16(":/sally/stock/file")});
        // ApplyFindResultsListColors (light: the window's; dark, ApplyListTreeThemeToControl: the input's)
        const QtControlColors& c = painter.Colors();
        list->SetColors(c.window, c.window, c.windowText);
        // LVN_GETDISPINFO: the item's texts (CFoundFilesData::GetTextW) and image (a folder 0, a file 1)
        list->SetDisplayInfo(
            [this](int item, int column) {
                if (item < 0 || static_cast<size_t>(item) >= found_.size())
                    return std::wstring();
                const sally::find::FindFoundItem& f = found_[static_cast<size_t>(item)];
                // the name as listed (FileNameFormat's default)
                return sally::find::FindFoundItemText(f, column, f.name, context_.cells);
            },
            [this](int item) {
                return item >= 0 && static_cast<size_t>(item) < found_.size() ? (found_[static_cast<size_t>(item)].isDir ? 0 : 1) : -1;
            });
        // after Find Duplicate Files every other group shaded (an unselected item's cells: the face, dark:
        // the inactive selection's colour)
        list->SetItemColors([this](int item, SalRgb& back, SalRgb& ink) {
            if (duplicates_ == 0 || item < 0 || static_cast<size_t>(item) >= found_.size() || found_[static_cast<size_t>(item)].different != 1)
                return false;
            const QtControlColors& c = Painter().Colors();
            back = c.dark ? DialogDarkInactiveSelection : c.systemFace;
            ink = c.windowText;
            return true;
        });
        list->SetCustomCell([this](QImage& cell, const QRect& box, int item, int column, bool selected, bool listFocused) {
            return column == sally::find::FindColumnPath && CellPath(cell, box, item, selected, listFocused);
        });
        // LVN_KEYDOWN: Enter opens the focused item (Shift+Enter the selected ones), Space shows it in
        // the panel (the list then selects it as its own Space does); NM_DBLCLK opens
        list->SetOnKeyDown([this](int key, Qt::KeyboardModifiers modifiers) {
            const bool ctrl = (modifiers & Qt::ControlModifier) != 0, alt = (modifiers & Qt::AltModifier) != 0,
                       shift = (modifiers & Qt::ShiftModifier) != 0;
            if (ctrl && shift && !alt && (key == Qt::Key_F3 || key == Qt::Key_F4))
            {
                Command(key == Qt::Key_F3 ? CM_FIND_VIEW_WITH : CM_FIND_EDIT_WITH);
                return true;
            }
            // Alt+Enter: Properties; Alt+Insert, Alt+Shift+Insert, Ctrl+Alt+Insert, Ctrl+Shift+Insert: the names (the panels' keys)
            if (alt && !ctrl && !shift && (key == Qt::Key_Return || key == Qt::Key_Enter))
            {
                Command(CM_FIND_PROPERTIES);
                return true;
            }
            if (key == Qt::Key_Insert && (alt || (ctrl && shift)))
            {
                Command(!ctrl ? (shift ? CM_FIND_CLIPCOPYNAME : CM_FIND_CLIPCOPYFULLNAME) : shift ? CM_FIND_CLIPCOPYUNCNAME : CM_FIND_CLIPCOPYFULLPATH);
                return true;
            }
            if (ctrl && !alt && !shift && (key == Qt::Key_C || key == Qt::Key_X || key == Qt::Key_Insert))
            {
                Command(key == Qt::Key_X ? CM_FIND_CLIPCUT : CM_FIND_CLIPCOPY);
                return true;
            }
            if (key == Qt::Key_F9 && !ctrl && !alt && !shift)
            {
                Command(CM_FIND_USERMENU);
                return true;
            }
            if ((key == Qt::Key_Return || key == Qt::Key_Enter) && !ctrl && !alt)
            {
                OnOpen(!shift);
                return true;
            }
            if (key == Qt::Key_Space && !ctrl && !alt && !shift)
                QTimer::singleShot(0, this, [this] { OnFocusFile(); }); // PostMessage(CM_FIND_FOCUS)
            // Delete and Shift+Delete, F8: CM_FIND_DELETE (posted; Shift read when it runs)
            if ((key == Qt::Key_Delete && !ctrl && !alt) || (key == Qt::Key_F8 && !ctrl && !alt && !shift))
            {
                const bool forGood = shift;
                QTimer::singleShot(0, this, [this, forGood] { OnDelete(!forGood); });
                return true;
            }
            // F3 views the focused file, Alt+F3 with the alternate viewer, F4 edits it (PostMessage)
            if ((key == Qt::Key_F3 || key == Qt::Key_F4) && !ctrl && !shift && !(alt && key == Qt::Key_F4))
            {
                const std::uint32_t posted = key == Qt::Key_F4 ? CM_FIND_EDIT : alt ? CM_FIND_ALTVIEW : CM_FIND_VIEW;
                QTimer::singleShot(0, this, [this, posted] { Command(posted); });
                return true;
            }
            // Ctrl+F3 by name, Ctrl+F4 by path, Ctrl+F5 by time, Ctrl+F6 by size (PostMessage)
            const std::pair<int, std::uint32_t> sorts[] = {{Qt::Key_F3, CM_FIND_NAME}, {Qt::Key_F4, CM_FIND_PATH},
                                                           {Qt::Key_F5, CM_FIND_TIME}, {Qt::Key_F6, CM_FIND_SIZE}};
            for (const auto& [sortKey, command] : sorts)
                if (key == sortKey && ctrl && !alt && !shift)
                {
                    const std::uint32_t posted = command;
                    QTimer::singleShot(0, this, [this, posted] { Command(posted); });
                    return true;
                }
            return false;
        });
        list->SetOnDoubleClick([this](int) { OnOpen(true); });
        // LVN_COLUMNCLICK: Name, Path, Size, Date or Time sorts (Attr does not)
        list->SetOnColumnClick([this](int column) {
            if (column >= 0 && column < 5)
                SortItems(column);
        });
        // LVN_ITEMCHANGED: the toolbar and, after the search, the status line
        list->SetOnChanged([this]
                           {
            ++resultsGeneration_;
            EnableToolBar();
            if (!searchInProgress_)
                UpdateStatusText(); });
    }
    // the found items' header with its toolbar (CFindTBHeader over IDC_FIND_FOUND_FILES)
    auto* header = static_cast<QtFindHeader*>(ReplaceControl(IDC_FIND_FOUND_FILES, [&](const DialogControlLayout& item) {
        return std::make_unique<QtFindHeader>(*this, item, envFont, String(IDS_FINDTB_FOCUS));
    }));
    // the status bar (STATUSCLASSNAME, IDC_FIND_STATUS) after the found items, the menu bar last
    SalLangControl status;
    status.Name = "status";
    status.Id = IDC_FIND_STATUS;
    status.Class = L"msctls_statusbar32";
    InsertControl(IDC_FIND_RESULTS, status, WsChild | WsVisible, QRect(), [this](const DialogControlLayout& item) {
        return std::make_unique<QtFindStatusBar>(*this, item);
    });
    SalLangControl menu;
    menu.Name = "menuBar";
    menu.Id = 0;
    menu.Class = L"WinLib Universal Window2";
    InsertControl(IDC_FIND_STATUS, menu, WsChild | WsVisible, QRect(), [this](const DialogControlLayout& item) {
        return std::make_unique<QtFindPart>(*this, item);
    });
    // GetLayoutParams over the template's places (the bars' heights: the menu bar's, the status
    // bar's, the found items' header's)
    combosH_ = Control(IDC_FIND_NAMED) != nullptr ? Control(IDC_FIND_NAMED)->Rect().height() : 0;
    sally::find::FindLayoutSource source;
    source.windowWidth = ClientWidth(); // the client's: the frame is the platform's
    source.windowHeight = ClientHeight();
    source.results = RectOf(Control(IDC_FIND_RESULTS));
    source.findNow = RectOf(Control(IdOk));
    source.regExpBrowse = RectOf(Control(IDC_FIND_REGEXP_BROWSE));
    source.named = RectOf(Control(IDC_FIND_NAMED));
    source.lookInBrowse = RectOf(Control(IDC_FIND_LOOKIN_BROWSE));
    source.line2 = RectOf(Control(IDC_FIND_LINE2));
    source.spacer = RectOf(Control(IDC_FIND_SPACER));
    source.advanced = RectOf(Control(IDC_FIND_ADVANCED));
    source.advancedText = RectOf(Control(IDC_FIND_ADVANCED_TEXT));
    // BuildFindMenu, new CMenuBar(MainMenu, HWindow): its height the bar's own
    if (context_.menuBar)
    {
        std::vector<std::wstring> labels;
        const auto popups = FindMenuPopups([this](std::uint32_t id) { return String(id); }, &labels);
        // the Find label's popup (CML_FIND_FIND), Find Now's drop-down
        for (size_t row = 1, depth = 0, label = 0; row < std::size(FindMenuRows); row++)
        {
            const MainMenuRow& r = FindMenuRows[row];
            if (r.type == MainMenuPopupBegin && depth++ == 0)
            {
                if (r.id == CML_FIND_FIND && label < popups.size())
                    findPopupRows_ = popups[label];
                label++;
            }
            else if (r.type == MainMenuPopupEnd && depth-- == 0)
                break;
        }
        menuBar_ = context_.menuBar(labels, popups, this);
        if (menuBar_ != nullptr)
        {
            // its commands to this window (WM_COMMAND to the Find dialog)
            QPointer<QtFindWindow> self(this);
            menuBar_->SetChosen([self](unsigned command) {
                if (self != nullptr)
                    self->Command(command);
            });
            // the Files popup's states (CFindDialog's WM_USER_INITMENUPOPUP): Save Results with found items, Load
            // Results, both only while no search runs
            menuBar_->SetCommandEnabled([self](unsigned command, bool original)
                                        { return self ? self->ActionEnabled(command, original) : original; });
            menuBar_->SetPreparePopups([self](std::vector<QtMenuPopupRow>& rows)
                                       {
                if (self)
                    self->PrepareMenu(rows); });
            menuBar_->show();
        }
    }
    source.menuBarHeight = menuBar_ != nullptr ? menuBar_->NeededHeight() : 0;
    source.statusHeight = StatusBarHeight();
    source.headerHeight = header != nullptr ? header->NeededHeight() : 0;
    params_ = sally::find::FindGetLayoutParams(source);
    Layout();
    InitColumns();
    // the content's part as it was last (Configuration.SearchFileContent, off by default)
    const bool content = context_.kept != nullptr && context_.kept->searchFileContent;
    SetChecked(IDC_FIND_GREP, content);
    SetContentVisible(content);
    if (context_.kept)
        for (const auto& preset : context_.kept->presets)
            if (preset.AutoLoad)
            {
                LoadPreset(preset, true);
                break;
            }
    SetTwoStatusParts(false);
    ApplyFullRow();
    if (auto* bar = dynamic_cast<QtDialogStatusBar*>(Control(IDC_FIND_STATUS)))
        bar->SetPartText(1, String(IDS_FIND_INIT_HINT));
    if (QtDialogControl* findNow = Control(IdOk))
        findNowText_ = findNow->Text();
    // IDT_REPAINT: the searching text brought to the status line every 100 ms
    repaint_ = new QTimer(this);
    repaint_->setInterval(100);
    connect(repaint_, &QTimer::timeout, this, [this] {
        if (search_ == nullptr)
            return;
        bool dirty = false;
        const std::wstring text = search_->SearchingText(&dirty);
        if (dirty)
            if (auto* bar = dynamic_cast<QtDialogStatusBar*>(Control(IDC_FIND_STATUS)))
                bar->SetPartText(1, text);
    });
}

QtFindWindow::~QtFindWindow()
{
    KeepPlacement();
    if (search_ != nullptr)
        search_->Stop();
}

void QtFindWindow::ExpressionsMenu()
{
    // TrackExecuteMenu(RegularExpressionItems) at the arrow's right top, as the viewer's Find dialog: the piece
    // replaces Containing's selection (EIF_CURSOR_1/2: the caret back), the focus to it; any piece but Help
    // checks Regular expression (its BN_CLICKED: HEX-mode off and disabled)
    const QtDialogControl* button = Control(IDC_FIND_REGEXP_BROWSE);
    if (menuBar_ == nullptr || button == nullptr)
        return;
    std::vector<QtMenuPopupRow> rows;
    for (size_t i = 0; i < std::size(RegularExpressionItems); i++)
    {
        QtMenuPopupRow row;
        row.id = RegularExpressionRowId(i);
        row.separator = row.id == 0;
        if (!row.separator)
            row.text = String(RegularExpressionItems[i].name);
        rows.push_back(row);
    }
    const QRect global(mapToGlobal(button->Rect().topLeft()), button->Rect().size());
    QPointer<QtFindWindow> self(this);
    auto delivered = std::make_shared<bool>(false);
    auto deliver = [self, delivered](unsigned chosen) {
        if (*delivered)
            return;
        *delivered = true;
        const QtRegularExpressionItem* item = RegularExpressionItemOf(chosen);
        if (self == nullptr || item == nullptr)
            return;
        if (item->text == nullptr)
        {
            if (item->name == IDS_REGEXP_HELP)
                RequestHelp(IDH_REGEXP);
            return;
        }
        if (auto* combo = dynamic_cast<QtDialogCombo*>(self->Control(IDC_FIND_CONTAINING)))
        {
            // the caret as it is after the piece, kept when the focus (which selects the text) comes back
            combo->ReplaceSelection(item->text, item->back);
            const int caret = combo->SelectionEnd();
            self->SetFocusToId(IDC_FIND_CONTAINING);
            combo->SetEditSelection(caret, caret);
        }
        if (!self->Checked(IDC_FIND_REGULAR))
        {
            self->SetChecked(IDC_FIND_REGULAR, true);
            self->Clicked(IDC_FIND_REGULAR);
        }
        self->Repaint();
    };
    menuBar_->OpenDropDown(rows, QRect(global.right() + 1, global.top(), 0, 0), L"findRegExpMenu",
                           [deliver] { QTimer::singleShot(0, [deliver] { deliver(0); }); }, false, -1, deliver);
}

void QtFindWindow::LookInMenu()
{
    // IDC_FIND_LOOKIN_BROWSE: Browse... (a folder in place of Look in's selection), the local drives or all drives (the
    // whole text), at the arrow's right top
    const QtDialogControl* button = Control(IDC_FIND_LOOKIN_BROWSE);
    const auto* lookIn = dynamic_cast<const QtDialogCombo*>(Control(IDC_FIND_LOOKIN));
    if (menuBar_ == nullptr || button == nullptr || lookIn == nullptr)
        return;
    const int start = std::min(lookIn->SelectionStart(), lookIn->SelectionEnd());
    const int end = std::max(lookIn->SelectionStart(), lookIn->SelectionEnd());
    std::vector<QtMenuPopupRow> rows;
    for (const auto& [id, text] : {std::pair<unsigned, std::uint32_t>{1, IDS_FF_BROWSE}, {0, 0}, {3, IDS_FF_LOCALDRIVES}, {4, IDS_FF_ALLDRIVES}})
    {
        QtMenuPopupRow row;
        row.id = id;
        row.separator = id == 0;
        if (!row.separator)
            row.text = String(text);
        rows.push_back(row);
    }
    const QRect global(mapToGlobal(button->Rect().topLeft()), button->Rect().size());
    QPointer<QtFindWindow> self(this);
    auto delivered = std::make_shared<bool>(false);
    auto deliver = [self, delivered, start, end](unsigned chosen) {
        if (*delivered)
            return;
        *delivered = true;
        auto* combo = self != nullptr ? dynamic_cast<QtDialogCombo*>(self->Control(IDC_FIND_LOOKIN)) : nullptr;
        if (combo == nullptr || chosen == 0 || self->searchInProgress_)
            return;
        if (chosen == 1)
        {
            if (!self->context_.pickFolder)
                return;
            const std::wstring text = combo->Text();
            const size_t from = std::min<size_t>(start, text.length()), to = std::min<size_t>(end, text.length());
            self->context_.pickFolder(self, text.substr(from, to - from), IDS_CHANGE_DIRECTORY, IDS_BROWSECHANGEDIRTEXT,
                                      [self, start, end](const std::wstring& folder) {
                auto* edit = self != nullptr ? dynamic_cast<QtDialogCombo*>(self->Control(IDC_FIND_LOOKIN)) : nullptr;
                if (edit == nullptr || self->searchInProgress_)
                    return;
                const find::LookInEdit done = find::InsertLookInPath(edit->Text(), start, end, folder);
                self->SetLookIn(done.text, static_cast<int>(done.caret));
            });
            return;
        }
        IFileSystem& files = QtPlatformFileSystem();
        std::wstring drives = find::LookInDrives(files.QueryLogicalDrives(),
                                                 [&files](const wchar_t* root) { return files.QueryDriveType(root); }, chosen == 4);
        if (drives.empty() && self->context_.separator == L'/')
            drives = L"/"; // no drive letters: everything is below the root
        self->SetLookIn(drives, static_cast<int>(drives.length()));
    };
    menuBar_->OpenDropDown(rows, QRect(global.right() + 1, global.top(), 0, 0), L"findLookInMenu",
                           [deliver] { QTimer::singleShot(0, [deliver] { deliver(0); }); }, false, -1, deliver);
}

void QtFindWindow::SetLookIn(const std::wstring& text, int caret)
{
    auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDC_FIND_LOOKIN));
    if (combo == nullptr)
        return;
    combo->SetText(text);
    SetFocusToId(IDC_FIND_LOOKIN); // the focus selects the text: the caret after it
    combo->SetEditSelection(caret, caret);
    Repaint();
}

find::FindPreset QtFindWindow::CurrentPreset() const
{
    find::FindPreset item;
    item.NamedText = Control(IDC_FIND_NAMED)->Text();
    item.LookInText = Control(IDC_FIND_LOOKIN)->Text();
    item.GrepText = Control(IDC_FIND_CONTAINING)->Text();
    item.FileTypeMode = context_.kept->fileTypeMode;
    item.SubDirectories = Checked(IDC_FIND_INCLUDE_SUBDIR);
    item.WholeWords = Checked(IDC_FIND_WHOLE);
    item.CaseSensitive = Checked(IDC_FIND_CASE);
    item.HexMode = Checked(IDC_FIND_HEX);
    item.RegularExpresions = Checked(IDC_FIND_REGULAR);
    item.Criteria = criteria_;
    item.ItemName = item.DefaultName(String(IDS_FF_IN));
    return item;
}

void QtFindWindow::LoadPreset(const find::FindPreset& preset, bool initial)
{
    if (!preset.NamedText.empty())
        Control(IDC_FIND_NAMED)->SetText(preset.NamedText);
    if (!initial && !preset.LookInText.empty())
        Control(IDC_FIND_LOOKIN)->SetText(preset.LookInText);
    if (!preset.GrepText.empty())
        Control(IDC_FIND_CONTAINING)->SetText(preset.GrepText);
    if (!initial)
        static_cast<QtDialogListCombo*>(Control(IDC_FIND_FILETYPE))->SetSelected(preset.FileTypeMode);
    criteria_ = preset.Criteria;
    SetChecked(IDC_FIND_INCLUDE_SUBDIR, preset.SubDirectories);
    SetChecked(IDC_FIND_CASE, preset.CaseSensitive);
    SetChecked(IDC_FIND_WHOLE, preset.WholeWords);
    regular_ = preset.RegularExpresions != 0;
    hexMode_ = !regular_ && preset.HexMode;
    SetChecked(IDC_FIND_REGULAR, regular_);
    SetChecked(IDC_FIND_HEX, hexMode_);
    if (!expanded_ && !Control(IDC_FIND_CONTAINING)->Text().empty())
    {
        SetChecked(IDC_FIND_GREP, true);
        Clicked(IDC_FIND_GREP);
    }
    UpdateAdvancedText();
    EnableControls();
}

bool QtFindWindow::SavedAction(const std::wstring& id, bool run)
{
    if (!context_.kept || searchInProgress_ || asking_)
        return false;
    for (const auto& item : context_.kept->presets)
        if (commands::SavedFindActionId(item.ActionDefinition()) == id)
        {
            if (run)
                LoadPreset(item, false);
            return true;
        }
    return false;
}

bool QtFindWindow::NamedAction(const std::wstring& id, bool run)
{
    if (id.rfind(L"core.find.saved-options.", 0) == 0)
        return SavedAction(id, run);
    if (!actionHost_ || !actionHost_->MainClient())
        return false;
    const auto choice = actionHost_->FindChoice(id);
    if (!choice || !ActionEnabled(choice->command, false))
        return false;
    if (!run)
        return true;
    const auto* list = static_cast<const QtDialogListView*>(Control(IDC_FIND_RESULTS));
    if (choice->command == CM_FIND_USERMENU)
    {
        std::vector<commands::UserMenuFile> files;
        for (size_t i = 0; i < found_.size(); ++i)
            if (list->Selected(static_cast<int>(i)))
                files.push_back({found_[i].path, found_[i].name, found_[i].isDir});
        if (files.empty())
            return false;
        actionHost_->MainClient()->RunUserMenuItem(choice->index, files);
    }
    else
    {
        const auto& file = found_[list->FocusedItem()];
        actionHost_->MainClient()->OpenFoundWith(file.path, file.name, choice->command == CM_FIND_EDIT_WITH, choice->index);
    }
    return true;
}

void QtFindWindow::OpenChoices(unsigned command)
{
    if (!menuBar_ || !actionHost_ || !ActionEnabled(command, false))
        return;
    std::vector<std::wstring> ids;
    const auto rows = actionHost_->FindChoiceRows(command, ids);
    if (rows.empty())
        return;
    const auto* list = static_cast<const QtDialogListView*>(Control(IDC_FIND_RESULTS));
    const auto point = mapToGlobal(list->LabelRect(list->FocusedItem()).bottomLeft());
    menuBar_->OpenDropDown(rows, QRect(point, QSize(0, 0)), L"findChoices", {}, false, -1,
                           [self = QPointer<QtFindWindow>(this), ids = std::move(ids), current = CaptureActionTarget()](unsigned id)
                           {
                               if (!self || !id || id > ids.size())
                                   return;
                               if (!current() || !self->NamedAction(ids[id - 1], true))
                                   QtMessageBox::Start(self->String(IDS_ERRORTITLE), self->String(IDS_ACTION_STALE), QtSystemIcon::Exclamation, self->Painter(), self);
                           });
}

void QtFindWindow::PrepareMenu(std::vector<QtMenuPopupRow>& rows)
{
    for (QtMenuPopupRow& row : rows)
        if (row.id == CM_FIND_SHOWERRORS || row.id == CM_FIND_FULLROWSEL)
            row.checked = context_.kept && (row.id == CM_FIND_SHOWERRORS ? context_.kept->showErrors : context_.kept->fullRowSelect);
    const auto context = FocusedId() == IDC_FIND_RESULTS ? L"core.find.results" : L"core.find";
    if (actionHost_)
        actionHost_->WindowShortcutHints(context, rows);
    if (!context_.kept || std::none_of(rows.begin(), rows.end(), [](const auto& row)
                                       { return row.id == CM_FIND_MANAGE; }))
        return;
    menuRevision_ = context_.kept->revision;
    savedMenu_.clear();
    for (const auto& item : context_.kept->presets)
    {
        auto label = item.ItemName.substr(0, item.ItemName.find(L'\t'));
        if (label.empty())
            continue;
        if (savedMenu_.empty())
            rows.emplace_back().separator = true;
        auto& row = rows.emplace_back();
        row.id = CM_FIND_OPTIONS_FIRST + static_cast<unsigned>(savedMenu_.size());
        row.isDefault = item.AutoLoad != FALSE;
        row.text = std::move(label);
        row.unavailable = searchInProgress_;
        savedMenu_.push_back(commands::SavedFindActionId(item.ActionDefinition()));
        if (actionHost_)
        {
            const auto hint = actionHost_->SavedFindHint(savedMenu_.back(), context);
            if (!hint.empty())
                row.text += L"\t" + hint;
        }
        if (savedMenu_.size() == CM_FIND_OPTIONS_LAST - CM_FIND_OPTIONS_FIRST)
            break;
    }
}

bool QtFindWindow::ActionEnabled(unsigned id, bool original) const
{
    const auto* list = dynamic_cast<const QtDialogListView*>(Control(IDC_FIND_RESULTS));
    if (!list || asking_)
        return false;
    const bool results = FocusedId() == IDC_FIND_RESULTS;
    const int index = list->FocusedItem();
    const bool focused = index >= 0 && static_cast<size_t>(index) < found_.size();
    const bool any = list->ItemCount() > 0;
    switch (id)
    {
    case CM_HELP_CONTENTS:
    case CM_HELP_INDEX:
    case CM_HELP_SEARCH:
    case CM_COMMAND_PALETTE:
        return actionHost_ != nullptr;
    case CM_FIND_NOW:
    case CM_FIND_DUPLICATES:
    case CM_FIND_LOAD_RESULTS:
        return !searchInProgress_;
    case CM_FIND_INTERSECT:
    case CM_FIND_SUBTRACT:
    case CM_FIND_APPEND:
    case CM_FIND_SAVE_RESULTS:
        return !searchInProgress_ && any;
    case CM_FIND_MESSAGES:
        return log_.Count() != 0;
    case CM_FIND_IGNORE:
        return QtFindIgnoreDialog::Template(catalog_) != nullptr;
    case CM_FIND_ADD_CURRENT:
    case CM_FIND_MANAGE:
        return context_.kept && context_.kept->presetsReadable && !context_.kept->managing && catalog_.FindDialog(IDD_FINDSETTINGS);
    case CM_FIND_FOCUS:
        return results && focused && context_.focusFile;
    case CM_FIND_USERMENU:
        return actionHost_ && results && list->SelectedCount() > 0;
    case CM_FIND_VIEW_WITH:
    case CM_FIND_EDIT_WITH:
        return actionHost_ && results && focused && !found_[index].isDir;
    case CM_FIND_VIEW:
    case CM_FIND_ALTVIEW:
    case CM_FIND_EDIT:
        return results && focused && !found_[index].isDir &&
               (id == CM_FIND_EDIT ? bool(context_.editFile) : bool(context_.viewFile));
    case CM_FIND_OPEN:
    case CM_FIND_OPENSEL:
        return results && list->SelectedCount() > 0 && context_.openFile;
    case CM_FIND_DELETE:
        return results && !searchInProgress_ && list->SelectedCount() > 0;
    case CM_FIND_CLIPCUT:
    case CM_FIND_CLIPCOPY:
        return results && list->SelectedCount() > 0 && context_.filesToClipboard;
    case CM_FIND_PROPERTIES:
        return results && list->SelectedCount() > 0;
    case CM_FIND_CLIPCOPYFULLNAME:
    case CM_FIND_CLIPCOPYNAME:
    case CM_FIND_CLIPCOPYFULLPATH:
    case CM_FIND_CLIPCOPYUNCNAME:
        return results && list->SelectedCount() == 1;
    case CM_FIND_SHOWERRORS:
    case CM_FIND_FULLROWSEL:
        return context_.kept != nullptr;
    case CM_FIND_HIDESEL:
        return results && list->SelectedCount() > 0;
    case CM_FIND_HIDE_DUP:
        return any;
    case CM_FIND_SELECTALL:
    case CM_FIND_INVERTSEL:
        return results && any;
    case CM_FIND_PATH:
    case CM_FIND_TIME:
        return any && !duplicates_;
    case CM_FIND_SIZE:
    case CM_FIND_NAME:
        return any && (!duplicates_ || ((duplicates_ & find::FindDuplicatesName) && (duplicates_ & find::FindDuplicatesSize)));
    case IDC_FIND_ADVANCED:
    case IDC_FIND_LOOKIN_BROWSE:
    case IDC_FIND_REGEXP_BROWSE:
        return !searchInProgress_ && Control(id) && Control(id)->Enabled() && Control(id)->Visible();
    default:
        return original;
    }
}

std::pair<std::uint64_t, std::uint64_t> QtFindWindow::DialogRevisions() const
{
    return {resultsGeneration_, context_.kept ? context_.kept->revision : 0};
}

void QtFindWindow::AttachActions(QtDialogHost& dialog, const std::wstring& context)
{
    if (!actionHost_)
        return;
    actionHost_->AttachDialogActions(dialog, menuBar_, context, [this]
                                     { return isVisible(); });
}

std::function<bool()> QtFindWindow::CaptureActionTarget() const
{
    const auto* list = static_cast<const QtDialogListView*>(Control(IDC_FIND_RESULTS));
    const auto focus = FocusedId();
    const auto index = list->FocusedItem();
    const auto generation = resultsGeneration_;
    using Target = std::pair<std::wstring, decltype(QtFileObjectKey(std::wstring{}))>;
    auto targets = std::make_shared<std::vector<Target>>();
    if (focus == IDC_FIND_RESULTS)
        for (size_t i = 0; i < found_.size(); ++i)
            if (static_cast<int>(i) == index || list->Selected(static_cast<int>(i)))
            {
                const auto path = PathJoin(NativePathFlavor(), found_[i].path, found_[i].name);
                targets->emplace_back(path, QtFileObjectKey(path));
            }
    const auto presets = context_.kept ? context_.kept->revision : 0;
    return [this, list, focus, generation, index, targets, presets]
    {
        return (!context_.kept || presets == context_.kept->revision) && !asking_ && focus == FocusedId() && generation == resultsGeneration_ && index == list->FocusedItem() &&
               std::all_of(targets->begin(), targets->end(), [](const Target& target)
                           { return QtFileObjectKey(target.first) == target.second; });
    };
}

void QtFindWindow::OpenPalette()
{
    if (!actionHost_ || asking_)
        return;
    const auto context = FocusedId() == IDC_FIND_RESULTS ? L"core.find.results" : L"core.find";
    actionHost_->OpenWindowPalette(this, context, CaptureActionTarget(), [this](unsigned command)
                                   { return ActionEnabled(command, false); }, [this](unsigned command)
                                   { Command(command); }, [this](const std::wstring& id, bool run)
                                   { return NamedAction(id, run); });
}

void QtFindWindow::Command(std::uint32_t id)
{
    if (id >= CM_FIND_OPTIONS_FIRST && id < CM_FIND_OPTIONS_LAST)
    {
        const auto index = id - CM_FIND_OPTIONS_FIRST;
        if (!context_.kept || menuRevision_ != context_.kept->revision || index >= savedMenu_.size() || !SavedAction(savedMenu_[index], true))
            QtMessageBox::Start(String(IDS_ERRORTITLE), String(IDS_FIND_PRESETS_CHANGED), QtSystemIcon::Exclamation, Painter(), this);
        return;
    }
    if (id == CM_FIND_ADD_CURRENT || id == CM_FIND_MANAGE)
    {
        if (!ActionEnabled(id, false) || !TransferData())
            return;
        if (id == CM_FIND_ADD_CURRENT)
        {
            context_.kept->presets.push_back(CurrentPreset());
            ++context_.kept->revision;
        }
        else
        {
            auto* dialog = new QtFindSettingsDialog(catalog_, context_.kept, CurrentPreset(), this);
            AttachActions(*dialog, L"core.find.settings");
            dialog->Open([dialog](int)
                         { dialog->deleteLater(); });
        }
        return;
    }
    if (id == CM_COMMAND_PALETTE)
    {
        OpenPalette();
        return;
    }
    if (id == CM_FIND_SELECTALL || id == CM_FIND_INVERTSEL)
    {
        auto* list = static_cast<QtDialogListView*>(Control(IDC_FIND_RESULTS));
        std::vector<bool> selected(list->ItemCount(), true);
        if (id == CM_FIND_INVERTSEL)
            for (int i = 0; i < list->ItemCount(); ++i)
                selected[i] = !list->Selected(i);
        list->SetItemStates(selected, list->FocusedItem());
        ++resultsGeneration_;
        EnableToolBar();
        UpdateStatusText();
        return;
    }
    if (id == CM_FIND_OPEN || id == CM_FIND_OPENSEL)
    {
        OnOpen(id == CM_FIND_OPEN);
        return;
    }
    if (id == IDC_FIND_REGEXP_BROWSE)
    {
        ExpressionsMenu();
        return;
    }
    if (id == IDC_FIND_LOOKIN_BROWSE)
    {
        LookInMenu();
        return;
    }
    if (id == CM_FIND_CLIPCUT || id == CM_FIND_CLIPCOPY)
    {
        OnCutOrCopy(id == CM_FIND_CLIPCUT);
        return;
    }
    if (id == CM_FIND_CLIPCOPYFULLNAME || id == CM_FIND_CLIPCOPYNAME || id == CM_FIND_CLIPCOPYFULLPATH || id == CM_FIND_CLIPCOPYUNCNAME)
    {
        OnCopyName(id);
        return;
    }
    if (id == CM_FIND_PROPERTIES)
    {
        OnProperties();
        return;
    }
    if ((id == CM_FIND_SHOWERRORS || id == CM_FIND_FULLROWSEL) && context_.kept)
    {
        bool& option = id == CM_FIND_SHOWERRORS ? context_.kept->showErrors : context_.kept->fullRowSelect;
        option = !option;
        for (QWidget* top : QApplication::topLevelWidgets()) // WM_USER_FINDFULLROWSEL to every Find window
            if (auto* find = dynamic_cast<QtFindWindow*>(top))
                find->ApplyFullRow();
        return;
    }
    if (id == IdOk)
    {
        // IDOK: a stop request while searching, else the start (ValidateData, TransferData)
        if (searchInProgress_)
            StopSearch();
        else if (ValidateData() && TransferData())
            StartSearch(IdOk);
        return;
    }
    if (id == IdCancel)
    {
        CloseRequested(processingEscape_);
        return;
    }
    if (id == IDC_FIND_ADVANCED)
    {
        // Advanced...: CFilterCriteriaDialog (its Directory box enabled) over the window; on OK the criteria taken and
        // their description beside the button
        if (QtAdvancedOptionsDialog::Template(catalog_) == nullptr)
            return;
        QPointer<QtFindWindow> self(this);
        auto* dialog = new QtAdvancedOptionsDialog(
            catalog_, criteria_, true,
            [self](const std::wstring& title, const std::wstring& text) {
                if (self)
                    QtMessageBox::Start(title, text, QtSystemIcon::Exclamation, QtControls(), self);
            },
            context_.cells.date, context_.cells.time, Painter(), this);
        dialog->setObjectName("advancedOptionsDialog");
        AttachActions(*dialog, L"core.find.criteria");
        dialog->Open([self, dialog](int result) {
            dialog->deleteLater();
            if (self && result == 1) // IDOK
            {
                self->criteria_ = dialog->Criteria();
                self->UpdateAdvancedText();
                self->Repaint();
            }
        });
        return;
    }
    switch (id)
    {
    case CM_HELP_CONTENTS:
        RequestHelp(IDD_FIND);
        return;
    case CM_HELP_INDEX:
    case CM_HELP_SEARCH:
        if (actionHost_)
            actionHost_->HelpCommand(id);
        return;
    case CM_FIND_VIEW: OnViewEditFile(false, false); return;
    case CM_FIND_ALTVIEW: OnViewEditFile(false, true); return;
    case CM_FIND_EDIT: OnViewEditFile(true, false); return;
    case CM_FIND_VIEW_WITH:
    case CM_FIND_EDIT_WITH:
    case CM_FIND_USERMENU:
        OpenChoices(id);
        return;
    case CM_FIND_NAME: SortItems(sally::find::FindSortName); return;
    case CM_FIND_PATH: SortItems(sally::find::FindSortPath); return;
    case CM_FIND_TIME: SortItems(sally::find::FindSortDate); return;
    case CM_FIND_SIZE: SortItems(sally::find::FindSortSize); return;
    case CM_FIND_SAVE_RESULTS: OnSaveResults(); return;
    case CM_FIND_LOAD_RESULTS: OnLoadResults(); return;
    case CM_FIND_HIDESEL:
    case CM_FIND_HIDE_DUP:
        if (ActionEnabled(id, false))
            HideRows(id == CM_FIND_HIDE_DUP);
        return;
    case CM_FIND_DELETE:
        // Shift: for good
        OnDelete((QGuiApplication::keyboardModifiers() & Qt::ShiftModifier) == 0);
        return;
    case CM_FIND_NOW:
        if (!searchInProgress_ && ValidateData() && TransferData())
            StartSearch(id);
        return;
    case CM_FIND_DUPLICATES:
        // what makes files the same asked first (CFindDuplicatesDialog), then the search
        if (!searchInProgress_ && ValidateData() && TransferData())
            AskDuplicates();
        return;
    case CM_FIND_INTERSECT:
    case CM_FIND_SUBTRACT:
    case CM_FIND_APPEND:
        // only over results, never while searching
        if (!searchInProgress_ && !found_.empty() && ValidateData() && TransferData())
            StartSearch(id);
        return;
    default: break;
    }
    if (id == CM_FIND_FOCUS)
    {
        OnFocusFile();
        return;
    }
    if (id == CM_FIND_MESSAGES)
    {
        if (auto* header = dynamic_cast<QtFindHeader*>(Control(IDC_FIND_FOUND_FILES)))
            header->StopFlash(); // TBHeader->StopFlashIcon()
        ShowLog();
        return;
    }
    if (id == CM_FIND_IGNORE)
    {
        EditIgnoreList();
        return;
    }
    if (id == IDC_FIND_STOP)
    {
        if (searchInProgress_)
            StopSearch();
        return;
    }
    QtDialogHost::Command(id);
}

void QtFindWindow::changeEvent(QEvent* event)
{
    QtDialogHost::changeEvent(event);
    // WM_ACTIVATE: the log icon's flashing postponed while another window was in front (FlashIconsOnActivation)
    if (event->type() == QEvent::ActivationChange && isActiveWindow())
        if (auto* header = dynamic_cast<QtFindHeader*>(Control(IDC_FIND_FOUND_FILES)))
            header->Activated();
}

void QtFindWindow::keyPressEvent(QKeyEvent* event)
{
    const bool results = FocusedId() == IDC_FIND_RESULTS;
    std::wstring saved;
    if (actionHost_)
        if (const auto mapped = actionHost_->WindowShortcut(results ? L"core.find.results" : L"core.find", *event, !results, &saved))
        {
            if (!saved.empty())
                NamedAction(saved, true);
            else if (*mapped && ActionEnabled(*mapped, false))
                Command(*mapped);
            return;
        }
    const auto mods = event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier);
    if (results && mods == Qt::ControlModifier && (event->key() == Qt::Key_H || event->key() == Qt::Key_A))
    {
        Command(event->key() == Qt::Key_H ? CM_FIND_HIDESEL : CM_FIND_SELECTALL);
        return;
    }
    if (mods & Qt::ControlModifier)
    {
        // TranslateAccelerator precedes the dialog's own edit and list keys.
        static const auto accelerators = commands::CoreDefaults();
        const auto chord = QtActionChord(*event);
        for (const auto& row : accelerators)
            if (row.Default.Context == L"core.find" && row.Default.Key == chord)
            {
                Command(row.Command);
                return;
            }
    }
    // ManageHiddenShortcuts: with the content's part hidden, the Alt letter of one of its controls shows
    // the part first (Search file content ticked), then goes on as the letter does
    if ((event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier)) == Qt::AltModifier &&
        !Checked(IDC_FIND_GREP) && event->key() >= Qt::Key_0 && event->key() <= Qt::Key_Z)
    {
        const wchar_t letter = static_cast<wchar_t>(event->key()); // Qt::Key_A is 'A'
        for (std::uint32_t id : {IDC_FIND_CONTAINING_TEXT, IDC_FIND_HEX, IDC_FIND_CASE, IDC_FIND_WHOLE, IDC_FIND_REGULAR})
        {
            const QtDialogControl* control = Control(id);
            const std::wstring text = control != nullptr ? control->Text() : std::wstring();
            const size_t amp = text.find(L'&');
            if (amp != std::wstring::npos && amp + 1 < text.size() && text[amp + 1] != L'&' &&
                QString(QChar(text[amp + 1])).toUpper().at(0).unicode() == letter)
            {
                SetChecked(IDC_FIND_GREP, true);
                Clicked(IDC_FIND_GREP);
                break;
            }
        }
    }
    // the message loop's SetProcessingEscape: IDCANCEL from the Esc key, not from the close box
    processingEscape_ = event->key() == Qt::Key_Escape && (event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier)) == 0;
    QtDialogHost::keyPressEvent(event);
    processingEscape_ = false;
}

void QtFindWindow::CloseRequested(bool escape)
{
    KeepPlacement();
    // IDCANCEL: while searching, "Do you want to stop searching?" (when on), then the search stopped and,
    // unless it was Esc, Find closed; idle, Esc asks "Do you want to close Find?" (when on), the close
    // box closes
    if (asking_)
        return;
    if (searchInProgress_)
    {
        auto stop = [this, escape] {
            if (searchInProgress_)
                StopSearch();
            if (!escape)
                QtDialogHost::Command(IdCancel);
        };
        if (context_.kept != nullptr && context_.kept->confirmStopFind)
            Ask(IDS_WANTTOSTOP, IDS_DONTSHOWAGAINSS, &context_.kept->confirmStopFind, [stop](bool yes) {
                if (yes)
                    stop();
            });
        else
            stop();
        return;
    }
    if (escape && context_.kept != nullptr && context_.kept->confirmCloseFind)
    {
        Ask(IDS_WANTTOCLOSEFIND, IDS_DONTSHOWAGAINCF, &context_.kept->confirmCloseFind, [this](bool yes) {
            if (yes)
                QtDialogHost::Command(IdCancel);
        });
        return;
    }
    QtDialogHost::Command(IdCancel);
}

void QtFindWindow::Ask(std::uint32_t text, std::uint32_t checkText, bool* confirm, std::function<void(bool yes)> answered)
{
    // MSGBOXEX_YESNO | MSGBOXEX_ESCAPEENABLED | MSGBOXEX_ICONQUESTION | MSGBOXEX_HINT, the title
    // IDS_WANTTOSTOPTITLE
    QtSallyMessageBoxSpec spec;
    spec.title = String(IDS_WANTTOSTOPTITLE);
    spec.text = String(text);
    spec.type = SallyBoxYesNo;
    spec.icon = QtSystemIcon::Question;
    spec.escapeEnabled = true;
    spec.checkText = String(checkText);
    spec.hint = true;
    spec.checked = !*confirm;
    asking_ = true;
    QPointer<QtFindWindow> self(this);
    QtSallyMessageBox::Start(
        catalog_, spec, Painter(), this,
        [self, confirm, answered, keep = context_.kept](int result, bool checked) {
            *confirm = !checked; // in 'keep'
            if (self == nullptr)
                return;
            self->asking_ = false;
            answered(result == 6); // IDYES
        },
        [self](const QPoint& at, const std::wstring& hint) {
            if (self != nullptr && self->context_.showHint)
                self->context_.showHint(self, at, hint);
        });
}

bool QtFindWindow::ValidateData()
{
    // CFindDialog::Validate: Named's masks must prepare (the error box, the wrong character selected in
    // Named); then at least one Look in folder (the error box, the focus to Look in)
    auto error = [this](std::uint32_t text) {
        QtMessageBox::Start(String(IDS_ERRORTITLE), String(text), QtSystemIcon::Exclamation, Painter(), this);
    };
    auto* named = dynamic_cast<QtDialogCombo*>(Control(IDC_FIND_NAMED));
    MaskGroup masks;
    int errorPos = 0;
    if (named != nullptr && !masks.Prepare(named->Text(), false, errorPos))
    {
        SetFocusToId(IDC_FIND_NAMED);
        named->SetEditSelection(errorPos, errorPos + 1);
        error(IDS_INCORRECTSYNTAX);
        return false;
    }
    const QtDialogControl* lookIn = Control(IDC_FIND_LOOKIN);
    bool any = false;
    for (const std::wstring& folder : sally::find::SplitLookInPathsW(lookIn != nullptr ? lookIn->Text() : std::wstring()))
        any = any || !folder.empty();
    if (!any)
    {
        SetFocusToId(IDC_FIND_LOOKIN);
        error(IDS_FF_EMPTYSTRING);
        return false;
    }
    return true;
}

bool QtFindWindow::TransferData()
{
    // Transfer (ttDataFromWindow): Named's and Look in's texts to the front of their histories; in
    // HEX-mode (not with an expression) Containing must be hex (HistoryComboBox: "String is not valid
    // hexadecimal pattern.", the wrong character selected), then to its history; the type kept for the
    // next search (Configuration.FindFileTypeMode)
    if (context_.kept == nullptr)
        return true;
    QtFindKept& kept = *context_.kept;
    auto remember = [this](std::uint32_t id, std::vector<std::wstring>& history) {
        auto* combo = dynamic_cast<QtDialogCombo*>(Control(id));
        if (combo == nullptr)
            return;
        const std::wstring text = combo->Text();
        if (!text.empty())
            HistoryAddToFront(history, 30, text, [](const std::wstring& a, const std::wstring& b) { return a == b; });
        combo->SetItems(history);
    };
    remember(IDC_FIND_NAMED, kept.namedHistory);
    remember(IDC_FIND_LOOKIN, kept.lookInHistory);
    if (const auto* type = dynamic_cast<const QtDialogListCombo*>(Control(IDC_FIND_FILETYPE)))
        kept.fileTypeMode = std::max(0, std::min(2, type->Selected()));
    auto* containing = dynamic_cast<QtDialogCombo*>(Control(IDC_FIND_CONTAINING));
    if (containing != nullptr && !Checked(IDC_FIND_REGULAR) && Checked(IDC_FIND_HEX))
    {
        const std::wstring text = containing->Text();
        size_t pos = 0;
        bool openedQuotes = false;
        size_t lastQuotes = std::wstring::npos;
        while (pos < text.length() &&
               (openedQuotes || text[pos] == L' ' || (text[pos] >= L'0' && text[pos] <= L'9') ||
                (text[pos] >= L'a' && text[pos] <= L'f') || (text[pos] >= L'A' && text[pos] <= L'F') || text[pos] == L'"'))
        {
            if (text[pos] == L'"')
            {
                openedQuotes = !openedQuotes;
                lastQuotes = pos;
            }
            pos++;
        }
        if (openedQuotes)
            pos = lastQuotes;
        if (pos < text.length())
        {
            SetFocusToId(IDC_FIND_CONTAINING);
            containing->SetEditSelection(static_cast<int>(pos), static_cast<int>(pos) + 1);
            QtMessageBox::Start(String(IDS_ERRORTITLE), String(IDS_STRINGISNOTHEX), QtSystemIcon::Exclamation, Painter(), this);
            return false;
        }
    }
    remember(IDC_FIND_CONTAINING, kept.grepHistory);
    return true;
}

void QtFindWindow::Clicked(std::uint32_t id)
{
    if (id == IDC_FIND_GREP)
    {
        // the content's part shown or hidden (Configuration.SearchFileContent); hidden, its controls
        // emptied
        const bool on = Checked(IDC_FIND_GREP);
        if (context_.kept != nullptr)
            context_.kept->searchFileContent = on;
        SetContentVisible(on);
        if (!on)
        {
            if (QtDialogControl* containing = Control(IDC_FIND_CONTAINING))
                containing->SetText(L"");
            for (std::uint32_t box : {IDC_FIND_HEX, IDC_FIND_CASE, IDC_FIND_WHOLE, IDC_FIND_REGULAR})
                SetChecked(box, false);
            hexMode_ = false;
            regular_ = false;
        }
        Repaint();
    }
    else if (id == IDC_FIND_HEX)
    {
        // HEX-mode turns Case sensitive on
        hexMode_ = Checked(IDC_FIND_HEX);
        if (hexMode_)
            SetChecked(IDC_FIND_CASE, true);
        Repaint();
    }
    else if (id == IDC_FIND_REGULAR)
    {
        // an expression turns HEX-mode off (and disables it)
        regular_ = Checked(IDC_FIND_REGULAR);
        if (regular_)
        {
            hexMode_ = false;
            SetChecked(IDC_FIND_HEX, false);
        }
        EnableControls();
    }
}

bool QtFindWindow::Checked(std::uint32_t id) const
{
    const auto* box = dynamic_cast<const QtDialogCheck*>(Control(id));
    return box != nullptr && box->Checked();
}

void QtFindWindow::SetChecked(std::uint32_t id, bool checked)
{
    if (auto* box = dynamic_cast<QtDialogCheck*>(Control(id)))
        box->SetChecked(checked);
}

void QtFindWindow::StartSearch(std::uint32_t command)
{
    auto* list = dynamic_cast<QtDialogListView*>(Control(IDC_FIND_RESULTS));
    if (list == nullptr || search_ != nullptr || context_.files == nullptr)
        return;
    if (auto* header = dynamic_cast<QtFindHeader*>(Control(IDC_FIND_FOUND_FILES)))
    {
        header->SetFoundCount(0);
        header->SetLogCounts(0, 0); // Log.Clean, SetErrorsInfosCount(0, 0)
    }
    log_.Clean();
    // the list emptied; the previous results gone (DestroyMembers: Find Now), taken for a refine
    // (TakeDataForRefine: Intersect, Subtract) or kept with the new ones after them (Append)
    QtFindSearchRequest request;
    if (command == CM_FIND_INTERSECT || command == CM_FIND_SUBTRACT)
    {
        request.refine = command == CM_FIND_INTERSECT ? sally::find::FindRefineIntersect : sally::find::FindRefineSubtract;
        request.earlier = std::move(found_);
        found_.clear();
    }
    else if (command == CM_FIND_APPEND)
        request.earlier = found_;
    else
        found_.clear();
    // GrepData.FindDuplicates, FindDupFlags: this search's
    duplicates_ = command == CM_FIND_DUPLICATES ? duplicatesAsked_ : 0;
    request.duplicates = duplicates_;
    request.duplicatesText = String(IDS_FIND_DUPS_RESULTS);
    ++resultsGeneration_;
    list->SetItemState(-1, false, false);
    list->SetItemCount(0);
    UpdateListViewItems();
    foundVisibleCount_ = 0;
    // BuildSerchForData: Named's masks (a bare fragment searched as a substring), each Look in folder
    const QtDialogControl* named = Control(IDC_FIND_NAMED);
    const QtDialogControl* lookIn = Control(IDC_FIND_LOOKIN);
    request.masks = sally::find::NormalizeFindMasksForSearch(named != nullptr ? named->Text() : std::wstring());
    for (const std::wstring& folder : sally::find::SplitLookInPathsW(lookIn != nullptr ? lookIn->Text() : std::wstring()))
        if (!folder.empty())
            request.folders.push_back(folder);
    const auto* subdirs = dynamic_cast<const QtDialogCheck*>(Control(IDC_FIND_INCLUDE_SUBDIR));
    request.includeSubDirs = subdirs == nullptr || subdirs->Checked();
    const auto* type = dynamic_cast<const QtDialogListCombo*>(Control(IDC_FIND_FILETYPE));
    request.fileTypeMode = type != nullptr ? std::max(0, type->Selected()) : 0;
    request.criteria = criteria_;
    request.ignore = IgnoreList();
    request.separator = context_.separator;
    request.logSkip = String(IDS_FINDLOG_SKIP);
    request.logDirError = String(IDS_DIRERRORFORMAT);
    request.errorText = [](std::uint32_t error) { return QtPlatformErrorText(error); };
    // the content's searchers (common/find/FindContent.h): a bad expression or hex text refused,
    // the list already emptied
    sally::find::FindContentOptions content;
    if (const QtDialogControl* containing = Control(IDC_FIND_CONTAINING))
        content.text = containing->Text();
    content.caseSensitive = Checked(IDC_FIND_CASE);
    content.wholeWords = Checked(IDC_FIND_WHOLE);
    content.regular = Checked(IDC_FIND_REGULAR);
    content.hex = Checked(IDC_FIND_HEX);
    // Configuration.EOL_*: the viewer's line ends (all on by default)
    auto search = std::make_unique<QtFindSearch>(*context_.files, std::move(request), nullptr, nullptr);
    const sally::find::FindContentPrepared prepared = search->PrepareContent(content);
    if (prepared.error != sally::find::FindContentPrepareError::None)
    {
        std::wstring message;
        if (prepared.error == sally::find::FindContentPrepareError::Hex)
            message = FormatValues(String(IDS_FIND_HEX_INVALID), {content.text});
        else
        {
            const std::wstring error = prepared.error == sally::find::FindContentPrepareError::RegExp
                                           ? sally::legacy_search::DecodeEngineAcp(prepared.engineText)
                                           : std::wstring();
            message = FormatValues(String(IDS_INVALIDREGEXP), {content.text, error});
        }
        QtMessageBox::Start(String(IDS_ERRORFINDINGFILE), message, QtSystemIcon::Exclamation, Painter(), this);
        return;
    }
    SetFocusToId(IDC_FIND_RESULTS);
    // the Find thread's notes come back to this window's thread (WM_USER_ADDFILE, IDC_FIND_STOP)
    QPointer<QtFindWindow> self(this);
    search_ = std::move(search);
    search_->SetNotifications(
        // one refresh queued at a time: the search asks every hundred items, and a refresh per ask (each
        // copying every item found) would keep this thread from its input, Stop's click included
        [self, pending = std::make_shared<std::atomic<bool>>(false)] {
            if (pending->exchange(true))
                return;
            QMetaObject::invokeMethod(self, [self, pending] {
                pending->store(false);
                if (self)
                    self->UpdateListViewItems();
            }, Qt::QueuedConnection);
        },
        [self] {
            QMetaObject::invokeMethod(self, [self] { if (self && self->searchInProgress_) self->StopSearch(); }, Qt::QueuedConnection);
        });
    // Find Now becomes Stop, without its drop-down arrow
    if (auto* findNow = dynamic_cast<QtDialogPushButton*>(Control(IdOk)))
    {
        findNow->SetSallyButton(0);
        findNow->SetText(String(IDS_FF_STOP));
    }
    searchInProgress_ = true;
    repaint_->start();
    // NORMAL_FINDING_CAPTION: "Find [Named: masks]"
    setWindowTitle(QString::fromStdWString(String(IDS_FF_NAME) + L" [" + String(IDS_FF_NAMED) + L" " +
                                           (named != nullptr ? named->Text() : std::wstring()) + L"]"));
    EnableControls();
    search_->Start();
}

void QtFindWindow::StopSearch()
{
    if (search_ == nullptr)
        return;
    search_->Stop();
    const bool stopped = search_->Stopped();
    found_ = search_->Items();
    log_ = search_->Log();
    search_.reset();
    searchInProgress_ = false;
    if (auto* findNow = dynamic_cast<QtDialogPushButton*>(Control(IdOk)))
    {
        findNow->SetSallyButton(QtDialogPushButton::SallyDropDown);
        findNow->SetText(findNowText_);
    }
    repaint_->stop();
    UpdateListViewItems();
    auto* bar = dynamic_cast<QtDialogStatusBar*>(Control(IDC_FIND_STATUS));
    if (bar != nullptr)
    {
        if (stopped)
            bar->SetPartText(1, String(IDS_STOPPED));
        else if (found_.empty())
            bar->SetPartText(1, String(duplicates_ != 0 ? IDS_FIND_NO_DUPS_FOUND : IDS_FIND_NO_FILES_FOUND));
        else
            UpdateStatusText();
    }
    setWindowTitle(QString::fromStdWString(String(IDS_FF_NAME)));
    EnableControls();
    if (!stopped && log_.ErrorCount() > 0 && context_.kept && context_.kept->showErrors)
        QTimer::singleShot(0, this, [this] { ShowLog(); }); // Options > Show Errors
}

void QtFindWindow::UpdateListViewItems()
{
    ++resultsGeneration_;
    auto* list = dynamic_cast<QtDialogListView*>(Control(IDC_FIND_RESULTS));
    if (list == nullptr)
        return;
    if (search_ != nullptr)
        found_ = search_->Items();
    const int count = static_cast<int>(found_.size());
    list->SetItemCount(count);
    // for the first added data, the first item focused and selected
    if (foundVisibleCount_ == 0 && count > 0)
        list->SetItemState(0, true, true);
    if (search_ != nullptr)
        log_ = search_->Log();
    if (auto* header = dynamic_cast<QtFindHeader*>(Control(IDC_FIND_FOUND_FILES)))
    {
        header->SetFoundCount(count);
        header->SetLogCounts(log_.ErrorCount(), log_.InfoCount()); // UpdateListViewItems: SetErrorsInfosCount
    }
    foundVisibleCount_ = count;
    EnableToolBar();
}

void QtFindWindow::EnableToolBar()
{
    auto* header = dynamic_cast<QtFindHeader*>(Control(IDC_FIND_FOUND_FILES));
    const auto* list = dynamic_cast<const QtDialogListView*>(Control(IDC_FIND_RESULTS));
    if (header == nullptr || list == nullptr)
        return;
    const bool lvFocused = FocusedId() == IDC_FIND_RESULTS;
    const int focused = list->FocusedItem();
    const int selected = list->SelectedCount();
    const bool focusedIsFile = focused >= 0 && static_cast<size_t>(focused) < found_.size() && !found_[static_cast<size_t>(focused)].isDir;
    header->EnableItem(CM_FIND_FOCUS, lvFocused && focused != -1);
    header->EnableItem(CM_FIND_VIEW, lvFocused && focusedIsFile);
    header->EnableItem(CM_FIND_EDIT, lvFocused && focusedIsFile);
    for (unsigned id : {CM_FIND_DELETE, CM_FIND_USERMENU, CM_FIND_PROPERTIES, CM_FIND_CLIPCUT, CM_FIND_CLIPCOPY})
        header->EnableItem(id, lvFocused && selected > 0);
    header->EnableItem(IDC_FIND_STOP, searchInProgress_);
}

void QtFindWindow::EnableControls()
{
    EnableToolBar();
    // while searching, the search's own controls disabled (the focus off them to the found items)
    const bool enable = !searchInProgress_;
    for (std::uint32_t id : {IDC_FIND_NAMED, IDC_FIND_LOOKIN, IDC_FIND_LOOKIN_BROWSE, IDC_FIND_INCLUDE_SUBDIR,
                             IDC_FIND_FILETYPE_TEXT, IDC_FIND_FILETYPE, IDC_FIND_GREP, IDC_FIND_ADVANCED})
        if (QtDialogControl* c = Control(id))
            c->SetEnabled(enable);
    // the content's controls (not their label): HEX-mode not with an expression; a focused HEX-mode
    // so disabled gives the focus to Containing
    if (expanded_)
        for (std::uint32_t id : {IDC_FIND_CONTAINING, IDC_FIND_REGEXP_BROWSE, IDC_FIND_HEX, IDC_FIND_WHOLE, IDC_FIND_CASE,
                                 IDC_FIND_REGULAR})
            if (QtDialogControl* c = Control(id))
                c->SetEnabled(enable && (id != IDC_FIND_HEX || !regular_));
    if (enable && regular_ && FocusedId() == IDC_FIND_HEX)
        SetFocusToId(IDC_FIND_CONTAINING);
    Repaint();
}

void QtFindWindow::UpdateStatusText()
{
    // the selection's summary: its files' size and the counts, or its files and folders when it
    // holds folders; nothing without a selection
    auto* bar = dynamic_cast<QtDialogStatusBar*>(Control(IDC_FIND_STATUS));
    const auto* list = dynamic_cast<const QtDialogListView*>(Control(IDC_FIND_RESULTS));
    if (bar == nullptr || list == nullptr)
        return;
    int files = 0, dirs = 0;
    std::uint64_t size = 0;
    for (size_t i = 0; i < found_.size(); i++)
        if (list->Selected(static_cast<int>(i)))
        {
            if (found_[i].isDir)
                dirs++;
            else
            {
                files++;
                size += found_[i].size;
            }
        }
    std::wstring text;
    if (files + dirs > 0)
        text = dirs > 0 ? ExpandPluralCountsW(files, dirs, String(IDS_PLURAL_X_SEL_FILES).c_str(), String(IDS_PLURAL_X_SEL_DIRS).c_str(),
                                              String(IDS_PLURAL_X_SEL_FILES_Y_SEL_DIRS).c_str())
                        : ExpandPluralBytesCountsW(size, PaneGroupedNumber(size, context_.cells.thousands), files, dirs,
                                                   String(IDS_PLURAL_X_BYTES_Y_SEL_FILES).c_str(),
                                                   String(IDS_PLURAL_X_BYTES_Y_SEL_DIRS).c_str(),
                                                   String(IDS_PLURAL_X_BYTES_Y_SEL_FILES_Z_SEL_DIRS).c_str());
    bar->SetPartText(1, text);
}

void QtFindWindow::SortItems(int sortBy)
{
    // CFoundFilesListView::SortItems: the items so far (while searching too) sorted, each keeping its
    // selection and focus, the focused one shown
    auto* list = dynamic_cast<QtDialogListView*>(Control(IDC_FIND_RESULTS));
    if (list == nullptr || sortBy == sally::find::FindSortAttr)
        return;
    UpdateListViewItems();
    std::vector<bool> selected;
    int focused = -1;
    auto sort = [&](std::vector<sally::find::FindFoundItem>& items) {
        std::vector<FoundRow> rows(items.size());
        for (size_t i = 0; i < items.size(); i++)
        {
            rows[i].item = std::move(items[i]);
            rows[i].selected = list->Selected(static_cast<int>(i));
            rows[i].focused = list->FocusedItem() == static_cast<int>(i);
        }
        if (duplicates_ != 0)
            sally::find::FindSortDuplicates(rows, static_cast<int>(rows.size()), sortBy, duplicates_, CompareFindText);
        else
            sally::find::FindSortItems(rows, static_cast<int>(rows.size()), sortBy, CompareFindText);
        selected.assign(rows.size(), false);
        for (size_t i = 0; i < rows.size(); i++)
        {
            items[i] = std::move(rows[i].item);
            selected[i] = rows[i].selected;
            if (rows[i].focused)
                focused = static_cast<int>(i);
        }
    };
    if (search_ != nullptr)
    {
        search_->WithItems(sort);
        found_ = search_->Items();
    }
    else
        sort(found_);
    list->SetItemCount(static_cast<int>(found_.size()));
    list->SetItemStates(selected, focused);
}

void QtFindWindow::HideRows(bool duplicates)
{
    if (duplicates)
        SortItems(find::FindSortPath);
    auto* list = static_cast<QtDialogListView*>(Control(IDC_FIND_RESULTS));
    const int count = list->ItemCount();
    std::vector<bool> hidden(count);
    const auto hide = [&](int i)
    {
        if (!duplicates)
            return list->Selected(i);
        const auto compare = [](const std::wstring& a, const std::wstring& b)
        { return QtPlatformPathsEqual(a, b) ? 0 : 1; };
        return i + 1 < count && find::FindSameResult(found_[i], found_[i + 1], compare);
    };
    const auto result = find::FindHideRows(count, duplicates, hide, [&](int i) { hidden[i] = true; });
    // The worker may already have appended more results after the last visible row.
    const auto remove = [&](std::vector<find::FindFoundItem>& items)
    {
        size_t keep = 0;
        for (size_t i = 0; i < items.size(); ++i)
            if (i >= hidden.size() || !hidden[i])
            {
                if (keep != i)
                    items[keep] = std::move(items[i]);
                ++keep;
            }
        items.resize(keep);
    };
    if (search_)
        search_->WithItems(remove);
    else
        remove(found_);
    UpdateListViewItems();
    std::vector<bool> selected(list->ItemCount());
    if (result.focus >= 0)
        selected[result.focus] = true;
    list->SetItemStates(selected, result.focus);
    EnableToolBar();
    if (!searchInProgress_)
        UpdateStatusText();
}

void QtFindWindow::OnCopyName(std::uint32_t id)
{
    // OnCopyNameToClipboard: one selected item's full name, name, folder or UNC name
    const auto* list = dynamic_cast<const QtDialogListView*>(Control(IDC_FIND_RESULTS));
    if (list == nullptr || list->SelectedCount() != 1)
        return;
    for (size_t i = 0; i < found_.size(); i++)
    {
        if (!list->Selected(static_cast<int>(i)))
            continue;
        const sally::find::FindFoundItem& item = found_[i];
        const std::wstring name = context_.nameText ? context_.nameText(item.name, item.isDir) : item.name;
        const std::wstring full = PathJoin(NativePathFlavor(), item.path, name);
        if (id == CM_FIND_CLIPCOPYUNCNAME)
        {
            if (context_.uncToClipboard)
                context_.uncToClipboard(full, this);
            return;
        }
        QGuiApplication::clipboard()->setText(
            QString::fromStdWString(id == CM_FIND_CLIPCOPYNAME ? name : id == CM_FIND_CLIPCOPYFULLPATH ? item.path : full));
        return;
    }
}

void QtFindWindow::OnProperties()
{
    // the shell's "properties" of the selected items (those of the first one's folder: the system's dialog takes one folder)
    const auto* list = dynamic_cast<const QtDialogListView*>(Control(IDC_FIND_RESULTS));
    if (list == nullptr)
        return;
    std::wstring folder;
    std::vector<std::wstring> names;
    for (size_t i = 0; i < found_.size(); i++)
        if (list->Selected(static_cast<int>(i)) && (names.empty() || QtPlatformPathsEqual(found_[i].path, folder)))
        {
            folder = found_[i].path;
            names.push_back(found_[i].name);
        }
    if (!names.empty())
        QtPlatformShowProperties(static_cast<std::uintptr_t>(winId()), folder, names);
}

void QtFindWindow::ApplyFullRow()
{
    if (auto* list = dynamic_cast<QtDialogListView*>(Control(IDC_FIND_RESULTS)); list != nullptr && context_.kept)
        list->SetFullRowSelect(context_.kept->fullRowSelect);
}

void QtFindWindow::OnCutOrCopy(bool cut)
{
    const auto* list = dynamic_cast<const QtDialogListView*>(Control(IDC_FIND_RESULTS));
    if (list == nullptr || !context_.filesToClipboard)
        return;
    std::vector<std::wstring> paths;
    for (size_t i = 0; i < found_.size(); i++)
        if (list->Selected(static_cast<int>(i)))
            paths.push_back(PathJoin(NativePathFlavor(), found_[i].path, found_[i].name));
    if (!paths.empty())
        context_.filesToClipboard(paths, cut);
}

void QtFindWindow::OnDelete(bool toRecycle)
{
    // OnDelete: the selected items to the shell's delete (the Recycle Bin or the trash, or for good with
    // Shift), then the rows whose files are gone removed. Windows' shell asks its own question; on POSIX,
    // which has none, the trash goes without asking (as the panels' delete) and a delete for good (or
    // from a drive without the trash) first asks Sally's own question, the panels' F8 one
    auto* list = dynamic_cast<QtDialogListView*>(Control(IDC_FIND_RESULTS));
    if (list == nullptr || list->SelectedCount() == 0 || searchInProgress_)
        return;
    std::vector<std::wstring> paths;
    int files = 0, dirs = 0;
    std::wstring single;
    bool trashEverywhere = true;
    for (size_t i = 0; i < found_.size(); i++)
        if (list->Selected(static_cast<int>(i)))
        {
            const sally::find::FindFoundItem& item = found_[i];
            paths.push_back(PathJoin(NativePathFlavor(), item.path, item.name));
            (item.isDir ? dirs : files)++;
            single = item.name;
            trashEverywhere = trashEverywhere && QtPlatformHasRecycleBin(item.path);
        }
    // the focused item (looked for after the first row, as native's ListView_GetNextItem(0, LVIS_FOCUSED))
    const int focused = list->FocusedItem() > 0 ? list->FocusedItem() : -1;
    const sally::find::FindFoundItem lastFocused = focused >= 0 ? found_[static_cast<size_t>(focused)] : sally::find::FindFoundItem();
    QPointer<QtFindWindow> self(this);
    auto deleteThem = [self, paths, focused, lastFocused](bool recycle) {
        if (self == nullptr)
            return;
        QGuiApplication::setOverrideCursor(Qt::WaitCursor);
        const std::uint32_t error = QtPlatformShellDelete(static_cast<std::uintptr_t>(self->winId()), paths, recycle);
        QGuiApplication::restoreOverrideCursor();
        if (self == nullptr) // closed with Sally meanwhile
            return;
        if (error != 0 && error != ERROR_CANCELLED)
            QtMessageBox::Start(self->String(IDS_ERRORTITLE), QtPlatformErrorText(error), QtSystemIcon::Exclamation, self->Painter(),
                                self);
        self->RemoveDeletedItems(focused, lastFocused);
    };
    if (QtPlatformShellAsks() || (toRecycle && trashEverywhere))
    {
        deleteThem(toRecycle);
        return;
    }
    // gPrompter->ConfirmDelete's question (the panels'), then for good
    const std::wstring what = files + dirs == 1 ? String(dirs == 1 ? IDS_QUESTION_DIRECTORY : IDS_QUESTION_FILE)
                                                : ExpandPluralCountsW(files, dirs, String(IDS_PLURAL_X_FILES).c_str(),
                                                                      String(IDS_PLURAL_X_DIRS).c_str(),
                                                                      String(IDS_PLURAL_X_FILES_Y_DIRS).c_str());
    const std::wstring question = PaneDeleteQuestion(String(IDS_CONFIRM_DELETE), what, files + dirs == 1 ? single : std::wstring());
    QtMessageBox::Start(L"Confirm Delete", question, QtSystemIcon::Question, Painter(), this,
                        [deleteThem](int answer) {
                            if (answer == 6) // IDYES
                                deleteThem(false);
                        },
                        QtMessageBoxButtons::YesNoCancel);
}

void QtFindWindow::RemoveDeletedItems(int lastFocusedIndex, const sally::find::FindFoundItem& lastFocused)
{
    // CheckAndRemoveSelectedItems(FALSE): a selected row is removed when its file is no more; then the
    // selection cleared, the last focused item found again by name and folder (else the row at its index,
    // within the count; else the first) selected and focused
    auto* list = dynamic_cast<QtDialogListView*>(Control(IDC_FIND_RESULTS));
    if (list == nullptr || context_.files == nullptr)
        return;
    int removed = 0;
    for (int i = static_cast<int>(found_.size()) - 1; i >= 0; i--)
        if (list->Selected(i))
        {
            const auto& item = found_[static_cast<size_t>(i)];
            const auto path = PathJoin(NativePathFlavor(), item.path, item.name);
            if (context_.files->GetFileAttributes(path.c_str()) == INVALID_FILE_ATTRIBUTES)
            {
                found_.erase(found_.begin() + i);
                removed++;
            }
        }
    if (removed == 0)
        return;
    const int total = static_cast<int>(found_.size());
    ++resultsGeneration_;
    list->SetItemCount(total);
    if (total > 0)
    {
        int select = -1;
        if (lastFocusedIndex != -1)
        {
            for (int i = 0; i < total; i++)
                if (!lastFocused.name.empty() && CompareFindText(found_[static_cast<size_t>(i)].name, lastFocused.name) == 0 &&
                    !lastFocused.path.empty() && CompareFindText(found_[static_cast<size_t>(i)].path, lastFocused.path) == 0)
                {
                    select = i;
                    break;
                }
            if (select == -1)
                select = std::min(lastFocusedIndex, total - 1);
        }
        if (select == -1)
            select = 0;
        std::vector<bool> selected(static_cast<size_t>(total), false);
        selected[static_cast<size_t>(select)] = true;
        list->SetItemStates(selected, select);
    }
    else
        list->SetItemStates({}, -1);
    UpdateListViewItems();
    EnableToolBar();
    UpdateStatusText();
}

namespace
{
// FormatStrW over a catalog text: its %s and %u in order
std::wstring FormatResultsText(std::wstring text, const std::vector<std::wstring>& values)
{
    size_t at = 0;
    for (const std::wstring& value : values)
    {
        at = text.find(L'%', at);
        if (at == std::wstring::npos || at + 1 >= text.size())
            break;
        text.replace(at, 2, value);
        at += value.size();
    }
    return text;
}

sally::find::FindResultsIo ResultsIo(IFileSystem* files)
{
    sally::find::FindResultsIo io;
    io.fs = files != nullptr ? files : &QtPlatformFileSystem();
    io.errorText = [](DWORD error) {
        std::wstring text = QtPlatformErrorText(error);
        while (!text.empty() && (text.back() == L'\r' || text.back() == L'\n' || text.back() == L'.'))
            text.pop_back();
        return text;
    };
    return io;
}
}

void QtFindWindow::ShowResultsError(std::uint32_t text, const std::wstring& error)
{
    QtMessageBox::Start(String(IDS_ERRORTITLE), FormatResultsText(String(text), {error}), QtSystemIcon::Exclamation, Painter(),
                        this);
}

void QtFindWindow::BrowseResultsFile(bool save, std::function<void(const std::wstring& file, int format)> chosen)
{
    // IDS_FIND_RESULTS_FILTER: "label|pattern|label|pattern|"; each label names its pattern in brackets, as Qt
    // reads a filter
    QStringList filters;
    const QStringList parts = QString::fromStdWString(String(IDS_FIND_RESULTS_FILTER)).split(QLatin1Char('|'));
    for (int i = 0; i + 1 < parts.size(); i += 2)
        if (!parts[i].isEmpty())
            filters << (parts[i].contains(QLatin1Char('(')) ? parts[i] : parts[i] + QStringLiteral(" (") + parts[i + 1] + QLatin1Char(')'));
    auto* dialog = new QFileDialog(this, QString::fromStdWString(String(save ? IDS_FIND_RESULTS_SAVE_TITLE : IDS_FIND_RESULTS_LOAD_TITLE)));
    QtFitFileDialogColumns(dialog); // the Detail view's columns as wide as their values
    dialog->setObjectName(save ? QStringLiteral("findSaveResults") : QStringLiteral("findLoadResults"));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    // OFN_OVERWRITEPROMPT (the dialog asks) or OFN_FILEMUSTEXIST
    dialog->setAcceptMode(save ? QFileDialog::AcceptSave : QFileDialog::AcceptOpen);
    dialog->setFileMode(save ? QFileDialog::AnyFile : QFileDialog::ExistingFile);
    dialog->setNameFilters(filters);
    QPointer<QtFindWindow> self(this);
    // closed either way: Find active again, as the system's dialog leaves its owner
    connect(dialog, &QFileDialog::finished, this, [self](int) {
        if (self != nullptr)
            self->activateWindow();
    });
    connect(dialog, &QFileDialog::fileSelected, this, [self, dialog, filters, save, chosen](const QString& selected) {
        if (self == nullptr)
            return;
        std::wstring file = selected.toStdWString();
        const DWORD filterIndex = static_cast<DWORD>(filters.indexOf(dialog->selectedNameFilter()) + 1); // nFilterIndex
        sally::find::FindResultsFormat format = sally::find::FindResultsFormat::Csv;
        if (!sally::find::TryFindResultsFormatFromPathOrFilter(file, filterIndex, &format))
        {
            QtMessageBox::Start(self->String(IDS_ERRORTITLE), self->String(IDS_FIND_RESULTS_UNSUPPORTED), QtSystemIcon::Exclamation,
                                self->Painter(), self);
            return;
        }
        if (!save)
        {
            chosen(file, static_cast<int>(format));
            return;
        }
        // the extension the filter gives, added when the name had none; a file of that name asked about
        // (ConfirmFindResultsOverwriteIfNeeded: the dialog asked only about the name typed)
        const size_t slash = file.find_last_of(self->context_.separator == L'/' ? L"/" : L"\\/");
        const size_t dot = file.find_last_of(L'.');
        const bool hadExtension = dot != std::wstring::npos && (slash == std::wstring::npos || dot > slash);
        sally::find::AppendFindResultsDefaultExtension(file, format);
        IFileSystem& files = self->context_.files != nullptr ? *self->context_.files : QtPlatformFileSystem();
        if (hadExtension || !files.FileExists(file.c_str()))
        {
            chosen(file, static_cast<int>(format));
            return;
        }
        QtMessageBox::Start(self->String(IDS_QUESTION), file, QtSystemIcon::Question, self->Painter(), self,
                            [chosen, file, format](int answer) {
                                if (answer == 6) // IDYES
                                    chosen(file, static_cast<int>(format));
                            },
                            QtMessageBoxButtons::YesNo);
    });
    dialog->open();
}

void QtFindWindow::OnSaveResults()
{
    // OnSaveResults: the found items as they are listed (their order, the sort's), never while searching
    if (searchInProgress_ || found_.empty())
        return;
    std::vector<sally::find::FindResultRecord> records;
    records.reserve(found_.size());
    for (const sally::find::FindFoundItem& item : found_)
    {
        sally::find::FindResultRecord record;
        record.Path = item.path;
        record.Name = item.name;
        record.Size = item.size;
        record.LastWrite = item.lastWrite;
        record.Attr = item.attributes;
        record.IsDir = item.isDir;
        records.push_back(record);
    }
    QPointer<QtFindWindow> self(this);
    BrowseResultsFile(true, [self, records](const std::wstring& file, int format) {
        if (self == nullptr)
            return;
        std::wstring error;
        if (!sally::find::SaveFindResultsFile(ResultsIo(self->context_.files), file,
                                              static_cast<sally::find::FindResultsFormat>(format), records, &error))
            self->ShowResultsError(IDS_FIND_RESULTS_SAVE_ERROR, error);
    });
}

void QtFindWindow::OnLoadResults()
{
    // OnLoadResults: the file's items (each looked up again: a path that is no more is skipped), then the
    // question - Yes replaces the found items, No appends to them, Cancel keeps them
    if (searchInProgress_)
        return;
    QPointer<QtFindWindow> self(this);
    BrowseResultsFile(false, [self](const std::wstring& file, int format) {
        if (self == nullptr || self->searchInProgress_)
            return;
        std::vector<sally::find::FindResultRecord> records;
        size_t skipped = 0;
        std::wstring error;
        if (!sally::find::LoadFindResultsFile(ResultsIo(self->context_.files), file,
                                              static_cast<sally::find::FindResultsFormat>(format), records, &skipped, &error))
        {
            self->ShowResultsError(IDS_FIND_RESULTS_LOAD_ERROR, error);
            return;
        }
        if (records.empty())
        {
            QtMessageBox::Start(self->String(IDS_INFOTITLE), self->String(IDS_FIND_RESULTS_LOAD_EMPTY), QtSystemIcon::Asterisk,
                                self->Painter(), self);
            return;
        }
        QtMessageBox::Start(
            self->String(IDS_QUESTION), self->String(IDS_FIND_RESULTS_LOAD_MODE), QtSystemIcon::Question, self->Painter(), self,
            [self, records, skipped](int answer) {
                if (self == nullptr || self->searchInProgress_ || (answer != 6 && answer != 7)) // IDYES, IDNO
                    return;
                auto* list = dynamic_cast<QtDialogListView*>(self->Control(IDC_FIND_RESULTS));
                const bool replace = answer == 6;
                const bool wasEmpty = self->found_.empty();
                if (replace)
                    self->found_.clear();
                // the duplicates' groups and shading go (ClearDuplicateState), the refines with them
                for (sally::find::FindFoundItem& item : self->found_)
                {
                    item.group = 0;
                    item.different = 0;
                }
                self->duplicates_ = 0;
                for (const sally::find::FindResultRecord& record : records)
                {
                    sally::find::FindFoundItem item;
                    item.path = record.Path;
                    item.name = record.Name;
                    item.size = record.Size;
                    item.attributes = record.Attr;
                    item.lastWrite = record.LastWrite;
                    item.isDir = record.IsDir;
                    self->found_.push_back(item);
                }
                if (replace || wasEmpty)
                {
                    self->foundVisibleCount_ = 0; // the first item focused and selected
                    if (list != nullptr)
                        list->SetItemStates({}, -1);
                }
                self->UpdateListViewItems();
                self->UpdateStatusText();
                if (skipped > 0)
                    QtMessageBox::Start(self->String(IDS_INFOTITLE),
                                        FormatResultsText(self->String(IDS_FIND_RESULTS_LOAD_REPORT),
                                                          {std::to_wstring(records.size()), std::to_wstring(skipped)}),
                                        QtSystemIcon::Asterisk, self->Painter(), self);
            },
            QtMessageBoxButtons::YesNoCancel);
    });
}

void QtFindWindow::AskDuplicates()
{
    const SalLangDialog* tmpl = catalog_.FindDialog(IDD_FIND_DUPLICATE);
    if (tmpl == nullptr || context_.kept == nullptr)
        return;
    auto* dialog = new QtFindDuplicatesDialog(catalog_, *tmpl, Painter(), this, *context_.kept);
    dialog->setObjectName(QStringLiteral("findDuplicates"));
    AttachActions(*dialog, L"core.find.duplicates");
    QPointer<QtFindWindow> self(this);
    std::shared_ptr<QtFindKept> kept = context_.kept;
    dialog->Open([self, dialog, kept](int result) {
        dialog->deleteLater();
        if (self == nullptr || result != 1 || self->searchInProgress_) // IDOK
            return;
        unsigned flags = 0;
        if (kept->sameName)
            flags |= sally::find::FindDuplicatesName;
        if (kept->sameSize)
            flags |= sally::find::FindDuplicatesSize;
        if (kept->sameContent)
            flags |= sally::find::FindDuplicatesSize | sally::find::FindDuplicatesContent;
        if ((flags & (sally::find::FindDuplicatesName | sally::find::FindDuplicatesSize)) == 0)
            return;
        self->duplicatesAsked_ = flags;
        self->StartSearch(CM_FIND_DUPLICATES);
    });
}

void QtFindWindow::OnFocusFile()
{
    const auto* list = dynamic_cast<const QtDialogListView*>(Control(IDC_FIND_RESULTS));
    const int index = list != nullptr ? list->FocusedItem() : -1;
    if (index < 0 || static_cast<size_t>(index) >= found_.size() || !context_.focusFile)
        return;
    const sally::find::FindFoundItem& item = found_[static_cast<size_t>(index)];
    context_.focusFile(item.path, item.name);
}

void QtFindWindow::OnViewEditFile(bool edit, bool alternate)
{
    // GetFocusedFile: the focused item, a file (a folder: nothing)
    const auto* list = dynamic_cast<const QtDialogListView*>(Control(IDC_FIND_RESULTS));
    const int index = list != nullptr ? list->FocusedItem() : -1;
    if (index < 0 || static_cast<size_t>(index) >= found_.size())
        return;
    const sally::find::FindFoundItem& item = found_[static_cast<size_t>(index)];
    if (item.isDir)
        return;
    if (edit && context_.editFile)
        context_.editFile(item.path, item.name);
    else if (!edit && context_.viewFile)
    {
        // nothing searched for leaves the viewer's own text
        if (const sally::find::FindPreset searched = CurrentPreset(); context_.viewerFind && !searched.GrepText.empty())
            context_.viewerFind(searched);
        context_.viewFile(item.path, item.name, alternate);
    }
}

void QtFindWindow::OnOpen(bool onlyFocused)
{
    // the focused item (users opened many by accident with all the selected ones); Shift+Enter opens
    // every selected item
    const auto* list = dynamic_cast<const QtDialogListView*>(Control(IDC_FIND_RESULTS));
    if (list == nullptr || list->SelectedCount() == 0 || !context_.openFile)
        return;
    for (size_t i = 0; i < found_.size(); i++)
    {
        const bool wanted = onlyFocused ? static_cast<int>(i) == list->FocusedItem() : list->Selected(static_cast<int>(i));
        if (wanted)
            context_.openFile(found_[i].path, found_[i].name);
    }
}

bool QtFindWindow::CellPath(QImage& cell, const QRect& box, int item, bool, bool) const
{
    // the Path cell drawn by its owner (NM_CUSTOMDRAW, CDRF_SKIPDEFAULT): the window's colours (the
    // full row's selection is off), the path compacted to the cell less 5 pixels each side
    // (PathCompactPathW), DT_VCENTER | DT_LEFT, clipped
    if (item < 0 || static_cast<size_t>(item) >= found_.size())
        return false;
    const QtControlColors& c = Painter().Colors();
    // a duplicates' shaded group: the face (dark: the inactive selection's colour)
    const bool duplicate = duplicates_ != 0 && found_[static_cast<size_t>(item)].different == 1;
    Fill(cell, box, duplicate ? (c.dark ? DialogDarkInactiveSelection : c.systemFace) : c.window);
    const QRect r = box.adjusted(5, 0, -5, 0);
    if (r.width() <= 0)
        return true;
    const QtGdiText& text = Text();
    const std::wstring shown = text.CompactPath(found_[static_cast<size_t>(item)].path, r.width());
    const int y = r.height() / 2 - text.Metrics().height / 2;
    DrawClipped(cell, r, [&](QImage& part, int ox, int oy) { text.DrawPlain(part, ox, oy + y, shown, Color(c.windowText)); });
    return true;
}

void QtFindWindow::InitColumns()
{
    auto* list = dynamic_cast<QtDialogListView*>(Control(IDC_FIND_RESULTS));
    if (list == nullptr)
        return;
    // Name, Path left; Size, Date, Time, Attr right (LVCFMT_RIGHT set at the third and kept)
    const std::uint32_t headers[] = {IDS_FOUNDFILESCOLUMN1, IDS_FOUNDFILESCOLUMN2, IDS_FOUNDFILESCOLUMN3,
                                     IDS_FOUNDFILESCOLUMN4, IDS_FOUNDFILESCOLUMN5, IDS_FOUNDFILESCOLUMN6};
    for (size_t i = 0; i < std::size(headers); i++)
        list->InsertColumn(String(headers[i]), i >= 2);
    FitColumnWidths();
}

void QtFindWindow::FitColumnWidths()
{
    // CFoundFilesListView::FitColumnWidths: for the list's present size; the opener fits them again once the kept
    // size is applied, which comes after the columns are made (from the first size Path had almost nothing left)
    auto* list = dynamic_cast<QtDialogListView*>(Control(IDC_FIND_RESULTS));
    if (list == nullptr)
        return;
    // the widths from the texts measured (common/find/FindColumns.h): the longest time of a
    // morning and an evening, the short date of 2000-12-30 (the longest)
    sally::find::FindColumnTexts texts;
    texts.attributes = list->StringWidth(L"ARH");
    SYSTEMTIME st{};
    st.wYear = 2000;
    st.wMonth = 12;
    st.wDay = 30;
    st.wHour = 10;
    st.wMinute = 59;
    st.wSecond = 59;
    if (context_.cells.time)
    {
        const int morning = list->StringWidth(context_.cells.time(st));
        st.wHour = 20;
        texts.time = std::max(morning, list->StringWidth(context_.cells.time(st)));
    }
    if (context_.cells.date)
        texts.date = list->StringWidth(context_.cells.date(st));
    texts.size = list->StringWidth(L"000 000 000 000");
    texts.name = list->StringWidth(L"XXXXXXXX.XXX");
    texts.nameWidthSetting = context_.kept != nullptr ? context_.kept->nameWidth : -1; // Configuration.FindColNameWidth
    const std::array<int, 6> widths = sally::find::FindColumnWidths(texts, list->ClientWidth(), 17 /* SM_CXHSCROLL */);
    for (size_t column : {5, 4, 3, 2, 0, 1})
        list->SetColumnWidth(column, widths[column]);
}

int QtFindWindow::StatusBarHeight() const
{
    // STATUSBAR_ComputeHeight: the font's height with its internal leading (2 without one) and the
    // border twice, at least the minimum (SM_CYSIZE, made even), and the vertical border (2); the
    // style's pane has no content margins to grow it by (GetThemeBackgroundExtent fails)
    const QtGdiTextMetrics m = Text().Metrics();
    const int margin = m.internalLeading != 0 ? m.internalLeading : 2;
    const int minimum = CaptionButtonHeight() & ~1;
    return std::max(m.height + margin + 2 * 1, minimum) + 2;
}

void QtFindWindow::SetTwoStatusParts(bool two)
{
    // the hint or the searching text between a part the margin wide and the grip's (the progress
    // bar's part comes with the search)
    auto* bar = dynamic_cast<QtDialogStatusBar*>(Control(IDC_FIND_STATUS));
    if (bar == nullptr)
        return;
    const int margin = params_.hMargin - 4;
    const int gripWidth = ScrollWidth(); // not zoomed: SM_CXVSCROLL
    const int progressWidth = two ? 104 : 0;
    int middle = bar->Rect().width() - progressWidth - gripWidth;
    if (two)
        middle -= 10; // the spacing from the progress bar
    bar->SetParts({margin, middle, -1});
}

void QtFindWindow::CaretAtStart()
{
    if (auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDC_FIND_NAMED)))
        combo->SetEditSelection(0, 0);
}

void QtFindWindow::UpdateAdvancedText()
{
    QtDialogControl* advanced = Control(IDC_FIND_ADVANCED_TEXT);
    if (advanced == nullptr)
        return;
    BOOL dirty = FALSE;
    const SalFilterCriteriaTexts texts{String(IDS_FFA_OPTIONS), String(IDS_FFA_ATTRIBUTES), String(IDS_FFA_SIZE),
                                       String(IDS_FFA_DATE),    String(IDS_FFA_TIME),       String(IDS_FFA_NONE)};
    advanced->SetText(criteria_.Description(texts, dirty));
    advanced->SetEnabled(dirty != FALSE);
}

void QtFindWindow::PaintBackground(QImage& client) const
{
    QtDialogHost::PaintBackground(client);
    if (!Painter().Colors().dark)
        return;
    // PaintFindDialogSeparatorLines: a line through each hidden etched line's middle
    for (std::uint32_t id : {IDC_FIND_LINE1, IDC_FIND_LINE2})
        if (const QtDialogControl* line = Control(id))
        {
            const QRect r = line->Rect();
            const int bottom = r.top() + r.height();
            const int y = std::max(r.top(), std::min(bottom - 1, (r.top() + bottom) / 2));
            Fill(client, QRect(r.left(), y, r.width(), 1), FindDarkSectionLine);
        }
}

void QtFindWindow::ClientResized()
{
    Layout();
    KeepPlacement();
}

void QtFindWindow::KeepPlacement()
{
    // GetWindowPlacement at WM_DESTROY (here as the window changes: the settings may be saved while it is
    // open): the outer frame's normal rectangle, the state, the Name column's width
    if (context_.kept == nullptr || !isVisible())
        return;
    QtFindKept& kept = *context_.kept;
    const QRect frameRect = frameGeometry(), clientRect = geometry();
    QRect normal = isMaximized() || isMinimized() ? normalGeometry() : clientRect;
    normal.adjust(frameRect.left() - clientRect.left(), frameRect.top() - clientRect.top(), frameRect.right() - clientRect.right(),
                  frameRect.bottom() - clientRect.bottom());
    kept.placed = true;
    kept.left = normal.left();
    kept.top = normal.top();
    kept.right = normal.left() + normal.width();
    kept.bottom = normal.top() + normal.height();
    kept.show = isMaximized() ? 3 : 1;
    if (const auto* list = dynamic_cast<const QtDialogListView*>(Control(IDC_FIND_RESULTS)))
        kept.nameWidth = list->ColumnWidth(0);
}

void QtFindWindow::Layout()
{
    const sally::find::FindLayoutPlacement l = sally::find::FindLayoutControls(params_, ClientWidth(), ClientHeight(), combosH_);
    auto place = [this](std::uint32_t id, const QRect& r) { SetControlRect(id, r); };
    auto move = [this](std::uint32_t id, int x, int y) {
        if (QtDialogControl* c = Control(id))
            SetControlRect(id, QRect(x, y, c->Rect().width(), c->Rect().height()));
    };
    auto size = [this](std::uint32_t id, int width, int height) {
        if (QtDialogControl* c = Control(id))
            SetControlRect(id, QRect(c->Rect().left(), c->Rect().top(), width, height));
    };
    place(0, QtRectOf(l.menuBar));
    if (menuBar_ != nullptr)
        menuBar_->setGeometry(QtRectOf(l.menuBar));
    place(IDC_FIND_STATUS, QtRectOf(l.statusBar));
    SetTwoStatusParts(false);
    move(IDC_FIND_ADVANCED, l.advancedX, l.advancedY);
    place(IDC_FIND_ADVANCED_TEXT, QtRectOf(l.advancedText));
    place(IDC_FIND_FOUND_FILES, QtRectOf(l.header));
    place(IDC_FIND_RESULTS, QtRectOf(l.results));
    place(IDC_FIND_LINE1, QtRectOf(l.line1));
    size(IDC_FIND_NAMED, l.namedWidth, l.combosHeight);
    move(IdOk, l.findNowX, l.findNowY);
    size(IDC_FIND_LOOKIN, l.lookInWidth, l.combosHeight);
    move(IDC_FIND_LOOKIN_BROWSE, l.browseX, l.browseY);
    size(IDC_FIND_CONTAINING, l.containingWidth, l.combosHeight);
    move(IDC_FIND_REGEXP_BROWSE, l.regExpBrowseX, l.regExpBrowseY);
    size(IDC_FIND_LINE2, l.line2Width, 2);
    Repaint();
}

void QtFindWindow::SetContentVisible(bool visible)
{
    if (expanded_ == visible)
        return;
    sally::find::FindSetContentVisible(params_, expanded_, visible);
    // when the controls appear, they are enabled as the state wants; hidden, all disabled
    expanded_ = visible;
    if (visible)
    {
        if (QtDialogControl* label = Control(IDC_FIND_CONTAINING_TEXT))
            label->SetEnabled(true);
        EnableControls();
    }
    for (std::uint32_t id : ContentIds)
        if (QtDialogControl* c = Control(id))
        {
            c->SetVisible(visible);
            if (!visible)
                c->SetEnabled(false);
        }
    // the window grown to its new least height (SetWindowPos to MinDlgH) unless minimized or maximized
    setMinimumSize(params_.minWindowWidth, params_.minWindowHeight);
    Layout();
}

std::wstring QtFindWindow::String(std::uint32_t id) const
{
    std::wstring s;
    catalog_.FindString(id, s);
    return s;
}

void QtFindWindow::ShowLog()
{
    // OnShowLog: nothing while the log is empty; the dialog modal over the window
    if (log_.Count() == 0 || QtFindLogDialog::Template(catalog_) == nullptr)
        return;
    QtFindLogContext context;
    if (context_.captureFocusTarget)
        context.focusCurrent = context_.captureFocusTarget();
    context.focus = [this](const std::wstring& path) {
        std::wstring folder, name;
        if (context_.focusFile && sally::find::SplitFindLogFocusPath(path, folder, name, context_.separator))
            context_.focusFile(folder, name);
    };
    context.ignore = [this](const std::wstring& path) {
        // FindIgnore.AddUnique(TRUE, path): on, once
        auto& list = IgnoreList();
        for (const sally::find::FindIgnoreEntry& entry : list)
            if (entry.path == path)
                return;
        sally::find::FindIgnoreEntry entry;
        entry.enabled = true;
        entry.path = path;
        list.push_back(entry);
        if (context_.kept) // saved with the configuration
        {
            context_.kept->ignoreKept = true;
            ++context_.kept->ignoreRevision;
        }
    };
    auto* dialog = new QtFindLogDialog(catalog_, log_, std::move(context), Painter(), this);
    AttachActions(*dialog, L"core.find.messages");
    dialog->Open([dialog](int) { dialog->deleteLater(); });
}

std::vector<sally::find::FindIgnoreEntry>& QtFindWindow::IgnoreList()
{
    auto& list = context_.kept ? context_.kept->ignore : ignore_;
    if (!ignoreLoaded_)
    {
        // the configuration's list, else the defaults (CFindIgnore's constructor: Reset)
        if (!(context_.kept && (context_.kept->ignoreKept || !context_.kept->ignore.empty())))
            list = sally::find::FindIgnoreDefaults();
        ignoreLoaded_ = true;
    }
    return list;
}

void QtFindWindow::EditIgnoreList()
{
    // CM_FIND_IGNORE: Options > Ignore Directory List (CFindIgnoreDialog over the global list; OK takes it)
    if (QtFindIgnoreDialog::Template(catalog_) == nullptr)
        return;
    const std::uint64_t base = context_.kept ? context_.kept->ignoreRevision : 0;
    auto* dialog = new QtFindIgnoreDialog(catalog_, IgnoreList(), context_.separator, Painter(), this);
    AttachActions(*dialog, L"core.find.ignore-list");
    dialog->SetUnchanged([kept = context_.kept, base] { return !kept || kept->ignoreRevision == base; });
    dialog->Open([this, dialog](int result) {
        if (result == 1)
        {
            IgnoreList() = dialog->List();
            if (context_.kept)
            {
                context_.kept->ignoreKept = true;
                ++context_.kept->ignoreRevision;
            }
        }
        dialog->deleteLater();
    });
}
}
