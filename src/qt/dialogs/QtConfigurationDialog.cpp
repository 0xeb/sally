// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtConfigurationDialog.h"
#include "QtConfigurationFont.h"
#include "QtProfileManager.h"
#include "common/PanelDestination.h"
#include "common/PaneViewport.h" // PaneWheelLines
#include "common/ui/TabPreferencesPage.h"
#include "common/configuration/ConfigurationLayout.h"
#include "common/configuration/ColorSearchMetadata.h"
#include "common/configuration/PropertyPageRowPlans.h"
#include "common/ui/TextWrap.h"
#include "common/ui/GdiRaster.h"
#include "../controls/QtScrollBar.h"
#include "../platform/QtDpiImage.h"

#include "QtDialogControls.h"
#include "QtMessageBox.h"
#include "QtDialogTree.h"
#include "../platform/QtThemeParts.h"
#include "../platform/QtPlatformServices.h"
#include "../platform/QtCommandShells.h"
#include "common/ui/DialogPalette.h"
#include "common/ui/TreePropLayout.h"
#include "common/HotPathState.h" // HotPathLiteralExpression
#include "common/UserMenuExpansion.h" // ErrorTextId
#include "common/ConfigValidation.h"
#include "common/ConfigUserMenu.h"
#include "common/configuration/DisabledOverlays.h"
#include "common/configuration/OverlayChoices.h"
#include "../platform/QtIconOverlays.h"
#include "common/PluginMenuModel.h" // RemoveMenuAmpersands
#include "common/ConfigViewer.h"
#if defined(_WIN32)
#include "common/Win32LongPathSetting.h"
#endif
#include "common/ui/DrawTextEllipsis.h"
#include "common/ui/SchemeColorResolve.h"
#include "../viewer/QtViewerWindow.h" // QtViewerColors
#include "../mainwindow/QtMainFrameSpec.h" // QtMenuFontSpec
#include "QtDialogListBox.h"
#include "QtExecuteItems.h"
#include "QtChangeIconDialog.h"
#include "../platform/QtShellIcons.h"
#include "QtLanguageSelectorDialog.h"
#include "QtMasterPasswordDialog.h"
#include "../app/QtSettings.h" // QtPasswordManager
#include "lang/lang.rh"
#include "resource.rh2"
#include "texts.rh2"

#include <QApplication>
#include <QGuiApplication>
#include <QPainter>
#include <QScreen>
#include <QPointer>
#include <QTimer>
#include <QWindow>
#include <QWheelEvent>

#include <algorithm>
#include <array>
#include <cwctype>
#include <initializer_list>
#include <memory>

namespace sally::qt
{
namespace
{
// common/sheets.cpp's _TPD_IDC_*
constexpr std::uint32_t IdTree = 1, IdCaption = 3, IdOk = 5, IdHelp = 9, IdGrip = 10, IdSeparator = 11;
constexpr std::uint32_t IdApply = 6, IdViewport = 4;
constexpr std::uint32_t IdSearchOpen=12, IdSearchEdit=13, IdSearchList=15, IdSearchClear=16, IdSearchClose=17;

std::wstring String(const CLanguageCatalog& catalog, std::uint32_t id)
{
    const std::wstring* text = catalog.FindStringPointer(id);
    return text != nullptr ? *text : std::wstring();
}

using PluginChoices = std::vector<std::pair<int, std::wstring>>;

std::vector<std::wstring> WithPluginChoices(std::vector<std::wstring> items, const PluginChoices& plugins)
{
    for (const auto& plugin : plugins)
        items.push_back(plugin.second);
    return items;
}

std::vector<std::wstring> ArchiverChoices(const CLanguageCatalog& catalog, const PluginChoices& plugins = {})
{
    std::vector<std::wstring> items;
    for (int i = 0; i < archives::ExternalArchiverCount; ++i)
        items.push_back(String(catalog, archives::ExternalArchiverTitleFirst + i));
    return WithPluginChoices(std::move(items), plugins);
}

SalLangControl Template(const char* name, std::uint32_t id, const wchar_t* cls, const std::wstring& text,
                       std::vector<std::string> style, std::vector<std::string> exStyle = {})
{
    SalLangControl c;
    c.Name = name;
    c.Id = id;
    c.Class = cls;
    c.Text = text;
    c.Style = std::move(style);
    c.ExStyle = std::move(exStyle);
    return c;
}

// CConfigurationDlg's pages, in its order (the page numbers its modes and LastFocusedPage count):
// each its template, its title (the template's caption; the alternate viewers' own), its group
struct PageEntry
{
    std::uint32_t dialog;
    int parent;
    std::uint32_t title; // a string of its own, else 0: the template's caption
};
constexpr PageEntry PageEntries[] = {
    {IDD_CFGPAGE_GENERAL, -1, 0},       {IDD_CFGPAGE_PANELS, -1, 0},        {IDD_CFGPAGE_TABS, -1, 0}, {IDD_CFGPAGE_HISTORY, -1, 0},
    {IDD_CFGPAGE_SYSTEM, -1, 0},        {IDD_CFGPAGE_REGIONAL, -1, 0},      {IDD_CFGPAGE_MAINWINDOW, -1, 0},
    {IDD_CFGPAGE_APPEARANCE, -1, 0},    {IDD_CFGPAGE_COLORS, -1, 0},        {IDD_CFGPAGE_KEYBOARD, -1, 0},
    {IDD_CFGPAGE_CONFIRMATIONS, -1, 0}, {IDD_CFGPAGE_CHANGEDRIVE, -1, 0},   {IDD_CFGPAGE_DRIVES, -1, 0},
    {IDD_CFGPAGE_VIEWS, -1, 0},         {IDD_CFGPAGE_USERMENU, -1, 0},      {IDD_CFGPAGE_HOTPATH, -1, 0},
    {IDD_CFGPAGE_SECURITY, -1, 0},      {IDD_CFGPAGE_ICONOVRLS, -1, 0},     {IDD_CFGPAGE_VIEWEDIT, -1, 0},
    {IDD_CFGPAGE_VIEWERS, 18, 0},       {IDD_CFGPAGE_VIEWERS, 18, IDS_ALTVIEWERS},
    {IDD_CFGPAGE_EDITORS, 18, 0},       {IDD_CFGPAGE_VIEWER, 18, 0},        {IDD_CFGPAGE_ARCHIVERS, -1, 0},
    {IDD_CFGPAGE_ASSOCIATIONS, 23, 0},  {IDD_CFGPAGE_ARCHIVERSLOCATIONS, 23, 0},
    {IDD_CFGPAGE_PACKERS, 23, 0},       {IDD_CFGPAGE_UNPACKERS, 23, 0},
};
enum PageIndex { PageGeneral, PagePanels, PageTabs, PageHistory, PageRecycle, PageRegional, PageMainWindow, PageAppearance,
                 PageColors, PageKeyboard, PageConfirmations, PageChangeDrive, PageDrives, PageViews, PageUserMenu, PageHotPaths,
                 PageSecurity, PageIconOverlays, PageViewersAndEditors, PageViewers, PageAltViewers, PageEditors, PageViewer,
                 PageArchivers, PageArchiveAssociations, PageArchiveLocations, PagePackers, PageUnpackers };
static_assert(PageEntries[PageKeyboard].dialog == IDD_CFGPAGE_KEYBOARD && PageEntries[PageUnpackers].dialog == IDD_CFGPAGE_UNPACKERS);
// CCfgPageKeyboard's ShellControls: the default shell, then the Ctrl, Shift and Alt + Num / slots
constexpr std::uint32_t KeyboardShellControls[] = {IDC_SHELL_DEFAULT, IDC_SHELL_CTRL, IDC_SHELL_SHIFT, IDC_SHELL_ALT};

std::wstring PageTitle(const CLanguageCatalog& catalog, const PageEntry& entry)
{
    if (entry.title != 0)
        return String(catalog, entry.title);
    const SalLangDialog* dialog = catalog.FindDialog(entry.dialog);
    return dialog != nullptr ? dialog->Caption : std::wstring();
}

// CTreePropDialog::Execute's template: the dialog's own controls (the tree, the caption, the line,
// the buttons, the grip); their places come from LayoutControls
SalLangDialog HolderTemplate(const CLanguageCatalog& catalog,const QtConfigurationValues& values,int dpi)
{
    SalLangDialog d;
    d.Name = "CTreePropDialog";
    d.Style = {"WS_VISIBLE", "WS_POPUP", "WS_BORDER", "WS_SYSMENU", "WS_CAPTION", "DS_SETFONT",
               "DS_MODALFRAME", "DS_CENTER", "DS_FIXEDSYS", "WS_THICKFRAME"};
    d.Caption = String(catalog, IDS_CONFIGURATION);
    d.HasFont = true;
    d.Font = QtConfigurationFont(values.dialogFont, dpi, catalog.LangId());
    // the dialog manager turns WS_BORDER into WS_EX_CLIENTEDGE (DS_3DLOOK)
    d.Controls.push_back(Template("_TPD_IDC_TREE", IdTree, L"SysTreeView32", L"",
                                 {"WS_CHILD", "WS_VISIBLE", "WS_TABSTOP", "TVS_DISABLEDRAGDROP", "TVS_HASBUTTONS",
                                  "TVS_LINESATROOT", "TVS_SHOWSELALWAYS", "TVS_FULLROWSELECT"},
                                 {"WS_EX_CLIENTEDGE"}));
    d.Controls.push_back(Template("_TPD_IDC_CAPTION", IdCaption, L"Static", L"", {"WS_CHILD", "WS_VISIBLE"}));
    d.Controls.push_back(Template("_TPD_IDC_SEP", IdSeparator, L"Static", L"",
                                 {"WS_GROUP", "WS_CHILD", "WS_VISIBLE", "SS_ETCHEDHORZ"}));
    d.Controls.push_back(Template("_TPD_IDC_APPLY", IdApply, L"Button", String(catalog, IDS_CFG_APPLY),
                                 {"WS_CHILD", "WS_VISIBLE", "WS_DISABLED", "BS_PUSHBUTTON", "WS_TABSTOP"}));
    d.Controls.push_back(Template("IDCANCEL", DialogIdCancel, L"Button", String(catalog, IDS_BUTTON_CANCEL),
                                 {"WS_CHILD", "WS_VISIBLE", "BS_PUSHBUTTON", "WS_TABSTOP"}));
    d.Controls.push_back(Template("_TPD_IDC_OK", IdOk, L"Button", String(catalog, values.canPersist ? IDS_CFG_SAVE : IDS_BUTTON_OK),
                                 {"WS_CHILD", "WS_VISIBLE", "BS_DEFPUSHBUTTON", "WS_TABSTOP"}));
    d.Controls.push_back(Template("_TPD_IDC_HELP", IdHelp, L"Button", String(catalog, IDS_BUTTON_HELP),
                                 {"WS_CHILD", "WS_VISIBLE", "BS_PUSHBUTTON", "WS_TABSTOP"}));
    d.Controls.push_back(Template("_TPD_IDC_GRIP", IdGrip, L"ScrollBar", L"",
                                 {"WS_CHILD", "WS_VISIBLE", "WS_CLIPSIBLINGS", "WS_CLIPCHILDREN", "SBS_SIZEBOX", "0x4"}));
    d.Controls.push_back(Template("PageViewport",IdViewport,L"WinLib Universal Window2",L"",{"WS_CHILD","WS_VISIBLE","WS_CLIPCHILDREN"}));
    d.Controls.push_back(Template("SearchOpen",IdSearchOpen,L"Button",String(catalog,IDS_CFG_SEARCH_OPEN)+L" (Ctrl+F)",{"WS_CHILD","WS_VISIBLE","WS_TABSTOP","BS_PUSHBUTTON"}));
    d.Controls.push_back(Template("SearchClose",IdSearchClose,L"Button",String(catalog,IDS_CFG_SEARCH_CLOSE),{"WS_CHILD","WS_TABSTOP","BS_PUSHBUTTON"}));
    d.Controls.push_back(Template("SearchEdit",IdSearchEdit,L"Edit",L"",{"WS_CHILD","WS_TABSTOP","WS_BORDER","ES_AUTOHSCROLL"}));
    d.Controls.push_back(Template("SearchClear",IdSearchClear,L"Button",L"\u00d7",{"WS_CHILD","WS_TABSTOP","BS_PUSHBUTTON"}));
    d.Controls.push_back(Template("SearchList",IdSearchList,L"ListBox",L"",{"WS_CHILD","WS_TABSTOP","WS_VSCROLL","LBS_NOTIFY","LBS_NOINTEGRALHEIGHT"},{"WS_EX_CLIENTEDGE"}));
    return d;
}

// the tallest and widest page (Execute's maxPageRect), in dialog units
SalLangRect LargestPage(const CLanguageCatalog& catalog)
{
    SalLangRect largest;
    for (const PageEntry& entry : PageEntries)
        if (const SalLangDialog* dialog = catalog.FindDialog(entry.dialog))
        {
            largest.Cx = std::max(largest.Cx, dialog->Rect.Cx);
            largest.Cy = std::max(largest.Cy, dialog->Rect.Cy);
        }
    return largest;
}

DialogControlLayout* Item(DialogLayout& layout, std::uint32_t id)
{
    for (DialogControlLayout& item : layout.controls)
        if (item.control != nullptr && item.control->Id == id)
            return &item;
    return nullptr;
}

QRect ToQRect(const DialogPixelRect& r)
{
    return QRect(r.x, r.y, r.cx, r.cy);
}

// CTPHCaptionWindow: the shaded bar with the page's name (a hundred steps from 50 below the face to
// the face, DEFAULT_GUI_FONT a fifth larger; Sally's dark palette: the dialog's face, flat)
class CaptionBar final : public QtDialogControl
{
public:
    using QtDialogControl::QtDialogControl;
    // SetText: the window's own text stays empty (CTPHCaptionWindow keeps the page's name itself)
    void SetTitle(const std::wstring& title) { title_ = title; }
    void Paint(QImage& client, bool) const override
    {
        const QtControlColors& c = host_.Painter().Colors();
        const QRect r = rect_;
        QPainter painter(&client);
        if (c.dark)
            painter.fillRect(r, QColor(c.face.R, c.face.G, c.face.B));
        else
        {
            const int steps = 100;
            const double stepW = static_cast<double>(r.width() + 1) / steps;
            int left = 0, right = static_cast<int>(left + stepW + 1);
            const SalRgb base = c.systemFace;
            for (int i = 0; i <= steps; i++)
            {
                auto channel = [i](int v) { return std::max(v - steps / 2 + i / 2 + 1, 0); };
                painter.fillRect(QRect(r.left() + left, r.top(), std::min(right, r.width()) - left, r.height()),
                                 QColor(channel(base.R), channel(base.G), channel(base.B)));
                left = static_cast<int>(i * stepW);
                right = static_cast<int>(left + stepW + 1);
            }
        }
        painter.end();
        const std::wstring& title = title_;
        if (title.empty())
            return;
        QtMenuFontSpec font;
        font.face = L"Tahoma"; // DEFAULT_GUI_FONT under the oracle (MS Shell Dlg), its height times 1.2
        font.pixelSize = 13;
        const QtGdiText text(font);
        const SalRgb ink = c.dark ? c.text : c.systemText;
        // DrawText into the rectangle 8 pixels in (clipped to it), DT_VCENTER
        const QRect inside = r.adjusted(8, 0, 0, 0);
        const int y = (r.height() - text.Metrics().height) / 2;
        QImage cell = CopyLogicalRect(client, inside);
        text.DrawPlain(cell, 0, y, title, QColor(ink.R, ink.G, ink.B));
        QPainter(&client).drawImage(inside.topLeft(), cell);
    }

private:
    std::wstring title_;
};

// the child dialog of the page (#32770, DS_CONTROL): its controls follow it, it draws nothing of
// its own over the dialog's face
class PageFrame final : public QtDialogControl
{
public:
    using QtDialogControl::QtDialogControl;
    void Paint(QImage&, bool) const override {}
    bool HitTest(const QPoint&) const override { return false; }
};

// The Change Drive page's letter rows (IDL_CHD_DRIVES, IDL_CHD_SEPARATORS): a list box of the 26 letters without
// data (LBS_NODATA, LBS_MULTICOLUMN, LBS_MULTIPLESEL, LBS_OWNERDRAWFIXED, WS_BORDER) whose owner draws each
// letter's cell (CCfgPageChangeDrive's WM_DRAWITEM), with CDriveListBox's subclass (a click beside the cells does
// nothing; a double click is a click). Wine's list box: each cell a column (LB_SETCOLUMNWIDTH: the widest "x:"
// plus 2), as tall as LB_SETITEMHEIGHT made it (the window less 4); a click toggles the cell under it and puts the
// caret there, Space toggles the caret's, the arrows, Home and End move the caret only; a typed letter does nothing
// (no LBS_WANTKEYBOARDINPUT: question/dlg-sally-cfgpage-changedrive/1).
class DriveLetterList final : public QtDialogControl
{
public:
    using QtDialogControl::QtDialogControl;
    std::uint32_t Mask() const { return mask_; }
    void SetMask(std::uint32_t mask) // SetDrivesToListbox: LB_SETSEL each, the caret back to the first
    {
        mask_ = mask & ConfigDrivesMask;
        caret_ = 0;
        host_.Repaint();
    }
    void SetCellWidth(int width) { cellWidth_ = std::max(1, width); }

    // inside the frame: WS_BORDER in a DS_3DLOOK dialog is WS_EX_CLIENTEDGE (the style's ListBox frame)
    QRect Client() const { return rect_.adjusted(2, 2, -2, -2); }
    QRect Cell(int index) const
    {
        const QRect c = Client();
        return QRect(c.left() + index * cellWidth_, c.top(), cellWidth_, std::max(0, rect_.height() - 4));
    }
    void Paint(QImage& client, bool focused) const override
    {
        const QtControlColors& c = host_.Painter().Colors();
        QPainter painter(&client);
        auto fill = [&painter](const QRect& r, SalRgb rgb) { painter.fillRect(r, QColor(rgb.R, rgb.G, rgb.B)); };
        // the frame (the ListBox class's background over the window), the client in the list's brush
        // (WM_CTLCOLORLISTBOX: the input colour in Sally's dark mode)
        painter.end();
        host_.Painter().ListViewFrame(client, rect_);
        painter.begin(&client);
        const SalRgb back = c.dark ? DarkInputBackground : c.window;
        const QRect inner = Client();
        fill(inner, back);
        painter.setClipRect(inner);
        const QtGdiText& text = host_.Text();
        const int h = text.Metrics().height;
        for (int i = 0; i < ConfigDrivesCount; i++)
        {
            const QRect r = Cell(i);
            if (r.left() > inner.right())
                break;
            const bool selected = (mask_ & (1u << i)) != 0;
            SalRgb ink;
            fill(r, back);
            if (c.dark)
            {
                if (selected)
                    fill(r.adjusted(1, 1, -1, -1), focused ? DialogDarkHighlight : DialogDarkInactiveSelection);
                ink = selected ? (focused ? SalRgb{255, 255, 255} : DarkInputText) : DialogDarkDisabledText;
            }
            else
            {
                if (selected)
                    fill(r.adjusted(1, 1, -1, -1), focused ? c.highlight : c.systemFace);
                ink = selected ? (focused ? c.highlightText : c.windowText) : c.grayText;
            }
            // DrawText(" :", DT_CENTER | DT_VCENTER | DT_SINGLELINE) clipped to the cell
            const std::wstring letter{static_cast<wchar_t>(L'a' + i), L':'};
            const int w = text.PlainWidth(letter);
            QImage cell = CopyLogicalRect(client, r.intersected(inner));
            painter.end();
            text.DrawPlain(cell, (r.width() - w) / 2, r.height() / 2 - h / 2, letter, QColor(ink.R, ink.G, ink.B));
            painter.begin(&client);
            painter.drawImage(r.intersected(inner).topLeft(), cell);
            painter.setClipRect(inner);
        }
        painter.end();
        if (focused && caret_ >= 0) // ODS_FOCUS: DrawFocusRect over the caret's cell
            host_.Painter().FocusRect(client, Cell(caret_).intersected(inner), inner.topLeft());
    }
    void KeyWishes(DialogKeyControl& key) const override
    {
        key.wantsArrows = true; // WM_GETDLGCODE: DLGC_WANTARROWS | DLGC_WANTCHARS
        key.wantsChars = true;
    }
    bool KeyPress(int key, Qt::KeyboardModifiers, const std::wstring&) override
    {
        // LISTBOX_HandleKeyDown in a multicolumn list of one row per column: the caret moves, Space toggles
        int caret = caret_;
        switch (key)
        {
        case Qt::Key_Left:
        case Qt::Key_Up: caret = std::max(0, caret_ - 1); break;
        case Qt::Key_Right:
        case Qt::Key_Down: caret = std::min(ConfigDrivesCount - 1, caret_ + 1); break;
        case Qt::Key_Home: caret = 0; break;
        case Qt::Key_End: caret = ConfigDrivesCount - 1; break;
        case Qt::Key_Space: Toggle(caret_); return true;
        default: return false;
        }
        caret_ = caret;
        host_.Repaint();
        return true;
    }
    void MousePress(const QPoint& p, Qt::MouseButton button) override
    {
        // CDriveListBox: the focus taken, a click outside every cell ignored
        if (!Enabled() || button != Qt::LeftButton)
            return;
        host_.SetFocusToId(id_);
        for (int i = 0; i < ConfigDrivesCount; i++)
            if (Cell(i).intersected(Client()).contains(p))
            {
                caret_ = i;
                Toggle(i);
                return;
            }
    }
    void FocusChanged(bool) override { host_.Repaint(); } // LBN_SETFOCUS / KILLFOCUS: InvalidateRect
    SalAccessibleNode Accessible(bool focused) const override
    {
        SalAccessibleNode node = QtDialogControl::Accessible(focused);
        node.role = SalAccessibleRole::List;
        node.state.focusable = true;
        return node;
    }
    int AccessibleItemCount() const override { return ConfigDrivesCount; }
    SalAccessibleNode AccessibleItem(int index) const override
    {
        SalAccessibleNode node;
        node.role = SalAccessibleRole::ListItem;
        if (index < 0 || index >= ConfigDrivesCount)
            return node;
        node.name = std::wstring{static_cast<wchar_t>(L'a' + index), L':'};
        node.state.selected = (mask_ & (1u << index)) != 0;
        node.state.focused = index == caret_;
        const QRect r = Cell(index).intersected(Client());
        node.rect = {r.left(), r.top(), r.left() + r.width(), r.top() + r.height()};
        return node;
    }

private:
    void Toggle(int index)
    {
        mask_ ^= 1u << index;
        host_.Repaint();
    }
    std::uint32_t mask_ = 0;
    int caret_ = 0;
    int cellWidth_ = 16;
};

// the size grip (a scroll bar with SBS_SIZEBOX | SBS_SIZEBOXBOTTOMRIGHTALIGN): the style's size box;
// a press starts the window's sizing at its bottom (CTreePropHolderDlg's WM_NCHITTEST: vertical only)
class SizeGrip final : public QtDialogControl
{
public:
    using QtDialogControl::QtDialogControl;
    void Paint(QImage& client, bool) const override
    {
        // WS_CLIPSIBLINGS: the siblings above it (the Help button) keep their pixels
        QImage cell = CopyLogicalRect(client, rect_);
        host_.Painter().SizeGrip(cell, LogicalImageRect(cell));
        QRegion shown(rect_);
        for (size_t i = 0; i < host_.ControlCount(); i++)
        {
            const QtDialogControl* other = host_.ControlAtIndex(i);
            if (other != this && other->Visible())
                shown -= other->Rect();
        }
        QPainter painter(&client);
        painter.setClipRegion(shown);
        painter.drawImage(rect_.topLeft(), cell);
    }
    void MousePress(const QPoint&, Qt::MouseButton button) override
    {
        if (button == Qt::LeftButton && host_.windowHandle() != nullptr)
            host_.windowHandle()->startSystemResize(Qt::BottomEdge | Qt::RightEdge);
    }
};
}

QtConfigurationDialog::QtConfigurationDialog(const CLanguageCatalog& catalog, const QtConfigurationValues& values,
                                             int mode, const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(HolderTemplate(catalog,values,owner?qRound(96*owner->devicePixelRatioF()):96), painter, owner,
                   [&catalog, &values, owner](DialogLayout& layout, const QtGdiText& font, const DialogBaseUnits& base) {
                       // WM_INITDIALOG: the tree as wide as its widest title (every group expanded), the
                       // window as wide as the tree and the widest page, as tall as the user left it
                       const TreePropMetrics m = TreePropMetricsFor(base);
                       // the text rectangles' widths (TreeView_GetItemRect with the text only)
                       int widest = 0;
                       for (const PageEntry& entry : PageEntries)
                           widest = std::max(widest, font.PlainWidth(PageTitle(catalog, entry)) + 4);
                       const int treeWidth = TreePropTreeWidth(widest, m, 17); // SM_CXVSCROLL
                       const DialogPixelRect page = DialogUnitsToPixels(LargestPage(catalog), base);
                       QScreen* screen = owner != nullptr && owner->window() != nullptr ? owner->window()->screen()
                                                                                         : QGuiApplication::primaryScreen();
                       const int work = screen != nullptr ? screen->availableGeometry().height() : 768;
                       int frameLeft = 0, frameTop = 0, frameRight = 0, frameBottom = 0;
                       std::uint32_t style = 0, exStyle = 0;
                       SalWindowStyleValue(std::vector<std::string>{"WS_POPUP", "WS_BORDER", "WS_SYSMENU", "WS_CAPTION",
                                                                    "WS_THICKFRAME", "DS_MODALFRAME"},
                                           style);
                       const int frame = QtDialogFrameMargins(style, exStyle, frameLeft, frameTop, frameRight, frameBottom)
                                             ? frameTop + frameBottom
                                             : 0;
                       const int legacyPage=DialogUnitsToPixels({0,0,0,275},base).cy;
                       const TreePropSize size = TreePropSizeFor(m, treeWidth, page.cx, legacyPage, 0, frame, work);
                       const int availableWidth=screen?screen->availableGeometry().width():size.clientWidth+frameLeft+frameRight;
                       layout.clientWidth=std::max(1,std::min(size.clientWidth,availableWidth-frameLeft-frameRight));
                       layout.clientHeight=std::max(1,configuration::FitOpeningHeight(values.height,size.clientHeight+frame,
                           size.minClientHeight+frame,work)-frame);
                       const TreePropLayout l = TreePropLayoutFor(m, treeWidth, size.clientWidth, size.clientHeight, 17, 17);
                       const std::pair<std::uint32_t, DialogPixelRect> places[] = {
                           {IdTree, l.tree}, {IdCaption, l.caption}, {IdSeparator, l.separator}, {IdOk, l.ok},
                           {DialogIdCancel, l.cancel}, {IdHelp, l.help}, {IdGrip, l.grip}};
                       for (const auto& [id, rect] : places)
                           if (DialogControlLayout* item = Item(layout, id))
                               item->rect = rect;
                   }),
      catalog_(catalog),
      values_(values),
      general_(values.general),
      panels_(values.panels),
      history_(values.history),
      recycle_(values.recycle),
      mainWindow_(values.mainWindow), appearance_(values.appearance), colors_(values.colors),
      hotPaths_(values.hotPaths),
      confirmations_(values.confirmations),
      changeDrive_(values.changeDrive),
      drives_(values.drives),
      language_(values.language),
      userMenu_(values.userMenu),
      viewer_(values.viewer),
      associations_(values.associations),
      views_(values.views),
      viewSelected_(ViewTemplates::InRange(values.viewSelected) ? values.viewSelected : 2)
{
    setObjectName(QStringLiteral("configuration"));
    if (!values_.dialogFont.custom)
    {
        const int dpi = qRound(96 * devicePixelRatioF());
        const auto initial = QtSystemDialogFont(catalog_.LangId(), dpi);
        auto& candidate = values_.dialogFont.font;
        candidate.face = initial.Face;
        candidate.height = -DialogMulDiv(initial.Size, dpi, 72);
        candidate.weight = initial.Weight;
        candidate.italic = initial.Italic;
        candidate.charSet = initial.Charset;
    }
    displayedFont_=values_.dialogFont;
    pageVertical_=new QtScrollBar(true,this,true);
    pageHorizontal_=new QtScrollBar(false,this,true);
    pageVertical_->setObjectName("configPageVertical");pageHorizontal_->setObjectName("configPageHorizontal");
    pageVertical_->hide();pageHorizontal_->hide();
    pageVertical_->SetScrolled([this](PaneScroll code,int pos){
        pageOffset_.setY(PaneHScrollOffset(pageOffset_.y(),pageContent_.height(),pageViewport_.height(),Text().Metrics().height,code,pos));
        LayoutPageViewport();
    });
    pageHorizontal_->SetScrolled([this](PaneScroll code,int pos){
        pageOffset_.setX(PaneHScrollOffset(pageOffset_.x(),pageContent_.width(),pageViewport_.width(),Text().Metrics().height,code,pos));
        LayoutPageViewport();
    });
    // the adjustment ran before the members were made: the tree's width is the laid-out tree's
    if (const QtDialogControl* laidTree = Control(IdTree))
        treeWidth_ = laidTree->Rect().width();
    ReplaceControl<CaptionBar>(IdCaption);
    ReplaceControl<SizeGrip>(IdGrip);
    ReplaceControl<PageFrame>(IdViewport);
    Control(IdSearchClear)->SetDirectAncestor(IdSearchEdit);
    static_cast<QtDialogPushButton*>(Control(IdSearchClear))->SetSallyButton(0);
    tree_ = ReplaceControl<QtDialogTree>(IdTree);
    navigationScroll_ = new QtScrollBar(true, this, true);
    navigationScroll_->setObjectName("configNavigationVertical");
    navigationScroll_->hide();
    navigationScroll_->SetScrolled([this](PaneScroll code, int pos)
                                   {
        tree_->SetFirstVisibleRow(PaneHScrollOffset(tree_->FirstVisibleRow(), tree_->AccessibleItemCount(), tree_->RowsPerPage(), 1, code, pos));
        UpdateNavigationScroll(); });
    searchList_ = ReplaceControl<QtDialogListBox>(IdSearchList);
    searchList_->SetTextRows([this](int i)
                             { return matches_.empty() ? String(catalog_, IDS_CFG_SEARCH_EMPTY) : matches_.at(i).Label; });
    searchList_->SetSelChange([this](int i)
                              {if(!updatingSearch_) GoToResult(i,false); });
    searchList_->SetDoubleClick([this]
                                { GoToResult(searchList_->Selected(), true); });
    for (auto id : {IdSearchOpen, IdSearchClose})
        Control(id)->SetSkin([this, id](QImage& image, bool focused)
                             {
            const auto r=Control(id)->Rect();
            if(r.isEmpty()) return;
            const auto& c=Painter().Colors();
            const auto color=[](SalRgb v){return QColor(v.R,v.G,v.B);};
            const int h=r.height(), size=std::max(4,h*3/5), x=(h-size)/2, y=(h-size)/2;
            auto cell=MakePaintImage(r.size(),image.devicePixelRatio());
            cell.fill(color(c.face));
            const auto ink=color(c.dark?c.text:c.windowText);
            QPainter p(&cell);p.setPen(ink);
            if(id==IdSearchClose)
            {
                const auto plot = [&](int px, int py) { p.fillRect(px, py, 1, 1, ink); };
                GdiLinePixels({x + size / 2, y}, {x, h / 2}, plot);
                GdiLinePixels({x, h / 2}, {x + size / 2, y + size}, plot);
                GdiLinePixels({x, h / 2}, {x + size, h / 2}, plot);
            }
            else
            {
                // Ellipse uses a half-open GDI rectangle, as does the diagonal LineTo.
                const int d=size*2/3;
                for(int yy=0;yy<d;++yy) for(int xx=0;xx<d;++xx)
                {
                    const int dx=2*xx+1-d,dy=2*yy+1-d,r2=dx*dx+dy*dy;
                    if(r2<=d*d && r2>(d-2)*(d-2)) p.fillRect(x+xx,y+yy,1,1,ink);
                }
                for(int i=size/2;i<size;++i) p.fillRect(x+i,y+i,1,1,ink);
                p.end();
                const int keyX=r.width()-std::max(2,h/8)-Text().PlainWidth(L"Ctrl+F");
                const int ty=(h-Text().Metrics().height)/2;
                const QRect labelRect(h, 0, std::max(0, keyX - h - h / 3), h);
                if (!labelRect.isEmpty())
                {
                    // DrawText clips even a glyph's subpixel overhang to the label rectangle.
                    const auto label = DrawTextEndEllipsis(String(catalog_, IDS_CFG_SEARCH_OPEN), labelRect.width(),
                        [this](const std::wstring& text) { return Text().PlainWidth(text); });
                    QImage labelCell = CopyLogicalRect(cell, labelRect);
                    Text().DrawPlain(labelCell, 0, ty, label, ink);
                    QPainter(&cell).drawImage(labelRect.topLeft(), labelCell);
                }
                Text().DrawPlain(cell,keyX,ty,L"Ctrl+F",color(c.grayText));
            }
            if(p.isActive()) p.end();
            QPainter(&image).drawImage(r.topLeft(),cell);
            if(focused) Painter().FocusRect(image,r.adjusted(1,1,-1,-1),r.topLeft()); });
    tree_->SetIndent(TreePropMetricsFor(BaseUnits()).indent); // TreeView_SetIndent, themed
    if (Painter().Colors().dark)
    {
        // DarkMode_ApplyListTreeThemeRecursive: the input colours, the style's TreeView class
        tree_->SetThemed(false);
        tree_->SetColors(Painter().Colors().window, Painter().Colors().windowText);
    }
    for (const PageEntry& entry : PageEntries)
    {
        Page page;
        page.dialog = catalog_.FindDialog(entry.dialog);
        page.title = PageTitle(catalog_, entry);
        if(page.dialog)
        {
            configuration::DialogTemplate source;
            source.Title=page.title;
            for(const auto& item:page.dialog->Controls)
            {
                configuration::DialogControl control;
                control.Id=item.Id;control.ClassName=item.Class;control.Text=item.Text;
                SalWindowStyleValue(item.Style,control.Style);
                source.Controls.push_back(std::move(control));
            }
            const auto idx=static_cast<int>(pages_.size());
            searchIndex_.AddPage(idx,source);
            const auto choices=[this,idx](unsigned control,std::initializer_list<unsigned> ids){
                for(auto res:ids) searchIndex_.AddOptionValue(idx,control,String(catalog_,res));
            };
            if(entry.dialog==IDD_CFGPAGE_TABS)
                for(auto res:tabs::DestinationLabels) searchIndex_.AddOptionValue(idx,IDC_DESTINATION_POLICY,String(catalog_,res));
            else if(entry.dialog==IDD_CFGPAGE_GENERAL)
            {
                searchIndex_.AddKeywords(idx,IDC_LONGPATH_ENABLE,L"long paths Windows 260 LongPathsEnabled");
                choices(IDC_UPDATECHECK,{IDS_UPDATECHECK_NEVER,IDS_UPDATECHECK_DAY,IDS_UPDATECHECK_WEEK,IDS_UPDATECHECK_MONTH,
                                         IDS_UPDATECHECK_3MONTHS,IDS_UPDATECHECK_6MONTHS,IDS_UPDATECHECK_STARTUP});
            }
            else if (entry.dialog == IDD_CFGPAGE_MAINWINDOW)
                choices(IDC_TITLEBAR_MODE, {IDS_TITLEBAR_DIRECTORY, IDS_TITLEBAR_COMPOSITE, IDS_TITLEBAR_FULLPATH});
            else if (entry.dialog == IDD_CFGPAGE_PANELS)
            {
                choices(IDC_NAMEMANGLE, {IDS_NAMEMANGLE_ONTHEDISK, IDS_NAMEMANGLE_EXPLORER, IDS_NAMEMANGLE_VC,
                                         IDS_NAMEMANGLE_PARTMIXEDCASE, IDS_NAMEMANGLE_LOWERCASE, IDS_NAMEMANGLE_UPPERCASE});
                choices(IDC_SIZEFORMAT, {IDS_SIZEMODE_BYTES, IDS_SIZEMODE_KB, IDS_SIZEMODE_MIXED});
            }
            else if (entry.dialog == IDD_CFGPAGE_APPEARANCE)
            {
                choices(IDC_THEME_MODE, {IDS_THEME_MODE_LIGHT, IDS_THEME_MODE_DARK, IDS_THEME_MODE_SYSTEM});
                for (auto id : {IDB_PANELFONT, IDB_CONFIGURATIONFONT})
                    choices(id, {IDS_FONTDESCRIPTION_DEF, IDS_FONTDESCRIPTION_CST});
            }
            else if (entry.dialog == IDD_CFGPAGE_VIEWS)
                choices(IDC_VIEW_LIST, {IDS_BRIEF_VIEW_NAME, IDS_DETAILED_VIEW_NAME, IDS_ICONS_VIEW_NAME, IDS_THUMBNAILS_VIEW_NAME, IDS_TILES_VIEW_NAME});
            else if (entry.dialog == IDD_CFGPAGE_VIEWERS)
                choices(IDC_VIEW_TYPE, {IDS_VIEWER_EXTERNAL, IDS_VIEWER_INTERNAL});
            else if (entry.dialog == IDD_CFGPAGE_COLORS)
                configuration::IndexColorChoices(searchIndex_, idx, IDC_C_SCHEME, IDC_C_ITEM,
                                                 [this](int label)
                                                 { return String(catalog_, label); });
            else if (entry.dialog == IDD_CFGPAGE_PACKERS || entry.dialog == IDD_CFGPAGE_UNPACKERS)
            {
                const bool pack = entry.dialog == IDD_CFGPAGE_PACKERS;
                for (const auto& label : WithPluginChoices({String(catalog_, IDS_PUT_EXTERNAL)}, pack ? values_.customPackPlugins : values_.customUnpackPlugins))
                    searchIndex_.AddOptionValue(idx, pack ? IDC_P1_TYPE : IDC_P2_TYPE, label);
            }
            else if (entry.dialog == IDD_CFGPAGE_ASSOCIATIONS)
            {
                choices(IDC_P4_EDIT, {IDS_PUT_NONE});
                for (const auto& label : ArchiverChoices(catalog_, values_.panelViewPlugins))
                    searchIndex_.AddOptionValue(idx, IDC_P4_VIEW, label);
                for (const auto& label : ArchiverChoices(catalog_, values_.panelEditPlugins))
                    searchIndex_.AddOptionValue(idx, IDC_P4_EDIT, label);
            }
            else if (entry.dialog == IDD_CFGPAGE_ARCHIVERSLOCATIONS)
                for (const auto& label : ArchiverChoices(catalog_))
                    searchIndex_.AddOptionValue(idx, IDC_P3_LIST, label);
            else if(entry.dialog==IDD_CFGPAGE_KEYBOARD)
            {
                for (const auto& shell : QtPlatformCommandShells().Choices([this](int id) { return String(catalog_, static_cast<std::uint32_t>(id)); }))
                    for (auto id : KeyboardShellControls) // Windows Terminal's profiles by their names
                        searchIndex_.AddOptionValue(idx, id, shell.label);
                for(auto id:{IDC_SHELL_DEFAULT,IDC_SHELL_CTRL,IDC_SHELL_SHIFT,IDC_SHELL_ALT})
#ifdef Q_OS_WIN
                    choices(id,{IDS_SHELL_COMSPEC,IDS_SHELL_WT_DEFAULT,IDS_SHELL_NOT_ASSIGNED});
#else
                    choices(id, {IDS_SHELL_SYSTEM_TERMINAL, IDS_SHELL_NOT_ASSIGNED});
#endif
            }
            else if(entry.dialog==IDD_CFGPAGE_SECURITY)
                searchIndex_.AddKeywords(idx,IDC_SEC_ENABLE_MASTERPWD,String(catalog_,IDS_CFGSEC_MASTERPWD_INFO));
        }
        page.parent = entry.parent;
        page.built = entry.dialog == IDD_CFGPAGE_PANELS || entry.dialog == IDD_CFGPAGE_GENERAL || entry.dialog == IDD_CFGPAGE_TABS ||
                     entry.dialog == IDD_CFGPAGE_HISTORY || entry.dialog == IDD_CFGPAGE_SYSTEM ||
                     entry.dialog == IDD_CFGPAGE_MAINWINDOW || entry.dialog == IDD_CFGPAGE_HOTPATH ||
                     entry.dialog == IDD_CFGPAGE_CONFIRMATIONS || entry.dialog == IDD_CFGPAGE_VIEWS ||
                     entry.dialog == IDD_CFGPAGE_CHANGEDRIVE || entry.dialog == IDD_CFGPAGE_USERMENU ||
                     entry.dialog == IDD_CFGPAGE_VIEWER || entry.dialog == IDD_CFGPAGE_VIEWERS ||
                     entry.dialog == IDD_CFGPAGE_EDITORS || entry.dialog == IDD_CFGPAGE_DRIVES ||
                     entry.dialog == IDD_CFGPAGE_KEYBOARD || entry.dialog == IDD_CFGPAGE_REGIONAL ||
                     entry.dialog == IDD_CFGPAGE_ARCHIVERSLOCATIONS;
        // BuildAndMeasureTree: the groups expanded as the configuration left them
        const bool expanded = (pages_.size() == static_cast<size_t>(PageViewersAndEditors) && values_.viewersExpanded) ||
                              (pages_.size() == static_cast<size_t>(PageArchivers) && values_.packersExpanded);
        const int parentItem = page.parent >= 0 ? pages_[static_cast<size_t>(page.parent)].treeItem : -1;
        page.treeItem = tree_->InsertItem(page.title, parentItem, expanded);
        pages_.push_back(page);
    }
    tree_->SetOnSelecting([this](int) { return ValidatePage(); }); // PSN_KILLACTIVE
    tree_->SetOnSelected([this](int item) {
        UpdateNavigationScroll();
        for (size_t i = 0; i < pages_.size(); i++)
            if (pages_[i].treeItem == item && static_cast<int>(i) != current_)
            {
                LeavePage();
                ShowPage(static_cast<int>(i));
                return;
            }
    });
    tree_->SetOnExpanded([this](int item, bool expanded) {
        // TVN_ITEMEXPANDED: the group's state kept (*page->Expanded), on OK and Cancel alike
        if (item == pages_[PageViewersAndEditors].treeItem)
            values_.viewersExpanded = expanded;
        if (item == pages_[PageArchivers].treeItem)
            values_.packersExpanded = expanded;
        tree_->RevealSelection();
        UpdateNavigationScroll();
    });
    // CCfgPageHotPath(editMode, editIndex): mode 1 with a slot, its assignment shown (Config->SetW), its
    // name edited once the page shows; without one the first slot
    if (mode == 1 && values.hotPathEdit >= 0 && values.hotPathEdit < HotPathsCount)
    {
        hotPathEditMode_ = true;
        hotPathSelected_ = values.hotPathEdit;
        ConfigHotPathSlot& slot = hotPaths_.items[static_cast<size_t>(values.hotPathEdit)];
        slot.name = values.hotPathAssigned.name;
        slot.path = values.hotPathAssigned.path;
    }
    // CCfgPageKeyboard::Transfer (ttDataToWindow): the page's own copy of the shells
    shellDraft_[0] = values.shellDefault;
    std::copy(values.shellShortcuts.begin(), values.shellShortcuts.end(), shellDraft_.begin() + 1);
    int start = Mode(mode);
    if (start < 0 || start >= PageCount())
        start = 0;
    ShowPage(start);
    tree_->Select(pages_[static_cast<size_t>(start)].treeItem);
    LayoutParts();
    auto* timer=new QTimer(this);
    connect(timer,&QTimer::timeout,this,[this]{if(isVisible()) {RefreshApplyState();PollLongPaths();}});
    timer->start(200);
    // the height left to the user, never below the tallest page (WM_GETMINMAXINFO: MinWindowSize)
    const auto m=TreePropMetricsFor(BaseUnits());
    const auto largest=DialogUnitsToPixels(LargestPage(catalog_),BaseUnits());
    const auto preferred=TreePropSizeFor(m,treeWidth_,largest.cx,DialogUnitsToPixels({0,0,0,275},BaseUnits()).cy,0,0,1<<20);
    MakeResizable();
    setWindowFlag(Qt::MSWindowsFixedSizeDialogHint,false);
    setMinimumSize(std::min(width(),preferred.clientWidth),std::min(height(),preferred.minClientHeight));
}

QtConfigurationDialog::~QtConfigurationDialog() = default;

int QtConfigurationDialog::Mode(int mode) const
{
    // CConfigurationDlg: 0 the last page, 1 Hot Paths, 2 User Menu, 3 Internal Viewer, 4 Views, 5 Panels,
    // 6 Drives, 7 Keyboard (Commands > Default Shell...)
    switch (mode)
    {
    case 1: return PageHotPaths;
    case 2: return PageUserMenu;
    case 3: return PageViewer;
    case 4: return PageViews;
    case 5: return PagePanels;
    case 6: return PageDrives;
    case 7:
        return PageKeyboard;
    default: return values_.lastPage;
    }
}

void QtConfigurationDialog::SelectPage(int index)
{
    if (index >= 0 && index < PageCount())
        tree_->Select(pages_[static_cast<size_t>(index)].treeItem);
}

void QtConfigurationDialog::LayoutParts()
{
    // LayoutControls for the client's height now
    const TreePropMetrics m = TreePropMetricsFor(BaseUnits());
    const unsigned buttons[]={IdApply,DialogIdCancel,IdOk,IdHelp};
    const auto fit=configuration::FitPropertyLayout(width(),treeWidth_,4,m.buttonWidth,m.buttonHeight,m.buttonGap,
        m.marginX,m.marginY,ScrollWidth(),Text().Metrics().height);
    const int sep=height()-fit.FooterHeight-1;
    const TreePropLayout l=TreePropLayoutFor(m,fit.NavigationWidth,width(),height(),ScrollWidth(),ScrollWidth());
    LayoutSearch({m.marginX,m.marginY,fit.NavigationWidth,std::max(0,sep-2*m.marginY)});
    SetControlRect(IdCaption,ToQRect(l.caption));
    SetControlRect(IdSeparator,QRect(m.marginX,sep,width()-2*m.marginX,1));
    for(int i=0;i<4;++i)
    {
        const int row=i/fit.ButtonColumns, col=i%fit.ButtonColumns, n=std::min(fit.ButtonColumns,4-row*fit.ButtonColumns);
        const int left=width()-m.marginX-ScrollWidth()/2-n*fit.ButtonWidth-(n-1)*m.buttonGap;
        SetControlRect(buttons[i],QRect(left+col*(fit.ButtonWidth+m.buttonGap),sep+1+m.marginY+row*(fit.ButtonHeight+m.buttonGap),fit.ButtonWidth,fit.ButtonHeight));
    }
    SetControlRect(IdGrip, ToQRect(l.grip));
    LayoutPageViewport();
}

QRect QtConfigurationDialog::PageArea() const
{
    const auto m=TreePropMetricsFor(BaseUnits());
    const auto fit=configuration::FitPropertyLayout(width(),treeWidth_,4,m.buttonWidth,m.buttonHeight,m.buttonGap,
        m.marginX,m.marginY,ScrollWidth(),Text().Metrics().height);
    const int x=2*m.marginX+fit.NavigationWidth,y=2*m.marginY+m.captionHeight;
    return {x,y,std::max(1,width()-m.marginX-x),std::max(1,height()-fit.FooterHeight-1-m.marginY-y)};
}

void QtConfigurationDialog::LayoutPageViewport()
{
    if(current_<0 || originalBounds_.empty() || originalBounds_.size()!=shown_.count) return;
    const auto& page=pages_[current_];
    const auto id=PageEntries[current_].dialog;
    const QRect area=PageArea();
    SetControlRect(IdViewport,area);
    const auto natural=DialogUnitsToPixels(page.dialog->Rect,BaseUnits());
    const auto units=DialogUnitsToPixels({0,0,200,14},BaseUnits());
    const int button=units.cy,gap=std::max(2,button/3);
    const bool planned=configuration::HasPageRows(id);
    // CConfigurationDlg::MinimumPageContentWidth: the General page no narrower than its longest check box says
    int readable=natural.cx;
    if(id==IDD_CFGPAGE_GENERAL)
    {
        const int margin=DialogUnitsToPixels({0,0,4,0},BaseUnits()).cx;
        for(size_t n=0;n<shown_.count;++n)
            if(auto* check=dynamic_cast<QtDialogCheck*>(ControlAtIndex(shown_.first+n)))
                readable=std::max(readable,originalBounds_[n].x()+button+8+Text().TextWidth(sally::plugins::RemoveMenuAmpersands(check->Text()))+margin);
    }
    auto measure=[this,button,gap](int id,int width){
        auto* c=Control(id); if(!c) return button;
        const bool check=dynamic_cast<QtDialogPushButton*>(c) || dynamic_cast<QtDialogCheck*>(c);
        const int room=std::max(1,width-(check?button:0));
        auto lines=[this,room](const std::wstring& text){return static_cast<int>(WrapTextLines(text,room,
            [this](const std::wstring& s){return Text().TextWidth(s);}).size())*Text().Metrics().height;};
        int h=lines(c->Text());
        if(id==IDC_DESTINATION_NOTE) for(auto label:tabs::DestinationNotes) h=std::max(h,lines(String(catalog_,label)));
        if(id==IDC_SHELL_STATUS) for(auto label:{IDS_SHELL_SHORTCUT_CONFLICT,IDS_SHELL_PROFILE_UNAVAILABLE})
            h=std::max(h,lines(String(catalog_,label)));
        return std::max(button*2/3,h+(check?gap:0));
    };
    auto plan=[&](configuration::PageExtent view){
        const int width=std::max(units.cx,view.Width);
        configuration::PageRows rows(width,gap,button*2/3,button,measure);
        configuration::PlanPageRows(rows,id,width,button,gap,view.Height,button);
        return rows;
    };
    const auto layout=configuration::FitPageViewport({area.width(),area.height()},{ScrollWidth(),ScrollWidth()},
        [&](configuration::PageExtent view){
            if(planned) return configuration::PageExtent{std::max(units.cx,view.Width),std::max(view.Height,plan(view).ContentHeight())};
            return configuration::PageExtent{std::max<int>(readable,view.Width),std::max(natural.cy,view.Height)};
        });
    pageViewport_=QRect(area.topLeft(),QSize(layout.View.Width,layout.View.Height));
    pageContent_={layout.Content.Width,layout.Content.Height};
    pageOffset_.setX(std::clamp(pageOffset_.x(),0,layout.Content.Width-layout.View.Width));
    pageOffset_.setY(std::clamp(pageOffset_.y(),0,layout.Content.Height-layout.View.Height));
    const QPoint origin=area.topLeft()-pageOffset_;
    page.frame->SetRect(QRect(origin,pageContent_));
    const auto rows=planned?plan(layout.View).Controls:std::vector<configuration::LayoutControl>{};
    for(size_t n=0;n<shown_.count;++n)
    {
        const size_t index=shown_.first+n;
        auto* c=ControlAtIndex(index);
        const auto& src=originalBounds_[n];
        QRect r=src;
        const auto& meta=*Layout().controls[index].control;
        if(planned)
        {
            if(meta.Class==L"Static" && (c->Style()&0x1f)==0x10) c->SetVisible(false);
            for(const auto& item:rows) if(static_cast<unsigned>(item.Id)==c->Id())
            {
                const auto& b=item.Bounds;
                r={b.X,b.Y,b.Width,meta.Class==L"ComboBox"?src.height():b.Height};
                break;
            }
        }
        else
        {
            const bool field=meta.Class==L"Edit" || meta.Class==L"ComboBox" || meta.Class==L"SysTreeView32" ||
                             meta.Class==L"SysListView32" || meta.Class==L"ListBox";
            const bool wideStatic=meta.Class==L"Static" && ((c->Style()&0x1f)==0x10 || src.width()>natural.cx/2);
            const bool group=meta.Class==L"Button" && (c->Style()&15)==7;
            const bool fullCheck=id==IDD_CFGPAGE_GENERAL && dynamic_cast<QtDialogCheck*>(c)!=nullptr; // StretchFullRowCheckboxes
            const bool stretch=src.right()+1>=natural.cx*9/10 && (field || wideStatic || group || fullCheck);
            const auto b=configuration::AnchorControl({src.x(),src.y(),src.width(),src.height()},
                layout.Content.Width-natural.cx,0,stretch,!stretch && src.x()>natural.cx*2/3,false,false);
            r={b.X,b.Y,b.Width,b.Height};
        }
        SetControlRectAt(index,r.translated(origin));
    }
    if (!planned && !elasticControls_.empty())
        ApplyElasticLayout();
    pageVertical_->setGeometry(pageViewport_.right()+1,area.y(),ScrollWidth(),layout.View.Height);
    pageHorizontal_->setGeometry(area.x(),pageViewport_.bottom()+1,layout.View.Width,ScrollWidth());
    pageVertical_->SetInfo(PaneHScrollInfo(pageOffset_.y(),layout.Content.Height,layout.View.Height));
    pageHorizontal_->SetInfo(PaneHScrollInfo(pageOffset_.x(),layout.Content.Width,layout.View.Width));
    pageVertical_->setVisible(layout.Vertical);pageHorizontal_->setVisible(layout.Horizontal);
    update();
}

std::optional<QRect> QtConfigurationDialog::ControlClip(size_t index) const
{
    if(!originalBounds_.empty() && index>=shown_.first && index<shown_.first+shown_.count) return pageViewport_;
    return {};
}

void QtConfigurationDialog::RevealControl(size_t index)
{
    if(!ControlClip(index)) return;
    const QRect r=ControlAtIndex(index)->Rect();
    if(pageViewport_.contains(r)) return;
    const auto offset=[](int start,int end,int lo,int hi){
        return start<lo || end-start>hi-lo ? start-lo : std::max(0,end-hi);
    };
    pageOffset_+=QPoint(offset(r.left(),r.right(),pageViewport_.left(),pageViewport_.right()),
                        offset(r.top(),r.bottom(),pageViewport_.top(),pageViewport_.bottom()));
    LayoutPageViewport();
}

void QtConfigurationDialog::wheelEvent(QWheelEvent* event)
{
    if (tree_->Visible() && tree_->Rect().contains(event->position().toPoint()) && navigationScroll_->isVisible() && event->angleDelta().y())
    {
        // three rows a notch; a trackpad's smaller steps accumulate (PaneWheelLines)
        tree_->SetFirstVisibleRow(tree_->FirstVisibleRow() - PaneWheelLines(treeWheel_, event->angleDelta().y(), 3));
        UpdateNavigationScroll();
        event->accept();
        return;
    }
    if (WheelToControl(event)) // a list or an edit of the page that scrolls itself takes it first
        return;
    if(pageViewport_.contains(event->position().toPoint()) && pageVertical_->isVisible() && event->angleDelta().y())
    {
        pageOffset_.ry()-=event->angleDelta().y()*Text().Metrics().height*3/120;
        LayoutPageViewport();event->accept();return;
    }
    QWidget::wheelEvent(event);
}

void QtConfigurationDialog::LayoutSearch(const QRect& area)
{
    const auto units=DialogUnitsToPixels({0,0,4,14},BaseUnits());
    const int header=configuration::FitNavigationHeader(DialogUnitsToPixels({0,0,0,18},BaseUnits()).cy,area.height());
    const int row=std::min(units.cy,header), back=std::min(row,area.width()),gap=std::min(units.cx,area.width()-back);
    const bool text=!Control(IdSearchEdit)->Text().empty();
    const bool filtering=searchOpen_ && Control(IdSearchEdit)->Text().find_first_not_of(L" \t\r\n")!=std::wstring::npos;
    const int field=area.width()-back-gap,clear=text?std::min(row,field):0;
    SetControlRect(IdSearchOpen,{area.x(),area.y(),area.width(),row});
    SetControlRect(IdSearchClose,{area.x(),area.y(),back,row});
    SetControlRect(IdSearchEdit,{area.x()+back+gap,area.y(),field,row});
    static_cast<QtDialogEdit*>(Control(IdSearchEdit))->ReserveTrailingSpace(clear);
    SetControlRect(IdSearchClear,{area.right()-1-clear,area.y()+2,clear,std::max(0,row-4)});
    auto content=area.adjusted(0,header,0,0);
    const bool treeResized = tree_->Rect().size() != content.size();
    SetControlRect(IdTree,content);
    if (treeResized)
        tree_->RevealSelection();
    SetControlRect(IdSearchList,content);
    Control(IdSearchOpen)->SetVisible(!searchOpen_);
    Control(IdSearchEdit)->SetVisible(searchOpen_);
    Control(IdSearchClear)->SetVisible(searchOpen_ && text);
    Control(IdSearchClose)->SetVisible(searchOpen_);
    Control(IdSearchList)->SetVisible(filtering);
    Control(IdTree)->SetVisible(!filtering);
    UpdateNavigationScroll();
}

void QtConfigurationDialog::UpdateNavigationScroll()
{
    const QRect inner = tree_->Rect().adjusted(2, 2, -2, -2);
    const int count = tree_->AccessibleItemCount(), page = tree_->RowsPerPage();
    navigationScroll_->setGeometry(inner.right() + 1 - ScrollWidth(), inner.y(), ScrollWidth(), inner.height());
    navigationScroll_->SetInfo(PaneHScrollInfo(tree_->FirstVisibleRow(), count, page));
    navigationScroll_->setVisible(tree_->Visible() && count > page);
}

void QtConfigurationDialog::StartSettingsSearch()
{
    searchOpen_ = true;
    UpdateSettingsSearch();
    SetFocusToId(IdSearchEdit);
    static_cast<QtDialogEdit*>(Control(IdSearchEdit))->SetEditSelection(0, -1);
}

void QtConfigurationDialog::UpdateSettingsSearch()
{
    updatingSearch_ = true;
    const auto query=Control(IdSearchEdit)->Text();
    matches_=searchIndex_.FindSubstring(query);
    searchList_->ResetContent();
    int rows=static_cast<int>(matches_.size());
    if(!rows && query.find_first_not_of(L" \t\r\n")!=std::wstring::npos) rows=1;
    for(int i=0;i<rows;++i) searchList_->InsertRow(-1);
    int widest=0;
    for (const auto& result:matches_) widest=std::max(widest,Text().PlainWidth(result.Label)+4);
    searchList_->SetHorizontalExtent(widest);
    searchList_->SetCurSel(-1);
    updatingSearch_=false;
    LayoutParts();
    Repaint();
}

void QtConfigurationDialog::GoToResult(int index,bool focusOption)
{
    if(index<0 || static_cast<size_t>(index)>=matches_.size()) return;
    const auto result=matches_[index];
    SelectPage(result.Page);
    if(current_!=result.Page) return;
    if(focusOption)
    {
        if(result.Control && Control(result.Control) && Control(result.Control)->Enabled() && Control(result.Control)->Visible())
            SetFocusToId(result.Control);
        else
        {
            for(size_t i=shown_.first;i<shown_.first+shown_.count;++i)
            {
                const auto* control=ControlAtIndex(i);
                if(control->Visible() && control->Enabled() && (control->Style()&DialogStyleTabStop))
                {SetFocusTo(static_cast<int>(i));return;}
            }
            SetFocusToId(IdSearchEdit);
        }
    }
    else
    {
        // browsing shows the setting, the keyboard stays in the results
        if (result.Control)
            for (size_t i = shown_.first; i < shown_.first + shown_.count; ++i)
                if (ControlAtIndex(i)->Id() == static_cast<std::uint32_t>(result.Control) && ControlAtIndex(i)->Visible())
                {
                    RevealControl(i);
                    break;
                }
        SetFocusToId(IdSearchList);
    }
}

void QtConfigurationDialog::ClientResized()
{
    LayoutParts();
    int l=0,t=0,r=0,b=0;
    OwnFrameMargins(l,t,r,b);
    values_.height=height()+t+b; // the profile keeps outer pixels
}

void QtConfigurationDialog::ShowPage(int index)
{
    const Page& page = pages_[static_cast<size_t>(index)];
    if (page.dialog == nullptr)
        return;
    current_ = index;
    // the page's help (F1, Help): its template's id, the page's HelpID (sheets.cpp:856-884)
    SetHelpId(index >= 0 && static_cast<size_t>(index) < std::size(PageEntries) ? PageEntries[index].dialog : 0);
    pages_[static_cast<size_t>(index)].visited = true;
    values_.lastPage = index; // Configuration.LastFocusedPage
    originalBounds_.clear();
    elasticControls_.clear();
    pageOffset_={};
    const QRect area=PageArea();
    const auto natural=DialogUnitsToPixels(page.dialog->Rect,BaseUnits());
    // SelectPage: the child dialog (#32770) placed right after the tree (SetWindowPos(HTreeView)), its
    // controls after it; a page visited before keeps its hidden window (gone from where it was, back here)
    if (QtDialogControl* old = pages_[static_cast<size_t>(index)].frame)
        for (size_t i = 0; i < ControlCount(); i++)
            if (ControlAtIndex(i) == old)
                RemoveControls(i, 1);
    // the page's window text is its template's caption (the Alternate Viewers page's is "Viewers": PSP_USETITLE names
    // only its tree item and the caption bar)
    SalLangControl frame = Template("CPropSheetPage", 0, L"#32770", page.dialog->Caption, {"WS_CHILD", "WS_VISIBLE"},
                                   {"WS_EX_CONTROLPARENT"});
    QtDialogControl* pageFrame = InsertControl(IdTree, frame, 0x50000000, QRect(area.topLeft(),QSize(natural.cx,natural.cy)), [this](const DialogControlLayout& item) {
        auto made = std::make_unique<PageFrame>(*this, item);
        return std::unique_ptr<QtDialogControl>(std::move(made));
    });
    pages_[static_cast<size_t>(index)].frame = pageFrame;
    pageFrame->SetDirectAncestor(IdViewport);
    size_t frameIndex = 0;
    for (size_t i = 0; i < ControlCount(); i++)
        if (ControlAtIndex(i) == pageFrame)
            frameIndex = i;
    shown_ = InsertTemplateAt(frameIndex + 1, *page.dialog, area.topLeft());
    for(size_t i=shown_.first;i<shown_.first+shown_.count;++i) ControlAtIndex(i)->SetDirectAncestor(IdViewport);
    if (auto* caption = dynamic_cast<CaptionBar*>(Control(IdCaption)))
        caption->SetTitle(page.title);
    if (index == PagePanels)
        PanelsToControls();
    else if (index == PageTabs)
        TabsToControls();
    else if (index == PageGeneral)
        GeneralToControls();
    else if (index == PageHistory)
        HistoryToControls();
    else if (index == PageRecycle)
        RecycleToControls();
    else if (index == PageMainWindow)
        MainWindowToControls();
    else if (index == PageAppearance)
        AppearanceToControls();
    else if (index == PageColors)
        ColorsToControls();
    else if (index == PageHotPaths)
        HotPathsToControls();
    else if (index == PageConfirmations)
        ConfirmationsToControls();
    else if (index == PageViews)
        ViewsToControls();
    else if (index == PageChangeDrive)
        ChangeDriveToControls();
    else if (index == PageDrives)
        DrivesToControls();
    else if (index == PageKeyboard)
        KeyboardToControls();
    else if (index == PageRegional)
        RegionalToControls();
    else if (index == PageUserMenu)
        UserMenuToControls();
    else if (index == PageViewer)
        ViewerToControls();
    else if (index == PageViewers || index == PageAltViewers || index == PageEditors)
        AssociationsToControls();
    else if (index == PageArchivers)
        ArchiversToControls();
    else if (index == PageArchiveAssociations)
        ArchiveAssocToControls();
    else if (index == PageArchiveLocations)
        ArchiveLocationsToControls();
    else if (index == PagePackers || index == PageUnpackers)
        PackersToControls();
    else if (index == PageSecurity)
        SecurityToControls();
    else if (index == PageIconOverlays)
        IconOverlaysToControls();
    else
        for (size_t i = shown_.first; i < shown_.first + shown_.count; i++)
            ControlAtIndex(i)->SetEnabled(false); // a page the Qt build does not run yet
    auto& tracked=pages_[index];
    for(size_t i=shown_.first;i<shown_.first+shown_.count;++i)
        originalBounds_.push_back(ControlAtIndex(i)->Rect().translated(-area.topLeft()));
    LayoutPageViewport();
    tracked.lastDraft=CaptureDraft();
    if(!tracked.applied) tracked.applied=tracked.lastDraft;
    Repaint();
}

configuration::DraftState QtConfigurationDialog::CaptureDraft() const
{
    configuration::DraftState snapshot;
    if (current_ == PageArchiveLocations)
    {
        for (const auto& [name, path] : values_.executables)
            snapshot.Append(name, path);
        return snapshot;
    }
    if (current_ == PageKeyboard)
    {
        // the shells chosen, not their lists' rows (a refresh changes those alone)
        for (const ShellTarget& target : shellDraft_)
            snapshot.Append(static_cast<DWORD>(target.kind), target.profileGuid, target.profileName);
        return snapshot;
    }
    // the lists' pages: their models; the fields only show the selected row, so choosing another row changes nothing
    if (current_ == PageUserMenu)
    {
        for (const UserMenuItemValue& i : userMenu_)
            snapshot.Append(i.name, i.command, i.arguments, i.initDir, i.icon, i.throughShell, i.closeShell, i.useWindow, i.showInToolbar,
                            i.type, i.showWhenEnabled, i.showWhenFile, i.showWhenFolder);
        return snapshot;
    }
    if (current_ == PageViewers || current_ == PageAltViewers)
    {
        for (const auto& i : current_ == PageViewers ? associations_.viewers : associations_.altViewers)
            snapshot.Append(i.masks, i.command, i.arguments, i.initDir, i.type);
        return snapshot;
    }
    if (current_ == PageEditors)
    {
        for (const auto& i : associations_.editors)
            snapshot.Append(i.masks, i.command, i.arguments, i.initDir);
        return snapshot;
    }
    if (current_ == PageArchiveAssociations)
    {
        for (const auto& i : values_.archiveAssociations)
            snapshot.Append(i.ext, i.usePacker, i.packerIndex, i.unpackerIndex);
        return snapshot;
    }
    if (current_ == PagePackers && values_.packers)
    {
        for (const auto& i : values_.packers->items)
            snapshot.Append(i.title, i.ext, i.type, i.oldType, i.cmdExecCopy, i.cmdArgsCopy, i.cmdExecMove, i.cmdArgsMove, i.supportLongNames,
                            i.supportMove, i.needANSIListFile);
        return snapshot;
    }
    if (current_ == PageUnpackers && values_.unpackers)
    {
        for (const auto& i : values_.unpackers->items)
            snapshot.Append(i.title, i.ext, i.type, i.oldType, i.cmdExecExtract, i.cmdArgsExtract, i.supportLongNames, i.needANSIListFile);
        return snapshot;
    }
    if (current_ == PageColors)
    {
        snapshot.Add(colors_.scheme);
        for (const auto color : colors_.user)
            snapshot.Add(color);
        for (const auto& rule : colors_.rules)
        {
            snapshot.Append(rule.masks, rule.attr, rule.validAttr);
            for (const auto color : rule.colors)
                snapshot.Add(color);
        }
        return snapshot;
    }
    if (current_ == PageViews)
    {
        for (const auto& view : views_.items)
        {
            snapshot.Append(view.mode, view.name, view.flags, view.leftSmartMode, view.rightSmartMode);
            for (const auto& column : view.columns)
                snapshot.Append(column.leftWidth, column.rightWidth, column.leftFixed, column.rightFixed);
        }
        return snapshot;
    }
    if (current_ == PageHotPaths)
    {
        const auto* box = dynamic_cast<const QtDialogCheck*>(Control(IDC_HOTPATH_AUTOCONFIG));
        snapshot.Add(box != nullptr && box->Checked());
        for (const auto& slot : hotPaths_.items)
            snapshot.Append(slot.name, slot.path, slot.visible);
        return snapshot;
    }
    if (current_ == PageViewer)
    {
        snapshot.Append(viewer_.useCustomFont, sally::viewer::FormatViewerFont(viewer_.font));
        for (const auto color : viewer_.colors)
            snapshot.Add(color);
    }
    if(current_==PageAppearance)
        snapshot.Append(values_.dialogFont.custom,sally::viewer::FormatViewerFont(values_.dialogFont.font));
    if(current_==PageConfirmations)
        for(const auto& item:ConfigConfirmationItems) snapshot.Add(confirmations_.*item.value);
    for(size_t i=shown_.first;i<shown_.first+shown_.count;++i)
    {
        const auto* c=ControlAtIndex(i);
        if(c->Id()==IDC_LONGPATH_ENABLE && current_==PageGeneral) continue; // Windows' setting, changed at once
        if(const auto* check=dynamic_cast<const QtDialogCheck*>(c)) snapshot.Append(c->Id(),check->CheckState());
        else if(const auto* combo=dynamic_cast<const QtDialogListCombo*>(c))
        {
            if (c->Id() == IDC_PROFILE_STARTUP) snapshot.Append(c->Id(), combo->Text());
            else snapshot.Append(c->Id(),combo->Selected(),combo->Text());
        }
        else if(dynamic_cast<const QtDialogEdit*>(c) || dynamic_cast<const QtDialogCombo*>(c)) snapshot.Append(c->Id(),c->Text());
    }
    return snapshot;
}

void QtConfigurationDialog::RefreshApplyState()
{
    if(current_<0) return;
    auto& page=pages_[current_];
    if(current_==PageColors) ColorsStoreRuleAttributes(); // a box's click alone is not reported
    page.lastDraft=CaptureDraft();
    const bool dirty=std::any_of(pages_.begin(),pages_.end(),[](const auto& p){return p.applied && p.lastDraft!=*p.applied;});
    if(Control(IdApply)->Enabled()!=dirty) Control(IdApply)->SetEnabled(dirty);
}

void QtConfigurationDialog::FinishDraft(bool save)
{
    if (values_.profiles && profileChoiceEdited_ && profileDraft_)
    {
        const auto result = values_.profiles->ApplyChoice(*profileDraft_);
        if (!result.success)
        {
            QtMessageBox::Start(String(catalog_, IDS_ERRORTITLE), QtPlatformErrorText(result.errorCode), QtSystemIcon::Exclamation, Painter(), this);
            return;
        }
        initialProfileChoice_ = *profileDraft_;
        profileChoiceEdited_ = false;
    }
    if (!ReflowConfigurationFont())
    {
        QtMessageBox::Start(String(catalog_, IDS_ERRORTITLE), QtPlatformErrorText(ERROR_NOT_ENOUGH_MEMORY), QtSystemIcon::Exclamation, Painter(), this);
        return;
    }
    if (!applyDraft || !applyDraft(values_))
    {
        QtMessageBox::Start(String(catalog_, IDS_ERRORSAVECONFIG), QtPlatformErrorText(ERROR_INVALID_HANDLE), QtSystemIcon::Exclamation, Painter(), this);
        return;
    }
    if (save && values_.canPersist)
    {
        const auto status = saveDraft ? saveDraft() : RegistryResult::Error(ERROR_INVALID_HANDLE);
        if (!status.success)
        {
            const auto message = String(catalog_, IDS_CFG_SAVE_FAILED) + L"\n\n" + QtPlatformErrorText(status.errorCode);
            QtMessageBox::Start(String(catalog_, IDS_ERRORSAVECONFIG), message, QtSystemIcon::Exclamation, Painter(), this);
            return;
        }
    }
    pages_[current_].lastDraft = CaptureDraft();
    for (auto& page : pages_)
        if (page.visited)
            page.applied = page.lastDraft;
    viewOrder_ = values_.viewOrder = ViewOrderUnmoved();
    userMenuChanged_ = viewsDirty_ = values_.userMenuChanged = values_.viewsDirty = values_.packersDirty =
        values_.unpackersDirty = values_.archiveAssociationsDirty = false;
    RefreshApplyState();
    if (save)
        End(static_cast<int>(DialogIdOk));
}

void QtConfigurationDialog::LeavePage()
{
    if (current_ < 0)
        return;
    pages_[current_].lastDraft=CaptureDraft();
    if (current_ == PagePanels)
        PanelsFromControls();
    if (current_ == PageTabs)
        TabsFromControls();
    if (current_ == PageGeneral)
        GeneralFromControls();
    if (current_ == PageHistory)
        HistoryFromControls();
    if (current_ == PageRecycle)
        RecycleFromControls();
    if (current_ == PageMainWindow)
        MainWindowFromControls();
    if (current_ == PageAppearance)
        AppearanceFromControls();
    if (current_ == PageIconOverlays)
        IconOverlaysFromControls();
    if (current_ == PageColors)
        ColorsFromControls();
    if (current_ == PageHotPaths)
        HotPathsFromControls();
    if (current_ == PageViews)
        ViewsFromControls();
    if (current_ == PageChangeDrive)
        ChangeDriveFromControls();
    if (current_ == PageDrives)
        DrivesFromControls();
    if (current_ == PageUserMenu)
        UserMenuFromControls();
    if (current_ == PageViewer)
        ViewerFromControls();
    if (current_ == PageViewers || current_ == PageAltViewers || current_ == PageEditors)
        AssociationsFromControls();
    if (current_ == PageArchivers)
        ArchiversFromControls();
    if (current_ == PageArchiveAssociations)
        ArchiveAssocFromControls();
    if (current_ == PagePackers || current_ == PageUnpackers)
        PackersFromControls();
    // SetWindowPos(SWP_HIDEWINDOW): the page's window stays, hidden; its controls go with it here (its values
    // are kept by the page's own copy)
    RemoveControls(shown_.first, shown_.count);
    if (QtDialogControl* frame = pages_[static_cast<size_t>(current_)].frame)
        frame->SetVisible(false);
    shown_ = {};
    current_ = -1;
}

// ---- Panels ------------------------------------------------------------------------------------

void QtConfigurationDialog::PanelsToControls()
{
    // CCfgPagePanels::Transfer, ttDataToWindow
    auto check = [this](std::uint32_t id, bool on) {
        if (auto* box = dynamic_cast<QtDialogCheck*>(Control(id)))
            box->SetChecked(on);
    };
    if (auto* names = dynamic_cast<QtDialogListCombo*>(Control(IDC_NAMEMANGLE)))
    {
        names->SetItems({String(catalog_, IDS_NAMEMANGLE_ONTHEDISK), String(catalog_, IDS_NAMEMANGLE_EXPLORER),
                         String(catalog_, IDS_NAMEMANGLE_VC), String(catalog_, IDS_NAMEMANGLE_PARTMIXEDCASE),
                         String(catalog_, IDS_NAMEMANGLE_LOWERCASE), String(catalog_, IDS_NAMEMANGLE_UPPERCASE)});
        names->SetSelected(ConfigPanelsRowOf(ConfigPanelsNameFormats, panels_.fileNameFormat));
    }
    if (auto* sizes = dynamic_cast<QtDialogListCombo*>(Control(IDC_SIZEFORMAT)))
    {
        sizes->SetItems({String(catalog_, IDS_SIZEMODE_BYTES), String(catalog_, IDS_SIZEMODE_KB),
                         String(catalog_, IDS_SIZEMODE_MIXED)});
        sizes->SetSelected(ConfigPanelsRowOf(ConfigPanelsSizeFormats, panels_.sizeFormat));
    }
    check(IDC_NOTHIDDENSYSTEM, panels_.hideHiddenSystem);
    check(IDC_INCLUDEDIRS, panels_.includeDirs);
    check(IDC_DISABLEDANDD, panels_.useDragDropMinTime);
    if (QtDialogControl* delay = Control(IDE_DRAGDROPDELAY))
        delay->SetText(std::to_wstring(panels_.dragDropMinTime));
    check(IDC_QUICKSEARCH_ALT, panels_.quickSearchEnterAlt);
    check(IDE_PRIMARYCTXMENU, panels_.primaryContextMenu);
    check(IDC_SHIFTFORHOTPATHS, panels_.shiftForHotPaths);
    check(IDC_CLICKTORENAME, panels_.clickQuickRename);
    check(IDC_SORTUSESLOCALE, panels_.sortUsesLocale);
    check(IDC_SORTDETECTNUMBERS, panels_.sortDetectNumbers);
    check(IDC_SORTNEWERONTOP, panels_.sortNewerOnTop);
    check(IDC_SORTDIRSBYEXT, panels_.sortDirsByExt);
    check(IDC_SORTDIRSBYNAME, panels_.sortDirsByName);
    EnablePanelsControls();
}

void QtConfigurationDialog::PanelsFromControls()
{
    // CCfgPagePanels::Transfer, ttDataFromWindow
    auto checked = [this](std::uint32_t id, bool& value) {
        if (auto* box = dynamic_cast<QtDialogCheck*>(Control(id)))
            value = box->Checked();
    };
    if (auto* names = dynamic_cast<QtDialogListCombo*>(Control(IDC_NAMEMANGLE)))
        panels_.fileNameFormat = ConfigPanelsValueOf(ConfigPanelsNameFormats, names->Selected());
    if (auto* sizes = dynamic_cast<QtDialogListCombo*>(Control(IDC_SIZEFORMAT)))
        panels_.sizeFormat = ConfigPanelsValueOf(ConfigPanelsSizeFormats, sizes->Selected());
    checked(IDC_NOTHIDDENSYSTEM, panels_.hideHiddenSystem);
    checked(IDC_INCLUDEDIRS, panels_.includeDirs);
    checked(IDC_DISABLEDANDD, panels_.useDragDropMinTime);
    int delay = panels_.dragDropMinTime;
    if (EditNumber(IDE_DRAGDROPDELAY, delay)) // checked by ValidatePage first
        panels_.dragDropMinTime = delay;
    checked(IDC_QUICKSEARCH_ALT, panels_.quickSearchEnterAlt);
    checked(IDE_PRIMARYCTXMENU, panels_.primaryContextMenu);
    checked(IDC_SHIFTFORHOTPATHS, panels_.shiftForHotPaths);
    checked(IDC_CLICKTORENAME, panels_.clickQuickRename);
    checked(IDC_SORTUSESLOCALE, panels_.sortUsesLocale);
    checked(IDC_SORTDETECTNUMBERS, panels_.sortDetectNumbers);
    checked(IDC_SORTNEWERONTOP, panels_.sortNewerOnTop);
    checked(IDC_SORTDIRSBYEXT, panels_.sortDirsByExt);
    checked(IDC_SORTDIRSBYNAME, panels_.sortDirsByName);
}

// ---- General ------------------------------------------------------------------------------------

#if defined(_WIN32)
struct QtConfigurationDialog::LongPaths
{
    configuration::Win32LongPathSetting windows;
    configuration::LongPathSettingModel model;
};

void QtConfigurationDialog::ShowLongPaths()
{
    // RefreshLongPathSetting: checked, unchecked, or neither when it cannot be read or does not exist
    if (!longPaths_)
        longPaths_ = std::make_unique<LongPaths>();
    const auto state = longPaths_->model.State = longPaths_->windows.Read();
    auto* box = dynamic_cast<QtDialogCheck*>(Control(IDC_LONGPATH_ENABLE));
    if (box == nullptr)
        return;
    const int shown = state == configuration::LongPathState::Enabled ? 1 : state == configuration::LongPathState::Disabled ? 0 : 2;
    if (box->CheckState() != shown)
        box->SetCheckState(shown);
    if (box->Enabled() != longPaths_->model.CanChange())
        box->SetEnabled(longPaths_->model.CanChange());
}

void QtConfigurationDialog::ChangeLongPaths()
{
    ShowLongPaths(); // the box shows Windows' state, not the click
    if (!longPaths_->model.CanChange())
        return;
    const bool requested = longPaths_->model.State != configuration::LongPathState::Enabled;
    const QPointer<QtConfigurationDialog> self(this);
    QtMessageBox::Start(String(catalog_, IDS_LONGPATH_TITLE),
                        String(catalog_, requested ? IDS_LONGPATH_ENABLED : IDS_LONGPATH_DISABLED) + L"\n\n" + String(catalog_, IDS_LONGPATH_CONFIRM),
                        QtSystemIcon::Question, Painter(), this,
                        [self, requested](int answer) {
                            if (!self || !self->longPaths_->model.Begin(answer == 6 /* IDYES */, requested))
                                return;
                            const DWORD error = self->longPaths_->windows.Begin(reinterpret_cast<HWND>(self->winId()), requested);
                            if (!self)
                                return;
                            if (error != ERROR_SUCCESS)
                            {
                                self->longPaths_->model.Finish(error == ERROR_CANCELLED, false, self->longPaths_->windows.Read());
                                if (error != ERROR_CANCELLED)
                                    QtMessageBox::Start(String(self->catalog_, IDS_LONGPATH_TITLE), String(self->catalog_, IDS_LONGPATH_FAILED),
                                                        QtSystemIcon::Exclamation, self->Painter(), self);
                            }
                            if (self->current_ == PageGeneral)
                                self->ShowLongPaths();
                        },
                        QtMessageBoxButtons::YesNo);
}

void QtConfigurationDialog::PollLongPaths()
{
    if (!longPaths_)
        return;
    if (longPaths_->model.Busy)
    {
        const auto result = longPaths_->windows.Poll();
        if (result != configuration::LongPathChangeResult::Pending)
        {
            const auto end = longPaths_->model.Finish(false, result == configuration::LongPathChangeResult::Verified, longPaths_->windows.Read());
            const bool failed = end == configuration::LongPathChangeResult::Failed;
            QtMessageBox::Start(String(catalog_, IDS_LONGPATH_TITLE), String(catalog_, failed ? IDS_LONGPATH_FAILED : IDS_LONGPATH_RESTART),
                                failed ? QtSystemIcon::Exclamation : QtSystemIcon::Asterisk, Painter(), this);
        }
    }
    if (current_ == PageGeneral && (longPaths_->model.Busy || isActiveWindow()))
        ShowLongPaths();
}
#else
struct QtConfigurationDialog::LongPaths
{
};
void QtConfigurationDialog::ShowLongPaths() {}
void QtConfigurationDialog::ChangeLongPaths() {}
void QtConfigurationDialog::PollLongPaths() {}
#endif

void QtConfigurationDialog::GeneralToControls()
{
    LoadProfileChoices();
    ShowLongPaths();
    // CCfgPageGeneral::Transfer, ttDataToWindow
    auto check = [this](std::uint32_t id, bool on) {
        if (auto* box = dynamic_cast<QtDialogCheck*>(Control(id)))
            box->SetChecked(on);
    };
    check(IDC_AUTOSAVE, general_.autoSave);
    check(IDC_CLOSESHELL, general_.closeShell);
    check(IDC_CLEARREADONLY, general_.clearReadOnly);
    check(IDC_TIMERESOLUTION, general_.useTimeResolution);
    check(IDC_IGNOREDSTSHIFTS, general_.ignoreDstShifts);
    if (QtDialogControl* seconds = Control(IDE_TIMERESOLUTION))
        seconds->SetText(std::to_wstring(general_.timeResolution));
    check(IDC_ONLYONEINSTANCE, general_.onlyOneInstance);
    check(IDC_MINBEEPWHENDONE, general_.minBeepWhenDone);
    check(IDC_QUICKRENAME_SELALL, general_.quickRenameSelectAll);
    check(IDC_EDITNEW_SELALL, general_.editNewSelectAll);
    check(IDC_NETWAREFASTDIRMOVE, general_.netwareFastDirMove);
    check(IDC_ASYNCCOPYALG, general_.useAsyncCopyAlg);
    check(IDC_RELOADENVVARS, general_.reloadEnvVariables);
    check(IDC_SUGGESTPATHNAMES, general_.suggestPathNames);
    if (auto* updates = dynamic_cast<QtDialogListCombo*>(Control(IDC_UPDATECHECK)))
    {
        updates->SetItems({String(catalog_, IDS_UPDATECHECK_NEVER), String(catalog_, IDS_UPDATECHECK_DAY),
                           String(catalog_, IDS_UPDATECHECK_WEEK), String(catalog_, IDS_UPDATECHECK_MONTH),
                           String(catalog_, IDS_UPDATECHECK_3MONTHS), String(catalog_, IDS_UPDATECHECK_6MONTHS),
                           String(catalog_, IDS_UPDATECHECK_STARTUP)});
        updates->SetSelected(general_.updateCheckMode);
    }
    EnableGeneralControls();
}

void QtConfigurationDialog::LoadProfileChoices()
{
    auto* combo = dynamic_cast<QtDialogListCombo*>(Control(IDC_PROFILE_STARTUP));
    if (!combo) return;
    const auto def = String(catalog_, IDS_PROFILE_DEFAULT);
    const auto* catalog = values_.profiles;
    Control(IDC_PROFILE_CURRENT)->SetText(catalog && !catalog->Active().empty() ? catalog->Active() : def);
    std::wstring startup;
    profileNames_.clear();
    const auto result = catalog ? values_.profiles->List(profileNames_, startup) : RegistryResult::Ok();
    combo->SetEnabled(catalog && result.success);
    Control(IDC_PROFILE_MANAGE)->SetEnabled(catalog && result.success);
    if (!result.success)
    {
        QTimer::singleShot(0, this, [this, result] {
            QtMessageBox::Start(String(catalog_, IDS_ERRORTITLE), QtPlatformErrorText(result.errorCode), QtSystemIcon::Exclamation, Painter(), this);
        });
        return;
    }
    if (!profileChoiceEdited_)
    {
        initialProfileChoice_ = startup;
        profileDraft_ = startup;
    }
    profileNames_.insert(profileNames_.begin(), L"");
    const auto& choice = profileDraft_ ? *profileDraft_ : startup;
    const auto it = std::find_if(profileNames_.begin(), profileNames_.end(), [&](const auto& s) { return profile::SameProfile(s, choice); });
    const int selected = it == profileNames_.end() ? -1 : static_cast<int>(it - profileNames_.begin());
    auto labels = profileNames_;
    labels.front() = def;
    combo->SetItems(std::move(labels));
    combo->SetSelected(selected);
    combo->SetSelChange([this](int index) {
        if (index >= 0 && static_cast<size_t>(index) < profileNames_.size())
        {
            profileDraft_ = profileNames_[index];
            profileChoiceEdited_ = !profile::SameProfile(*profileDraft_, initialProfileChoice_);
        }
    });
}

void QtConfigurationDialog::GeneralFromControls()
{
    // CCfgPageGeneral::Transfer, ttDataFromWindow
    auto checked = [this](std::uint32_t id, bool& value) {
        if (auto* box = dynamic_cast<QtDialogCheck*>(Control(id)))
            value = box->Checked();
    };
    checked(IDC_AUTOSAVE, general_.autoSave);
    checked(IDC_CLOSESHELL, general_.closeShell);
    checked(IDC_CLEARREADONLY, general_.clearReadOnly);
    checked(IDC_TIMERESOLUTION, general_.useTimeResolution);
    checked(IDC_IGNOREDSTSHIFTS, general_.ignoreDstShifts);
    int seconds = general_.timeResolution;
    if (EditNumber(IDE_TIMERESOLUTION, seconds))
        general_.timeResolution = seconds;
    checked(IDC_ONLYONEINSTANCE, general_.onlyOneInstance);
    checked(IDC_MINBEEPWHENDONE, general_.minBeepWhenDone);
    checked(IDC_QUICKRENAME_SELALL, general_.quickRenameSelectAll);
    checked(IDC_EDITNEW_SELALL, general_.editNewSelectAll);
    checked(IDC_NETWAREFASTDIRMOVE, general_.netwareFastDirMove);
    checked(IDC_ASYNCCOPYALG, general_.useAsyncCopyAlg);
    checked(IDC_RELOADENVVARS, general_.reloadEnvVariables);
    checked(IDC_SUGGESTPATHNAMES, general_.suggestPathNames);
    if (auto* updates = dynamic_cast<QtDialogListCombo*>(Control(IDC_UPDATECHECK)))
        if (ConfigGeneralKnownUpdateMode(updates->Selected()))
            general_.updateCheckMode = updates->Selected();
}

void QtConfigurationDialog::EnableGeneralControls()
{
    // CCfgPageGeneral::EnableControls: the seconds while the tolerance is used (the asynchronous copy:
    // Windows 7 and later, always here)
    const auto* use = dynamic_cast<const QtDialogCheck*>(Control(IDC_TIMERESOLUTION));
    if (QtDialogControl* seconds = Control(IDE_TIMERESOLUTION))
        seconds->SetEnabled(use != nullptr && use->Checked());
    Repaint();
}

// ---- History ------------------------------------------------------------------------------------

void QtConfigurationDialog::HistoryToControls()
{
    // CCfgPageHistory::Transfer, ttDataToWindow
    auto check = [this](std::uint32_t id, bool on) {
        if (auto* box = dynamic_cast<QtDialogCheck*>(Control(id)))
            box->SetChecked(on);
    };
    check(IDC_HISTORY_SAVEHISTORY, history_.saveHistory);
    check(IDC_HISTORY_WORKDIRS, history_.saveWorkDirs);
    check(IDC_HISTORY_ENABLECMDLINE, history_.enableCmdLineHistory);
    check(IDC_HISTORY_SAVECMDLINE, history_.saveCmdLineHistory);
    EnableHistoryControls();
}

void QtConfigurationDialog::HistoryFromControls()
{
    auto checked = [this](std::uint32_t id, bool& value) {
        if (auto* box = dynamic_cast<QtDialogCheck*>(Control(id)))
            value = box->Checked();
    };
    checked(IDC_HISTORY_SAVEHISTORY, history_.saveHistory);
    checked(IDC_HISTORY_WORKDIRS, history_.saveWorkDirs);
    checked(IDC_HISTORY_ENABLECMDLINE, history_.enableCmdLineHistory);
    checked(IDC_HISTORY_SAVECMDLINE, history_.saveCmdLineHistory);
}

void QtConfigurationDialog::EnableHistoryControls()
{
    // CCfgPageHistory::EnableControls (common/ConfigHistory.h): a box disabled is unchecked
    ConfigHistoryValues shown;
    HistoryFromControls();
    shown = history_;
    const ConfigHistoryEnabled enabled = ConfigHistoryEnable(shown);
    if (auto* box = dynamic_cast<QtDialogCheck*>(Control(IDC_HISTORY_WORKDIRS)))
    {
        box->SetChecked(shown.saveWorkDirs);
        box->SetEnabled(enabled.workDirs);
    }
    if (auto* box = dynamic_cast<QtDialogCheck*>(Control(IDC_HISTORY_SAVECMDLINE)))
    {
        box->SetChecked(shown.saveCmdLineHistory);
        box->SetEnabled(enabled.saveCmdLine);
    }
    history_ = shown;
    Repaint();
}

// ---- Recycle Bin ----------------------------------------------------------------------------------

void QtConfigurationDialog::RecycleToControls()
{
    // CCfgPageSystem::Transfer, ttDataToWindow; WM_INITDIALOG: the mask hints link
    const std::uint32_t radios[] = {IDR_RECYCLE1, IDR_RECYCLE2, IDR_RECYCLE3};
    if (recycle_.useRecycleBin >= 0 && recycle_.useRecycleBin <= 2)
        if (QtDialogControl* radio = Control(radios[recycle_.useRecycleBin]))
            CheckRadio(radio);
    if (QtDialogControl* masks = Control(IDE_RECYCLEMASKS))
    {
        masks->SetText(recycle_.masks);
        masks->SetEnabled(recycle_.useRecycleBin == 2);
    }
    if (auto* link = dynamic_cast<QtDialogLink*>(Control(IDC_FILEMASK_HINT)))
    {
        const std::wstring hint = String(catalog_, IDS_MASKS_HINT);
        auto show = showHint_;
        link->SetHint([show, hint](const QPoint& at) {
            if (show)
                show(at, hint);
        }, hint);
    }
}

void QtConfigurationDialog::RecycleFromControls()
{
    const std::uint32_t radios[] = {IDR_RECYCLE1, IDR_RECYCLE2, IDR_RECYCLE3};
    for (int mode = 0; mode < 3; mode++)
        if (const auto* radio = dynamic_cast<const QtDialogCheck*>(Control(radios[mode])); radio != nullptr && radio->Checked())
            recycle_.useRecycleBin = mode;
    // the masks count only in their own mode; unused ones are not checked, so not kept either
    if (const QtDialogControl* masks = Control(IDE_RECYCLEMASKS); masks != nullptr && recycle_.useRecycleBin == 2)
        recycle_.masks = masks->Text();
}

// ---- Main Window ---------------------------------------------------------------------------------

void QtConfigurationDialog::MainWindowToControls()
{
    // CCfgPageMainWindow::Transfer, ttDataToWindow
    auto check = [this](std::uint32_t id, bool on) {
        if (auto* box = dynamic_cast<QtDialogCheck*>(Control(id)))
            box->SetChecked(on);
    };
    if (auto* mode = dynamic_cast<QtDialogListCombo*>(Control(IDC_TITLEBAR_MODE)))
    {
        mode->SetItems({String(catalog_, IDS_TITLEBAR_DIRECTORY), String(catalog_, IDS_TITLEBAR_COMPOSITE),
                        String(catalog_, IDS_TITLEBAR_FULLPATH)});
        mode->SetSelected(mainWindow_.titleBarMode);
    }
    check(IDC_STATUSAREA, mainWindow_.statusArea);
    check(IDC_SPLASHSCREEN, mainWindow_.showSplashScreen);
    check(IDC_TITLEBAR_PATH, mainWindow_.titleBarShowPath);
    check(IDC_TITLEBAR_PREFIX, mainWindow_.useTitleBarPrefix);
    if (QtDialogControl* prefix = Control(IDC_TITLEBAR_PREFIX_TEXT))
        prefix->SetText(mainWindow_.titleBarPrefix);
    EnableMainWindowControls();
}

bool QtConfigurationDialog::ReflowConfigurationFont()
{
    if (values_.dialogFont == displayedFont_)
        return true;
    const auto old = BaseUnits();
    const auto prior = size();
    const int page = current_;
    const auto focused = FocusedId();
    if (!ReflowTo(QtConfigurationFont(values_.dialogFont, qRound(96 * devicePixelRatioF()), catalog_.LangId())))
        return false;
    LeavePage();
    const auto base = BaseUnits();
    const auto m = TreePropMetricsFor(base);
    int widest = 0;
    for (const auto& item : pages_)
        widest = std::max(widest, Text().PlainWidth(item.title) + 4);
    treeWidth_ = TreePropTreeWidth(widest, m, ScrollWidth());
    tree_->SetIndent(m.indent);
    searchList_->SetItemHeight(Text().Metrics().height);
    const auto largest = DialogUnitsToPixels(LargestPage(catalog_), base);
    const auto minimum = TreePropSizeFor(m, treeWidth_, largest.cx, DialogUnitsToPixels({0, 0, 0, 275}, base).cy, 0, 0, 1 << 20);
    int l = 0, t = 0, r = 0, b = 0;
    OwnFrameMargins(l, t, r, b);
    const QRect work = screen()->availableGeometry();
    const QSize maximum(std::max(1, work.width() - l - r), std::max(1, work.height() - t - b));
    setMinimumSize(QSize(minimum.clientWidth, minimum.minClientHeight).boundedTo(maximum));
    const QSize desired(DialogMulDiv(prior.width(), base.x, old.x), DialogMulDiv(prior.height(), base.y, old.y));
    resize(desired.expandedTo(minimumSize()).boundedTo(maximum));
    const QPoint at = frameGeometry().topLeft();
    move(std::clamp(at.x(), work.x(), std::max(work.x(), work.right() + 1 - frameGeometry().width())),
         std::clamp(at.y(), work.y(), std::max(work.y(), work.bottom() + 1 - frameGeometry().height())));
    displayedFont_ = values_.dialogFont;
    ShowPage(page);
    LayoutParts();
    if (auto* control = Control(focused); control && control->Visible() && control->Enabled())
        SetFocusToId(focused);
    return true;
}

void QtConfigurationDialog::ConfigurationFontPreview()
{
    auto* field = dynamic_cast<QtDialogEdit*>(Control(IDE_CONFIGURATIONFONT));
    if (!field)
        return;
    const int dpi = qRound(devicePixelRatioF() * 96);
    const auto resource = QtConfigurationFont(values_.dialogFont, dpi, catalog_.LangId());
    const auto current = QtConfigurationFont(displayedFont_, dpi, catalog_.LangId());
    const auto drawn = QtDialogFont(resource.Face, current.Size, resource.Weight, resource.Italic);
    field->SetFont(drawn);
    auto described = values_.dialogFont.font;
    described.face = resource.Face;
    described.height = -resource.Size;
    field->SetText(sally::viewer::ViewerFontDescription(String(catalog_, IDS_FONTDESCRIPTION), described,
                                                        String(catalog_, values_.dialogFont.custom ? IDS_FONTDESCRIPTION_CST : IDS_FONTDESCRIPTION_DEF), 72));
}

void QtConfigurationDialog::PanelFontPreview()
{
    // LoadControls: the chosen font, else the system's, drawn at the field's own size
    auto* field = dynamic_cast<QtDialogEdit*>(Control(IDE_PANELFONT));
    if (!field)
        return;
    const auto& font = appearance_.panelFont.custom ? appearance_.panelFont.font : values_.systemPanelFont;
    const auto current = QtConfigurationFont(displayedFont_, qRound(devicePixelRatioF() * 96), catalog_.LangId());
    field->SetFont(QtDialogFont(font.face, current.Size, font.weight, font.italic != 0));
    auto described = font; // the size in points
    described.height = -configuration::FontPoints(font.height, qRound(devicePixelRatioF() * 96));
    field->SetText(sally::viewer::ViewerFontDescription(String(catalog_, IDS_FONTDESCRIPTION), described,
                                                        String(catalog_, appearance_.panelFont.custom ? IDS_FONTDESCRIPTION_CST
                                                                                                      : IDS_FONTDESCRIPTION_DEF), 72));
}

void QtConfigurationDialog::ConfigurationFontMenu(bool panel)
{
    auto* button = Control(panel ? IDB_PANELFONT : IDB_CONFIGURATIONFONT);
    if (!button || !openCheckMenu_)
        return;
    QPointer<QtConfigurationDialog> self(this);
    const auto setting = [self, panel]() -> configuration::FontSetting& {
        return panel ? self->appearance_.panelFont : self->values_.dialogFont;
    };
    const auto show = [self, panel] { panel ? self->PanelFontPreview() : self->ConfigurationFontPreview(); };
    const bool custom = setting().custom;
    const auto select = [self, panel, setting, show](unsigned id) {
        if (!self || self->current_ != PageAppearance)
            return;
        if (id == 1)
        {
            setting().custom = false;
            show();
        }
        else if (id == 2 && self->chooseFont_)
        {
            // a first panel font starts from the system's
            const bool fresh = panel && setting().font == configuration::FontSetting().font;
            self->chooseFont_(fresh ? self->values_.systemPanelFont : setting().font, false, [self, setting, show](const auto& font) {
                if (self && self->current_ == PageAppearance)
                {
                    setting() = {true, font};
                    show();
                }
            });
        }
    };
    openCheckMenu_({{1, String(catalog_, IDS_USEDEFAULTFONT), !custom}, {2, String(catalog_, IDS_USECUSTOMFONT), custom}},
                   {mapToGlobal(button->Rect().topLeft()), button->Rect().size()}, select);
}

void QtConfigurationDialog::AppearanceToControls()
{
    // CCfgPageAppearance::Transfer, ttDataToWindow (dialogs_plugins_manager.cpp:2858-2889): the Theme's "Light",
    // "Dark", "System" and the mode, Single click, Full row select and Highlight focused row, the thumbnails' size
    // (EM_LIMITTEXT 4), the information line's content (checked at OK: ValidatePage). The icon tincture, the panel caption and its
    // maximize button, the panel font and the application's icon
    const auto choices = [this](std::uint32_t id, std::vector<std::wstring> labels, int selected) {
        if (auto* combo = dynamic_cast<QtDialogListCombo*>(Control(id)))
        {
            combo->SetItems(std::move(labels));
            combo->SetSelected(selected);
        }
    };
    const auto& style = appearance_.identity;
    choices(IDC_IDENTITY_PALETTE, {String(catalog_, IDS_SALAMANDERICON_GREEN), String(catalog_, IDS_SALAMANDERICON_RED),
                                   String(catalog_, IDS_APPLICATIONICON_BLUE), String(catalog_, IDS_IDENTITY_ORANGE)}, style.Palette);
    choices(IDC_IDENTITY_LETTERING, {String(catalog_, IDS_IDENTITY_VECTOR), L"Candara", L"Bahnschrift", L"Corbel", L"Segoe UI", L"Georgia"},
            style.Lettering);
    choices(IDC_IDENTITY_FONT, {L"Segoe UI", L"Corbel", L"Candara", L"Tahoma"}, style.TextFont);
    choices(IDC_IDENTITY_TONE, {String(catalog_, IDS_IDENTITY_COORDINATED), String(catalog_, IDS_IDENTITY_SLATE), String(catalog_, IDS_IDENTITY_BLACK)},
            style.Tone);
    if (QtDialogControl* shade = Control(IDC_IDENTITY_SHADE))
        shade->SetText(std::to_wstring(style.Shade));
    if (auto* slider = dynamic_cast<QtDialogTrackBar*>(Control(IDC_IDENTITY_SLIDER)))
    {
        slider->SetRange(0, 100);
        slider->SetPosition(style.Shade);
        slider->SetMoved([this](int position) {
            if (QtDialogControl* shade = Control(IDC_IDENTITY_SHADE))
                shade->SetText(std::to_wstring(position));
        });
    }
    if (auto* box = dynamic_cast<QtDialogCheck*>(Control(IDC_SINGLECLICK)))
        box->SetChecked(appearance_.singleClick); // Configuration.SingleClick
    if (auto* box = dynamic_cast<QtDialogCheck*>(Control(IDC_FULLROWSELECT)))
        box->SetChecked(appearance_.fullRowSelect);
    if (auto* box = dynamic_cast<QtDialogCheck*>(Control(IDC_FULLROWHIGHLIGHT)))
        box->SetChecked(appearance_.fullRowHighlight);
    if (auto* box=dynamic_cast<QtDialogCheck*>(Control(IDC_SHOWTABBAR)))
        box->SetChecked(values_.showTabs);
    if (auto* box = dynamic_cast<QtDialogCheck*>(Control(IDC_ICONTINCTURE)))
        box->SetChecked(appearance_.iconTincture);
    if (auto* box = dynamic_cast<QtDialogCheck*>(Control(IDC_PANELCAPTION)))
        box->SetChecked(appearance_.panelCaption);
    if (auto* box = dynamic_cast<QtDialogCheck*>(Control(IDC_PANELZOOM)))
        box->SetChecked(appearance_.panelZoom);
    // MainWindowIcons (native's list shows each icon before its name)
    choices(IDC_TITLEBAR_ICON_INDEX, {String(catalog_, IDS_SALAMANDERICON_DEFAULT), String(catalog_, IDS_SALAMANDERICON_RED),
                                      String(catalog_, IDS_SALAMANDERICON_GREEN), String(catalog_, IDS_SALAMANDERICON_BLUE),
                                      String(catalog_, IDS_APPLICATIONICON_BLUE), String(catalog_, IDS_APPLICATIONICON_GECKO)},
            values_.mainWindowIconIndex);
    if (auto* browse = dynamic_cast<QtDialogPushButton*>(Control(IDC_INFOLINEBROWSE)))
        browse->SetSallyButton(QtDialogPushButton::SallyRightArrow); // ChangeToArrowButton
    ConfigurationFontPreview();
    PanelFontPreview();
    if (QtDialogControl* size = Control(IDC_THUMBNAILSIZE))
        size->SetText(std::to_wstring(appearance_.thumbnailSize));
    if (QtDialogControl* line = Control(IDC_INFOLINECONTENT)) // ti.EditLineW (:2878)
        line->SetText(appearance_.infoLineContent);
    if (auto* mode = dynamic_cast<QtDialogListCombo*>(Control(IDC_THEME_MODE)))
    {
        mode->SetItems({String(catalog_, IDS_THEME_MODE_LIGHT), String(catalog_, IDS_THEME_MODE_DARK),
                        String(catalog_, IDS_THEME_MODE_SYSTEM)});
        mode->SetSelected(ConfigNormalizeThemeMode(appearance_.themeMode));
    }
}

Sally::Artwork::IdentityStyle QtConfigurationDialog::IdentityFromControls() const
{
    Sally::Artwork::IdentityStyle style;
    const auto chosen = [this](std::uint32_t id) {
        const auto* combo = dynamic_cast<const QtDialogListCombo*>(Control(id));
        return combo != nullptr ? combo->Selected() : -1;
    };
    style.Palette = chosen(IDC_IDENTITY_PALETTE);
    style.Lettering = chosen(IDC_IDENTITY_LETTERING);
    style.TextFont = chosen(IDC_IDENTITY_FONT);
    style.Tone = chosen(IDC_IDENTITY_TONE);
    if (const QtDialogControl* shade = Control(IDC_IDENTITY_SHADE))
        if (const std::wstring text = shade->Text(); !text.empty() && text.size() < 6 &&
                                                     std::all_of(text.begin(), text.end(), [](wchar_t c) { return c >= L'0' && c <= L'9'; }))
            style.Shade = static_cast<int>(std::wcstol(text.c_str(), nullptr, 10)); // out of range: Normalize's default
    Sally::Artwork::Normalize(style);
    return style;
}

void QtConfigurationDialog::AppearanceFromControls()
{
    appearance_.identity = IdentityFromControls();
    if (auto* box=dynamic_cast<QtDialogCheck*>(Control(IDC_SHOWTABBAR)))
        values_.showTabs=box->Checked();
    // ttDataFromWindow: CB_GETCURSEL, anything else Light
    if (auto* mode = dynamic_cast<QtDialogListCombo*>(Control(IDC_THEME_MODE)))
        appearance_.themeMode = ConfigNormalizeThemeMode(mode->Selected());
    if (auto* box = dynamic_cast<QtDialogCheck*>(Control(IDC_SINGLECLICK)))
        appearance_.singleClick = box->Checked();
    if (auto* box = dynamic_cast<QtDialogCheck*>(Control(IDC_FULLROWSELECT)))
        appearance_.fullRowSelect = box->Checked();
    if (auto* box = dynamic_cast<QtDialogCheck*>(Control(IDC_FULLROWHIGHLIGHT)))
        appearance_.fullRowHighlight = box->Checked();
    if (auto* box = dynamic_cast<QtDialogCheck*>(Control(IDC_ICONTINCTURE)))
        appearance_.iconTincture = box->Checked();
    if (auto* box = dynamic_cast<QtDialogCheck*>(Control(IDC_PANELCAPTION)))
        appearance_.panelCaption = box->Checked();
    if (auto* box = dynamic_cast<QtDialogCheck*>(Control(IDC_PANELZOOM)))
        appearance_.panelZoom = box->Checked();
    if (auto* icon = dynamic_cast<QtDialogListCombo*>(Control(IDC_TITLEBAR_ICON_INDEX)))
        values_.mainWindowIconIndex = std::max(0, icon->Selected());
    // ti.EditLine's number (wcstol: no digits 0), then THUMBNAIL_SIZE_MIN..MAX (:2879-2882)
    if (QtDialogControl* size = Control(IDC_THUMBNAILSIZE))
        appearance_.thumbnailSize = ConfigClampThumbnailSize(static_cast<int>(std::wcstol(size->Text().c_str(), nullptr, 10)));
    if (QtDialogControl* line = Control(IDC_INFOLINECONTENT))
        appearance_.infoLineContent = line->Text();
}

// ---- Colors ------------------------------------------------------------------------------------

void QtConfigurationDialog::ColorsToControls()
{
    // CCfgPageColors::Transfer, ttDataToWindow: "Scheme" with Sally, Windows Explorer, Norton Commander, DOS Navigator
    // and Custom, the current one selected; "Item" with the seven groups, the first selected; LoadColors
    // (dialogs_highlight_registry.cpp:3312-3342). The highlighting rules are not run by the Qt build yet: shown as
    // native's template, greyed
    for (size_t i = shown_.first; i < shown_.first + shown_.count; i++)
        ControlAtIndex(i)->SetEnabled(false);
    for (std::uint32_t id : {static_cast<std::uint32_t>(IDC_C_SCHEME), 1150u /* Scheme */, static_cast<std::uint32_t>(IDC_C_ITEM),
                             1151u /* Item */})
        if (QtDialogControl* c = Control(id))
            c->SetEnabled(true);
    if (auto* scheme = dynamic_cast<QtDialogListCombo*>(Control(IDC_C_SCHEME)))
    {
        std::vector<std::wstring> labels;
        for (int id : sally::colors::SchemeLabels)
            labels.push_back(String(catalog_, id));
        scheme->SetItems(std::move(labels));
        scheme->SetSelected(colors_.scheme <= 4 ? static_cast<int>(colors_.scheme) : 4);
        scheme->SetSelChange([this](int index) {
            // CBN_SELCHANGE: the buttons show the chosen scheme's colours
            colors_.scheme = index >= 0 && index <= 3 ? static_cast<DWORD>(index) : 4;
            ColorsShowButtons();
        });
    }
    if (auto* item = dynamic_cast<QtDialogListCombo*>(Control(IDC_C_ITEM)))
    {
        std::vector<std::wstring> groups;
        for (const sally::colors::ColorGroupSpec& g : sally::colors::ColorGroups)
            groups.push_back(String(catalog_, static_cast<std::uint32_t>(g.label)));
        item->SetItems(groups);
        item->SetSelected(colorsGroup_);
        item->SetSelChange([this](int index) {
            colorsGroup_ = index >= 0 && index < static_cast<int>(sally::colors::ColorGroups.size()) ? index : 0;
            ColorsShowButtons();
        });
    }
    // CColorArrowButton: each a colour sample with its menu arrow (as the Viewer page's)
    for (std::uint32_t id : {std::uint32_t(IDC_C_ITEM1_C), std::uint32_t(IDC_C_ITEM2_C), std::uint32_t(IDC_C_ITEM3_C),
                             std::uint32_t(IDC_C_ITEM4_C), std::uint32_t(IDC_C_ITEM5_C)})
        if (auto* button = dynamic_cast<QtDialogPushButton*>(Control(id)))
            button->SetSallyButton(QtDialogPushButton::SallyColorArrow);
    ColorsShowButtons();
    ColorsRulesToControls();
}

namespace
{
constexpr std::uint32_t ColorItemLabels[5] = {IDC_C_ITEM1_L, IDC_C_ITEM2_L, IDC_C_ITEM3_L, IDC_C_ITEM4_L, IDC_C_ITEM5_L};
constexpr std::uint32_t ColorItemButtons[5] = {IDC_C_ITEM1_C, IDC_C_ITEM2_C, IDC_C_ITEM3_C, IDC_C_ITEM4_C, IDC_C_ITEM5_C};

SalRgb RgbOf(DWORD c)
{
    return {static_cast<unsigned char>(c & 0xFF), static_cast<unsigned char>((c >> 8) & 0xFF),
            static_cast<unsigned char>((c >> 16) & 0xFF)};
}
} // namespace

void QtConfigurationDialog::ColorsShowButtons()
{
    // LoadColors: the group's labels and buttons (a button without a label hidden), each button showing its colours
    // from the selected scheme's table (Custom: the working colours), each as the panels draw it (an automatic colour
    // in the dark theme its dark default: ResolvePanelColor)
    const sally::colors::SchemeTable* predefined = sally::colors::PredefinedScheme(colors_.scheme);
    const sally::colors::SchemeTable& table = predefined != nullptr ? *predefined : colors_.user;
    const bool dark = Painter().Colors().dark;
    auto drawn = [&table, dark, custom = predefined == nullptr](int index) {
        return RgbOf(sally::ui::ResolveSchemeColor(index, table[static_cast<size_t>(index)], dark, custom));
    };
    const sally::colors::ColorGroupSpec& group = sally::colors::ColorGroups[static_cast<size_t>(colorsGroup_)];
    for (int i = 0; i < 5; i++)
    {
        const sally::colors::ColorButtonSpec& b = group.buttons[static_cast<size_t>(i)];
        const bool shown = b.label != 0;
        if (QtDialogControl* label = Control(ColorItemLabels[i]))
        {
            label->SetVisible(shown);
            label->SetEnabled(shown);
            if (shown)
                label->SetText(String(catalog_, static_cast<std::uint32_t>(b.label)));
        }
        if (auto* button = dynamic_cast<QtDialogPushButton*>(Control(ColorItemButtons[i])))
        {
            button->SetVisible(shown);
            button->SetEnabled(shown);
            if (shown)
            {
                const SalRgb fg = drawn(b.fg);
                const SalRgb bk = (b.flags & sally::colors::SingleColor) != 0 ? fg : drawn(b.bk);
                button->SetColorSample(fg, bk);
            }
        }
    }
    Repaint();
}

void QtConfigurationDialog::ColorsButtonMenu(int index)
{
    // the button's menu (dialogs_highlight_registry.cpp:3649-3801): a single colour's Custom color... / Automatic
    // color; a pair's the same for the text, a separator, the same for the background; checked the colour's kind,
    // "Automatic" greyed where the item has none (unless checked). A command first makes the scheme Custom
    // (to-custom), then Custom opens ChooseColor, Automatic sets the flag (common/ui/ColorsPageModel.h)
    const QtDialogControl* button = Control(ColorItemButtons[index]);
    if (!openCheckMenu_ || button == nullptr)
        return;
    const sally::colors::ColorButtonSpec spec =
        sally::colors::ColorGroups[static_cast<size_t>(colorsGroup_)].buttons[static_cast<size_t>(index)];
    if (spec.label == 0)
        return;
    const sally::colors::SchemeTable* predefined = sally::colors::PredefinedScheme(colors_.scheme);
    const sally::colors::SchemeTable& table = predefined != nullptr ? *predefined : colors_.user;
    const sally::colors::ButtonMenu m = sally::colors::MenuFor(spec, table.data());
    std::vector<CheckRow> rows;
    if (m.single)
        rows = {{1, String(catalog_, IDS_SETCOLOR_CUSTOM), !m.automaticFg, true},
                {2, String(catalog_, IDS_SETCOLOR_SYSTEM), m.automaticFg, m.automaticFgEnabled}};
    else
        rows = {{1, String(catalog_, IDS_SETCOLOR_CUSTOM_FG), !m.automaticFg, true},
                {2, String(catalog_, IDS_SETCOLOR_SYSTEM_FG), m.automaticFg, m.automaticFgEnabled},
                {0, std::wstring(), false, true},
                {3, String(catalog_, IDS_SETCOLOR_CUSTOM_BK), !m.automaticBk, true},
                {4, String(catalog_, IDS_SETCOLOR_SYSTEM_BK), m.automaticBk, m.automaticBkEnabled}};
    const QRect r(mapToGlobal(button->Rect().topLeft()), button->Rect().size());
    QPointer<QtConfigurationDialog> self(this);
    openCheckMenu_(rows, r, [self, spec](unsigned id) {
        if (self == nullptr || id == 0 || self->current_ != PageColors)
            return;
        // to-custom only when a colour really changes: the working colours from the predefined scheme, Custom selected
        const auto apply = [self, spec](sally::colors::ColorCommand command, DWORD rgb) {
            if (sally::colors::ApplyToScheme(self->colors_.scheme, self->colors_.user.data(), spec, command, rgb))
                if (auto* scheme = dynamic_cast<QtDialogListCombo*>(self->Control(IDC_C_SCHEME)))
                    scheme->SetSelected(4);
            if (self->current_ == PageColors)
                self->ColorsShowButtons();
        };
        const auto command = static_cast<sally::colors::ColorCommand>(id);
        if (command == sally::colors::ColorCommand::AutomaticFg || command == sally::colors::ColorCommand::AutomaticBk)
        {
            apply(command, 0);
            return;
        }
        if (!self->chooseColor_)
            return;
        const int at = command == sally::colors::ColorCommand::CustomFg ? spec.fg : spec.bk;
        const sally::colors::SchemeTable* shown = sally::colors::PredefinedScheme(self->colors_.scheme);
        const DWORD current = shown != nullptr ? (*shown)[static_cast<size_t>(at)] : self->colors_.user[static_cast<size_t>(at)];
        self->chooseColor_(RgbOf(current), self->colors_.custom.data(),
                           [self, apply, command](SalRgb chosen) {
            if (self == nullptr)
                return;
            const DWORD rgb = static_cast<DWORD>(chosen.R) | (static_cast<DWORD>(chosen.G) << 8) |
                              (static_cast<DWORD>(chosen.B) << 16);
            apply(command, rgb);
        });
    });
}

void QtConfigurationDialog::ColorsFromControls()
{
    // ttDataFromWindow: CB_GETCURSEL - 0-3 a predefined scheme, else Custom (UserColors); the Custom colours are
    // left as they are (dialogs_highlight_registry.cpp:3348-3360); a rule's line being edited ends first
    if (auto* list = dynamic_cast<QtDialogListBox*>(Control(IDC_C_LIST)); list != nullptr && list->Editing())
        list->EndEdit(true);
    ColorsStoreRuleAttributes(); // StoreMasks on OK
    if (auto* scheme = dynamic_cast<QtDialogListCombo*>(Control(IDC_C_SCHEME)))
    {
        const int index = scheme->Selected();
        colors_.scheme = index >= 0 && index <= 3 ? static_cast<DWORD>(index) : 4;
    }
}

namespace
{
// the attributes' three-state boxes and their FILE_ATTRIBUTE_* bits (CCfgPageColors::LoadMasks / StoreMasks)
constexpr std::pair<std::uint32_t, DWORD> RuleAttributeBoxes[] = {
    {IDC_C_ARCHIVE, 0x00000020}, {IDC_C_READONLY, 0x00000001}, {IDC_C_HIDDEN, 0x00000002}, {IDC_C_SYSTEM, 0x00000004},
    {IDC_C_COMPRESSED, 0x00000800}, {IDC_C_ENCRYPTED, 0x00004000}, {IDC_C_DIRECTORY, 0x00000010}};
constexpr std::uint32_t RuleLabels[5] = {IDC_C_MASK1_L, IDC_C_MASK2_L, IDC_C_MASK3_L, IDC_C_MASK4_L, IDC_C_MASK5_L};
constexpr std::uint32_t RuleButtonIds[5] = {IDC_C_MASK1_C, IDC_C_MASK2_C, IDC_C_MASK3_C, IDC_C_MASK4_C, IDC_C_MASK5_C};
constexpr int BoxUnchecked = 0, BoxChecked = 1, BoxDontCare = 2; // BST_UNCHECKED, BST_CHECKED, BST_INDETERMINATE
} // namespace

void QtConfigurationDialog::ColorsRulesToControls()
{
    // the rules' edit list box (CEditListBox, the header's Modify / New / Delete / Up / Down over "Masks Priority
    // List:"), a row per rule and the empty one; the first selected; LoadMasks, EnableControls (:3335-3344)
    colorsRuleLoading_ = true;
    auto* list = ReplaceControl<QtDialogListBox>(IDC_C_LIST);
    auto* header = ReplaceControl<QtDialogToolbarHeader>(IDC_C_LIST_HEADER);
    if (list == nullptr || header == nullptr)
        return;
    list->SetNested(true);
    header->SetNested(true);
    std::vector<std::wstring> tips;
    for (std::uint32_t tip : {IDS_EDTLB_MODIFY, IDS_EDTLB_NEW, IDS_EDTLB_DELETE, IDS_EDTLB_SORT, IDS_EDTLB_UP, IDS_EDTLB_DOWN})
        tips.push_back(String(catalog_, tip));
    header->Align(list->Rect(), ConfigHeaderModify | ConfigHeaderNew | ConfigHeaderDelete | ConfigHeaderUp | ConfigHeaderDown, tips);
    list->SetItemHeight(std::max(Text().Metrics().height + 4, 16));
    list->SetBackground(Painter().Colors().window);
    list->ResetContent();
    for (size_t i = 0; i <= colors_.rules.size(); i++)
        list->InsertRow(-1);
    list->SetDrawRow([this](QImage& image, const QRect& r, int row, bool selected, bool focused) {
        AssociationDrawRow(image, r, row, selected, focused);
    });
    // the line's text as its name (native's list box gives MSAA each line's text); the empty line unnamed
    list->SetRowName([this](int row) { return AssociationRowText(row).value_or(std::wstring()); });
    list->SetSelChange([this](int) {
        ColorsLoadRule();
    });
    // CEditListBox's drag list: a rule's line (not the empty one) dragged and dropped onto another moves it there
    list->SetDragList(
        [this](int row) {
            colorsRuleDragFrom_ = row >= 0 && row < static_cast<int>(colors_.rules.size()) ? row : -1;
            return colorsRuleDragFrom_ >= 0;
        },
        [](const QPoint&) {},
        [this, list](const QPoint&) {
            // the row in the list's own terms (the point is the dialog's, the list is nested in the page); below the
            // rules (the empty line, past the end) the last place; the same row: a plain click, nothing moves
            const int to = list->DropRow();
            const int count = static_cast<int>(colors_.rules.size());
            ColorsRuleMoveTo(colorsRuleDragFrom_, to < 0 || to >= count ? count - 1 : to);
            colorsRuleDragFrom_ = -1;
        });
    list->SetOnKey([this, list](int key, Qt::KeyboardModifiers modifiers, const std::wstring& typed) {
        // CEditListBox's WM_KEYDOWN (F2 edits, Insert a new line, Delete) and WM_CHAR (a character starts the edit)
        if (key == Qt::Key_F2)
            ColorsRuleEdit(std::wstring());
        else if (key == Qt::Key_Insert)
        {
            list->SetCurSel(static_cast<int>(colors_.rules.size())); // OnNew: the empty row
            ColorsLoadRule();
            ColorsRuleEdit(std::wstring());
        }
        else if (key == Qt::Key_Delete)
            ColorsRuleDelete();
        else if ((modifiers & Qt::AltModifier) != 0 && (key == Qt::Key_Up || key == Qt::Key_Down))
            ColorsRuleMove(key == Qt::Key_Up);
        else if (!typed.empty() && typed[0] >= L' ' && (modifiers & (Qt::ControlModifier | Qt::AltModifier)) == 0)
            ColorsRuleEdit(typed);
        else
            return false;
        Repaint();
        return true;
    });
    list->SetOnEndEdit([this, list](int row, const std::wstring* text) {
        // the empty row's text a new rule (CHighlightMasksItem(): every attribute don't care, every colour "Don't
        // change"), another row's its masks
        if (text != nullptr && row >= 0)
        {
            if (row >= static_cast<int>(colors_.rules.size()))
            {
                colors_.rules.push_back(sally::colors::NewRule(*text));
                list->InsertRow(-1);
            }
            else
                colors_.rules[static_cast<size_t>(row)].masks = *text;
        }
        ColorsLoadRule();
    });
    list->SetDoubleClick([this] { ColorsRuleEdit(std::wstring()); });
    header->SetOnButton([this, list](int button) {
        if (FocusedId() != IDC_C_LIST)
            SetFocusToId(IDC_C_LIST);
        if (button == 1) // TLBHDR_MODIFY
            ColorsRuleEdit(std::wstring());
        else if (button == 2) // TLBHDR_NEW
        {
            list->SetCurSel(static_cast<int>(colors_.rules.size()));
            ColorsLoadRule();
            ColorsRuleEdit(std::wstring());
        }
        else if (button == 3) // TLBHDR_DELETE
            ColorsRuleDelete();
        else if (button == 5 || button == 6) // TLBHDR_UP, TLBHDR_DOWN
            ColorsRuleMove(button == 5);
        Repaint();
    });
    for (std::uint32_t id : RuleButtonIds)
        if (auto* button = dynamic_cast<QtDialogPushButton*>(Control(id)))
            button->SetSallyButton(QtDialogPushButton::SallyColorArrow);
    for (int i = 0; i < 5; i++)
        if (QtDialogControl* label = Control(RuleLabels[i]))
            label->SetText(String(catalog_, static_cast<std::uint32_t>(sally::colors::RuleButtonLabels[i])));
    for (std::uint32_t id : {static_cast<std::uint32_t>(IDC_C_LIST), static_cast<std::uint32_t>(IDC_C_LIST_HEADER),
                             1152u /* When name agrees... */, 1153u, 1154u /* the group's title */, 1155u /* the note */})
        if (QtDialogControl* c = Control(id))
            c->SetEnabled(true);
    list->SetCurSel(0);
    colorsRuleLoading_ = false;
    ColorsLoadRule();
}

int QtConfigurationDialog::ColorsRuleSelected() const
{
    const auto* list = dynamic_cast<const QtDialogListBox*>(Control(IDC_C_LIST));
    const int row = list != nullptr ? list->Selected() : -1;
    return row >= 0 && row < static_cast<int>(colors_.rules.size()) ? row : -1;
}

void QtConfigurationDialog::ColorsRuleEdit(const std::wstring& typed)
{
    // OnBeginEdit: the selected rule's masks (the empty row: nothing), all selected; a typed character replaces them
    auto* list = dynamic_cast<QtDialogListBox*>(Control(IDC_C_LIST));
    if (list == nullptr || list->Selected() < 0)
        return;
    const int index = ColorsRuleSelected();
    list->EditRow(index >= 0 ? colors_.rules[static_cast<size_t>(index)].masks : std::wstring());
    if (!typed.empty())
        list->TypeIntoEdit(typed);
}

void QtConfigurationDialog::ColorsRuleDelete()
{
    auto* list = dynamic_cast<QtDialogListBox*>(Control(IDC_C_LIST));
    const int index = ColorsRuleSelected();
    if (list == nullptr || index < 0)
        return;
    ColorsStoreRuleAttributes();
    colors_.rules.erase(colors_.rules.begin() + index);
    colorsRuleShown_ = -1; // the boxes' rule is gone: nothing to keep when the next one loads
    list->DeleteRow(index);
    list->SetCurSel(index);
    ColorsLoadRule();
}

void QtConfigurationDialog::ColorsRuleMove(bool up)
{
    const int index = ColorsRuleSelected();
    ColorsRuleMoveTo(index, up ? index - 1 : index + 1);
}

void QtConfigurationDialog::ColorsRuleMoveTo(int from, int to)
{
    // Alt+Up/Down, the header's Up/Down, a dragged line (CEditListBox's drag list): the rule taken out and put in at
    // 'to', selected there; its boxes kept first (the indexes change under them)
    auto* list = dynamic_cast<QtDialogListBox*>(Control(IDC_C_LIST));
    const int count = static_cast<int>(colors_.rules.size());
    if (list == nullptr || from < 0 || from >= count || to < 0 || to >= count || to == from)
        return;
    ColorsStoreRuleAttributes();
    sally::colors::HighlightRule moved = std::move(colors_.rules[static_cast<size_t>(from)]);
    colors_.rules.erase(colors_.rules.begin() + from);
    colors_.rules.insert(colors_.rules.begin() + to, std::move(moved));
    colorsRuleShown_ = -1;
    list->SetCurSel(to);
    ColorsLoadRule();
    Repaint();
}

void QtConfigurationDialog::ColorsLoadRule()
{
    // LoadMasks and EnableControls: the selected rule's attributes in the three-state boxes (valid: checked when set,
    // unchecked when clear; not valid: don't care) and its five buttons; with no rule (the empty row) both disabled.
    // The rule shown until now keeps its boxes first (StoreMasks on LBN_SELCHANGE: a box's click alone is not
    // reported to the page)
    ColorsStoreRuleAttributes();
    colorsRuleLoading_ = true;
    const int index = ColorsRuleSelected();
    colorsRuleShown_ = index;
    const bool rule = index >= 0;
    for (const auto& [id, bit] : RuleAttributeBoxes)
        if (auto* box = dynamic_cast<QtDialogCheck*>(Control(id)))
        {
            box->SetEnabled(rule);
            int state = BoxDontCare;
            if (rule)
            {
                const sally::colors::HighlightRule& r = colors_.rules[static_cast<size_t>(index)];
                if (r.validAttr & bit)
                    state = (r.attr & bit) ? BoxChecked : BoxUnchecked;
            }
            box->SetCheckState(state);
        }
    for (int i = 0; i < 5; i++)
    {
        if (QtDialogControl* label = Control(RuleLabels[i]))
            label->SetEnabled(rule);
        if (auto* button = dynamic_cast<QtDialogPushButton*>(Control(RuleButtonIds[i])))
        {
            button->SetEnabled(rule);
            if (rule)
            {
                const sally::colors::HighlightRule& r = colors_.rules[static_cast<size_t>(index)];
                const int slot = sally::colors::RuleButtonSlot[i];
                button->SetColorSample(RgbOf(r.colors[static_cast<size_t>(slot)]),
                                       RgbOf(r.colors[static_cast<size_t>(slot + sally::colors::RuleButtons)]));
            }
        }
    }
    colorsRuleLoading_ = false;
    Repaint();
}

void QtConfigurationDialog::ColorsStoreRuleAttributes()
{
    // StoreMasks: a box checked sets the bit, unchecked clears it, don't care leaves it out of the valid ones; into
    // the rule the boxes show
    const int index = colorsRuleShown_;
    if (colorsRuleLoading_ || index < 0 || index >= static_cast<int>(colors_.rules.size()))
        return;
    sally::colors::HighlightRule& r = colors_.rules[static_cast<size_t>(index)];
    for (const auto& [id, bit] : RuleAttributeBoxes)
        if (auto* box = dynamic_cast<QtDialogCheck*>(Control(id)))
        {
            const int state = box->CheckState();
            r.validAttr = state == BoxDontCare ? (r.validAttr & ~bit) : (r.validAttr | bit);
            r.attr = state == BoxChecked ? (r.attr | bit) : (r.attr & ~bit);
        }
}

void QtConfigurationDialog::ColorsRuleButtonMenu(int index)
{
    // a rule's button (:3706-3801): Custom color of text... / Don't change color of text (the Highlighted part's:
    // Automatic color of text), a separator, the background's two; nothing greyed. A command first makes the scheme
    // Custom (to-custom runs for the rule buttons too: question/dlg-sally-cfgpage-colors/1), then Custom opens
    // ChooseColor, Don't change sets the flag (common/ui/HighlightRulesModel.h)
    const QtDialogControl* button = Control(RuleButtonIds[index]);
    const int rule = ColorsRuleSelected();
    if (!openCheckMenu_ || button == nullptr || rule < 0)
        return;
    const sally::colors::RuleButtonMenu m = sally::colors::RuleMenuFor(colors_.rules[static_cast<size_t>(rule)], index);
    const std::uint32_t secondFg = m.automaticWording ? IDS_SETCOLOR_SYSTEM_FG : IDS_SETCOLOR_DEFAULT_FG;
    const std::uint32_t secondBk = m.automaticWording ? IDS_SETCOLOR_SYSTEM_BK : IDS_SETCOLOR_DEFAULT_BK;
    std::vector<CheckRow> rows = {{1, String(catalog_, IDS_SETCOLOR_CUSTOM_FG), !m.dontChangeFg, true},
                                  {2, String(catalog_, secondFg), m.dontChangeFg, true},
                                  {0, std::wstring(), false, true},
                                  {3, String(catalog_, IDS_SETCOLOR_CUSTOM_BK), !m.dontChangeBk, true},
                                  {4, String(catalog_, secondBk), m.dontChangeBk, true}};
    const QRect r(mapToGlobal(button->Rect().topLeft()), button->Rect().size());
    QPointer<QtConfigurationDialog> self(this);
    openCheckMenu_(rows, r, [self, index, rule](unsigned id) {
        if (self == nullptr || id == 0 || self->current_ != PageColors || rule >= static_cast<int>(self->colors_.rules.size()))
            return;
        // a rule's colours are its own: the panels' scheme and custom colours stay as they are
        const auto command = static_cast<sally::colors::ColorCommand>(id);
        sally::colors::HighlightRule& target = self->colors_.rules[static_cast<size_t>(rule)];
        if (command == sally::colors::DontChangeFg || command == sally::colors::DontChangeBk)
        {
            sally::colors::ApplyRule(target, index, command);
            self->ColorsLoadRule();
            return;
        }
        if (!self->chooseColor_)
            return;
        const int slot = sally::colors::RuleButtonSlot[index] +
                         (command == sally::colors::ColorCommand::CustomBk ? sally::colors::RuleButtons : 0);
        self->chooseColor_(RgbOf(target.colors[static_cast<size_t>(slot)]), self->colors_.custom.data(),
                           [self, index, rule, command](SalRgb chosen) {
            if (self == nullptr || rule >= static_cast<int>(self->colors_.rules.size()))
                return;
            const DWORD rgb = static_cast<DWORD>(chosen.R) | (static_cast<DWORD>(chosen.G) << 8) |
                              (static_cast<DWORD>(chosen.B) << 16);
            sally::colors::ApplyRule(self->colors_.rules[static_cast<size_t>(rule)], index, command, rgb);
            if (self->current_ == PageColors)
                self->ColorsLoadRule();
        });
    });
}

void QtConfigurationDialog::MainWindowFromControls()
{
    auto checked = [this](std::uint32_t id, bool& value) {
        if (auto* box = dynamic_cast<QtDialogCheck*>(Control(id)))
            value = box->Checked();
    };
    checked(IDC_STATUSAREA, mainWindow_.statusArea);
    checked(IDC_SPLASHSCREEN, mainWindow_.showSplashScreen);
    checked(IDC_TITLEBAR_PATH, mainWindow_.titleBarShowPath);
    if (auto* mode = dynamic_cast<QtDialogListCombo*>(Control(IDC_TITLEBAR_MODE)))
        mainWindow_.titleBarMode = std::max(0, mode->Selected());
    checked(IDC_TITLEBAR_PREFIX, mainWindow_.useTitleBarPrefix);
    if (const QtDialogControl* prefix = Control(IDC_TITLEBAR_PREFIX_TEXT))
        mainWindow_.titleBarPrefix = prefix->Text();
}

void QtConfigurationDialog::EnableMainWindowControls()
{
    // CCfgPageMainWindow::EnableControls
    const auto* use = dynamic_cast<const QtDialogCheck*>(Control(IDC_TITLEBAR_PREFIX));
    if (QtDialogControl* prefix = Control(IDC_TITLEBAR_PREFIX_TEXT))
        prefix->SetEnabled(ConfigMainWindowPrefixEnabled(use != nullptr && use->Checked()));
    Repaint();
}

// ---- Confirmations -----------------------------------------------------------------------------

void QtConfigurationDialog::ConfirmationsToControls()
{
    // WM_INITDIALOG: the tree (CMyTreeView) with its images - CreateCheckboxImagelist's unchecked and checked
    // boxes (the style's glyph centred in a 16-pixel cell of the window's colour), the warning and question
    // icons - then InitTree, the first question selected, the elastic layout; Transfer
    auto* tree = ReplaceControl<QtDialogTree>(IDC_CNFRM_TREE);
    if (tree == nullptr)
        return;
    tree->SetNested(true);
    tree->SetPlain(true);
    const QtControlColors& c = Painter().Colors();
    if (c.dark) // DarkMode_ApplyListTreeThemeRecursive: the input colours
        tree->SetColors(c.window, c.windowText);
    const SalRgb back = c.window;
    std::vector<QImage> images;
    for (bool checked : {false, true})
    {
        QImage cell(16, 16, QImage::Format_RGB32);
        cell.fill(QColor(c.systemWindow.R, c.systemWindow.G, c.systemWindow.B)); // COLOR_WINDOW
        QtCheckLook look;
        look.checked = checked;
        const QSize glyph = Painter().CheckGlyphSize(look);
        Painter().CheckGlyph(cell, QRect((16 - glyph.width()) / 2, (16 - glyph.height()) / 2, glyph.width(), glyph.height()), look);
        images.push_back(cell);
    }
    for (QtSystemIcon icon : {QtSystemIcon::Exclamation, QtSystemIcon::Question}) // IDI_EXCLAMATION, IDI_QUESTION
    {
        QImage drawn; // LoadIconWithScaleDown (16), ImageList_AddIcon, ImageList_DrawEx over the tree's colour
        if (!QtDrawImageListSystemIcon(icon, 16, back, drawn))
        {
            drawn = QImage(16, 16, QImage::Format_RGB32);
            drawn.fill(QColor(back.R, back.G, back.B));
        }
        images.push_back(drawn);
    }
    tree->SetImages(std::move(images));
    static const std::uint32_t texts[] = {
        IDS_CNFRM_FILEDIRDEL, IDS_CNFRM_NEDIRDEL,   IDS_CNFRM_FILEOVER,        IDS_CNFRM_SHFILEDEL,
        IDS_CNFRM_SHDIRDEL,   IDS_CNFRM_SHFILEOVER, IDS_CNFRM_DIRALREADYEXISTS, IDS_CNFRM_NTFSPRESS,
        IDS_CNFRM_NTFSCRYPT,  IDS_CNFRM_DAD,        IDS_CNFRM_UMDIFFDLG,       IDS_CNFRM_DSTIGNORED,
        IDS_CNFRM_DSTCANIGN,  IDS_CNFRM_CLOSEARCHIVE, IDS_CNFRM_CLOSEFIND,     IDS_CNFRM_STOPFIND,
        IDS_CNFRM_CREATEPATH, IDS_CNFRM_ALWAYSONTOP, IDS_CNFRM_ONSALCLOSE,     IDS_CNFRM_ONSENDEMAIL,
        IDS_CNFRM_ONADDTOARCHIVE, IDS_CNFRM_ONCREATEDIR, IDS_CNFRM_COPYMOVEOPTNS};
    static_assert(sizeof(texts) / sizeof(texts[0]) == ConfigConfirmationCount, "a text per question");
    confirmationItems_.clear();
    int group = -1, groupItem = -1;
    for (size_t i = 0; i < ConfigConfirmationCount; i++)
    {
        const ConfigConfirmationItem& question = ConfigConfirmationItems[i];
        if (question.group != group)
        {
            group = question.group;
            groupItem = tree->InsertItem(String(catalog_, group == 0 ? IDS_CNFRM_CONFIRMON : IDS_CNFRM_SHOWMESSAGE), -1, true);
            tree->SetItemImage(groupItem, group == 0 ? 2 : 3);
        }
        const int item = tree->InsertItem(String(catalog_, texts[i]), groupItem, false);
        const bool on = confirmations_.*question.value;
        tree->SetItemImage(item, on ? 1 : 0, on ? 1 : 0);
        confirmationItems_.push_back(item);
    }
    tree->Select(confirmationSelected_ >= 0 ? confirmationSelected_ : confirmationItems_.front());
    tree->SetOnSelected([this](int item) { confirmationSelected_ = item; });
    // TVN_SELCHANGED by the mouse, NM_CLICK and NM_DBLCLK on the selected item: ChangeSelected
    tree->SetOnItemClick([this](int item) { ConfirmationToggle(item); });
    tree->SetOnChar([this, tree](const std::wstring& typed) {
        if (typed != L" ") // WM_USER_CHAR: Space toggles; the others are not the tree's either (no letter search)
            return true;
        ConfirmationToggle(tree->Selected());
        return true;
    });
    ElasticLayout(IDC_CNFRM_TREE);
}

void QtConfigurationDialog::ConfirmationToggle(int treeItem)
{
    // ChangeSelected: a question's check turned over (a group's row has none)
    auto* tree = dynamic_cast<QtDialogTree*>(Control(IDC_CNFRM_TREE));
    for (size_t i = 0; tree != nullptr && i < confirmationItems_.size(); i++)
        if (confirmationItems_[i] == treeItem)
        {
            bool& on = confirmations_.*ConfigConfirmationItems[i].value;
            on = !on;
            tree->SetItemImage(treeItem, on ? 1 : 0, on ? 1 : 0);
            Repaint();
        }
}

// ---- Hot Paths ---------------------------------------------------------------------------------

void QtConfigurationDialog::ApplyElasticLayout()
{
    // CElasticLayout::LayoutCtrls: the controls below the resized ones' lowest bottom (SplitY) keep their
    // distance from the page's bottom (the envelope of them pinned to it), the resized ones take the rest
    std::vector<QtDialogControl*> grown;
    for (std::uint32_t id : elasticControls_)
        if (QtDialogControl* control = Control(id))
            grown.push_back(control);
    const QtDialogControl* frame = current_ >= 0 ? pages_[static_cast<size_t>(current_)].frame : nullptr;
    if (grown.empty() || frame == nullptr)
        return;
    int split = 0;
    for (const QtDialogControl* control : grown)
        split = std::max(split, control->Rect().bottom() + 1);
    int envelope = 0;
    std::vector<QtDialogControl*> moved;
    for (size_t i = shown_.first; i < shown_.first + shown_.count; i++)
    {
        QtDialogControl* control = ControlAtIndex(i);
        if (std::find(grown.begin(), grown.end(), control) == grown.end() && control->Rect().top() >= split)
        {
            moved.push_back(control);
            envelope = std::max(envelope, control->Rect().bottom() + 1);
        }
    }
    if (moved.empty())
        return;
    const int delta = frame->Rect().bottom() + 1 - envelope;
    if (delta == 0)
        return;
    for (QtDialogControl* control : moved)
        control->SetRect(control->Rect().translated(0, delta));
    for (QtDialogControl* control : grown)
    {
        QRect r = control->Rect();
        r.setHeight(r.height() + delta);
        control->SetRect(r);
    }
    Repaint();
}

void QtConfigurationDialog::HotPathsToControls()
{
    // WM_INITDIALOG: the list (full row select, check boxes; Name and Hot Key), the header above it with
    // Modify, Delete, Up and Down, the browse arrow, the elastic layout; then Transfer
    hotPathLoading_ = true;
    auto* list = ReplaceControl<QtDialogListView>(IDC_HOTPATH_LIST);
    auto* header = ReplaceControl<QtDialogToolbarHeader>(IDC_HOTPATH_HEADER);
    if (list == nullptr || header == nullptr)
        return;
    list->SetNested(true);
    header->SetNested(true);
    std::vector<std::wstring> tips;
    for (std::uint32_t tip : {IDS_EDTLB_MODIFY, IDS_EDTLB_NEW, IDS_EDTLB_DELETE, IDS_EDTLB_SORT, IDS_EDTLB_UP, IDS_EDTLB_DOWN})
        tips.push_back(String(catalog_, tip));
    header->Align(list->Rect(), ConfigHeaderModify | ConfigHeaderDelete | ConfigHeaderUp | ConfigHeaderDown, tips);
    ElasticLayout(IDC_HOTPATH_LIST);
    list->SetFullRowSelect(true);
    list->SetCheckBoxes(true);
    list->SetEnterToOwner(false); // Enter is the dialog's (OK)
    list->InsertColumn(String(catalog_, IDS_HOTPATH_NAME), false);
    list->InsertColumn(String(catalog_, IDS_HOTPATH_HOTKEY), false);
    list->SetColumnWidth(0, 1);
    list->SetColumnWidth(1, 1);
    const std::wstring ctrl = String(catalog_, IDS_CTRL);
    list->SetDisplayInfo(
        [this, ctrl](int item, int column) {
            if (item < 0 || item >= HotPathsCount)
                return std::wstring();
            return column == 0 ? hotPaths_.items[static_cast<size_t>(item)].name : ConfigHotPathKeyText(ctrl, item);
        },
        nullptr);
    list->SetItemCount(HotPathsCount);
    for (int i = 0; i < HotPathsCount; i++)
        list->SetItemChecked(i, hotPaths_.items[static_cast<size_t>(i)].visible);
    // the Name column the client's width, Hot Key the rest (LVSCW_AUTOSIZE_USEHEADER of the last column),
    // then Name the client less it
    const int client = list->RowsWidth();
    list->SetColumnWidth(0, client);
    list->SetColumnWidth(1, -2);
    list->SetColumnWidth(0, client - list->ColumnWidth(1));
    list->SetItemState(hotPathSelected_, true, true);
    if (auto* browse = dynamic_cast<QtDialogPushButton*>(Control(IDC_HOTPATH_BROWSE)))
        browse->SetSallyButton(QtDialogPushButton::SallyRightArrow); // ChangeToArrowButton
    if (auto* autoConfig = dynamic_cast<QtDialogCheck*>(Control(IDC_HOTPATH_AUTOCONFIG)))
        autoConfig->SetChecked(hotPaths_.autoConfig);
    list->SetOnChanged([this, list] {
        // LVN_ITEMCHANGED: a newly selected slot's path loaded, the header's buttons
        if (hotPathLoading_)
            return;
        int selected = -1;
        for (int i = 0; i < list->ItemCount(); i++)
            if (list->Selected(i))
                selected = i;
        if (selected >= 0 && selected != hotPathSelected_)
        {
            hotPathSelected_ = selected;
            HotPathLoadControls();
        }
        HotPathEnableHeader();
    });
    list->SetOnChecked([this](int item, bool checked) { hotPaths_.items[static_cast<size_t>(item)].visible = checked; });
    list->SetOnBeginLabelEdit([this](int) {
        hotPathLabelEdit_ = true;
        HotPathEnableHeader();
    });
    list->SetOnEndLabelEdit([this](int item, const std::wstring* text) {
        // LVN_ENDLABELEDIT: the name cleaned, an empty one clearing the path
        hotPathLabelEdit_ = false;
        if (text != nullptr)
        {
            ConfigHotPathRename(hotPaths_, item, *text);
            hotPathsDirty_ = true;
            HotPathLoadControls();
        }
        HotPathEnableHeader();
    });
    list->SetOnKeyDown([this, list](int key, Qt::KeyboardModifiers modifiers) {
        // LVN_KEYDOWN: F2 edits the name, Delete clears the slot, Alt+Up and Alt+Down move it, Insert edits
        const int index = hotPathSelected_;
        if (key == Qt::Key_F2)
        {
            list->EditLabel(index);
            return true;
        }
        if (key == Qt::Key_Delete)
        {
            ConfigHotPathClear(hotPaths_, index);
            HotPathLoadControls();
            HotPathEnableHeader();
            Repaint();
            return true;
        }
        if ((modifiers & Qt::AltModifier) != 0 && (key == Qt::Key_Up || key == Qt::Key_Down))
        {
            HotPathMove(key == Qt::Key_Up);
            return true;
        }
        if (key == Qt::Key_Insert && !hotPathLabelEdit_)
        {
            list->EditLabel(index);
            return true;
        }
        return false;
    });
    list->SetOnChar([this, list](const std::wstring& typed) {
        // WM_USER_CHAR: a character starts editing the name with it
        if (hotPathLabelEdit_)
            return false;
        list->EditLabel(hotPathSelected_);
        list->TypeIntoEdit(typed);
        return true;
    });
    list->SetOnDoubleClick([this, list](int) { list->EditLabel(hotPathSelected_); }); // CMyListView's WM_LBUTTONDBLCLK
    header->SetOnButton([this, list](int button) {
        // the header's commands: the focus to the list first
        if (FocusedId() != IDC_HOTPATH_LIST)
            SetFocusToId(IDC_HOTPATH_LIST);
        if (button == 1) // TLBHDR_MODIFY
            list->EditLabel(hotPathSelected_);
        else if (button == 3) // TLBHDR_DELETE
        {
            ConfigHotPathClear(hotPaths_, hotPathSelected_);
            HotPathLoadControls();
            HotPathEnableHeader();
        }
        else if (button == 5 || button == 6) // TLBHDR_UP, TLBHDR_DOWN
            HotPathMove(button == 5);
        Repaint();
    });
    hotPathLoading_ = false;
    HotPathLoadControls();
    HotPathEnableHeader();
    if (hotPathEditMode_)
    {
        // WM_PAINT's "horrible mess": once the dialog shows, the list focused and the slot's name in edit
        hotPathEditMode_ = false;
        QPointer<QtConfigurationDialog> self(this);
        QTimer::singleShot(0, this, [self] {
            if (self == nullptr || self->current_ != PageHotPaths)
                return;
            self->SetFocusToId(IDC_HOTPATH_LIST);
            if (auto* shown = dynamic_cast<QtDialogListView*>(self->Control(IDC_HOTPATH_LIST)))
                shown->EditLabel(self->hotPathSelected_);
        });
    }
}

void QtConfigurationDialog::HotPathsFromControls()
{
    if (auto* list = dynamic_cast<QtDialogListView*>(Control(IDC_HOTPATH_LIST)); list != nullptr && list->Editing())
        list->EndLabelEdit(true);
    if (const auto* autoConfig = dynamic_cast<const QtDialogCheck*>(Control(IDC_HOTPATH_AUTOCONFIG)))
        hotPaths_.autoConfig = autoConfig->Checked();
}

void QtConfigurationDialog::HotPathLoadControls()
{
    // LoadControls: the selected slot's path into Path; EnableControls: Path and its button for a named slot
    hotPathLoading_ = true;
    const int index = hotPathSelected_;
    if (auto* path = dynamic_cast<QtDialogEdit*>(Control(IDC_HOTPATH_PATH)))
        path->SetText(index >= 0 && index < HotPathsCount ? hotPaths_.items[static_cast<size_t>(index)].path : std::wstring());
    hotPathLoading_ = false;
    const bool enabled = ConfigHotPathPathEnabled(hotPaths_, index);
    for (std::uint32_t id : {IDC_HOTPATH_PATH, IDC_HOTPATH_BROWSE})
        if (QtDialogControl* control = Control(id))
            control->SetEnabled(enabled);
    Repaint();
}

void QtConfigurationDialog::HotPathEnableHeader()
{
    if (auto* header = dynamic_cast<QtDialogToolbarHeader*>(Control(IDC_HOTPATH_HEADER)))
        header->EnableButtons(ConfigHotPathHeaderMask(hotPathLabelEdit_, hotPathSelected_));
}

void QtConfigurationDialog::HotPathMove(bool up)
{
    // OnMove: the slot swapped with its neighbour (its check with it), the selection following it
    auto* list = dynamic_cast<QtDialogListView*>(Control(IDC_HOTPATH_LIST));
    if (list == nullptr)
        return;
    const int from = hotPathSelected_;
    const int to = ConfigHotPathMove(hotPaths_, from, up);
    if (to != from)
    {
        hotPathLoading_ = true;
        list->SetItemChecked(from, hotPaths_.items[static_cast<size_t>(from)].visible);
        list->SetItemChecked(to, hotPaths_.items[static_cast<size_t>(to)].visible);
        list->SetItemState(-1, false, false);
        list->SetItemState(to, true, true);
        hotPathLoading_ = false;
        hotPathSelected_ = to;
        HotPathLoadControls();
    }
    HotPathEnableHeader();
}

void QtConfigurationDialog::PathBrowseMenu(std::uint32_t buttonId, std::uint32_t editId)
{
    // TrackExecuteMenu(HotPathItems / CommandExecutes): Browse... replaces the path, the directories' variables replace the
    // selection, an environment variable's brackets with the caret between them
    const QtDialogControl* button = Control(buttonId);
    if (!openMenu_ || button == nullptr)
        return;
    std::vector<std::pair<unsigned, std::wstring>> rows = {
        {1, String(catalog_, IDS_EXECUTE_BROWSE)}, {0, std::wstring()},
        {2, String(catalog_, IDS_EXECUTE_WINDIR)}, {3, String(catalog_, IDS_EXECUTE_SYSDIR)},
        {4, String(catalog_, IDS_EXECUTE_SALDIR)}, {0, std::wstring()},
        {5, String(catalog_, IDS_EXECUTE_ENV)}};
    const QRect global(mapToGlobal(button->Rect().topLeft()), button->Rect().size());
    QPointer<QtConfigurationDialog> self(this);
    const auto* list = dynamic_cast<QtDialogListBox*>(Control(IDC_P3_LIST));
    const int row = list ? list->Selected() : -1;
    const auto current = [self, page = current_, row]()
    {
        if (!self || self->current_ != page)
            return false;
        if (page == PageHotPaths)
            return true;
        const auto* active = dynamic_cast<QtDialogListBox*>(self->Control(IDC_P3_LIST));
        return active && active->Selected() == row;
    };
    openMenu_(rows, global, [self, current, editId](unsigned chosen)
              {
        if (!current() || chosen == 0 || chosen > 5)
            return;
        auto* path = dynamic_cast<QtDialogEdit*>(self->Control(editId));
        if (path == nullptr)
            return;
        if (chosen == 1)
        {
            const auto replace = [self, current, editId](const std::wstring& selected) {
                auto* edit = current() ? dynamic_cast<QtDialogEdit*>(self->Control(editId)) : nullptr;
                if (edit == nullptr)
                    return;
                edit->SetText(HotPathLiteralExpression(selected));
                self->EditUpdated(editId);
                self->SetFocusToId(editId);
                self->Repaint();
            };
            if (self->current_ == PageHotPaths && self->browseFolder_)
                self->browseFolder_(path->Text(), IDS_BROWSEDIRECTORY_TITLE, IDS_BROWSEDIRECTORY_TEXT, replace);
            else if (self->current_ == PageArchiveLocations && self->browseFile_)
                self->browseFile_(path->Text(), replace);
            return;
        }
        static const wchar_t* const inserted[] = {L"", L"", L"$(WinDir)", L"$(SysDir)", L"$(SalDir)", L"$[]"};
        path->ReplaceSelection(inserted[chosen], chosen == 5 ? 1 : 0);
        const int caret = path->SelectionEnd();
        self->EditUpdated(editId);
        self->SetFocusToId(editId);
        path->SetEditSelection(caret, caret); // SetFocus selects nothing: between the brackets
        self->Repaint(); });
}

void QtConfigurationDialog::ExecuteMenu(std::uint32_t buttonId)
{
    // TrackExecuteMenu of the User Menu, Viewers and Editors pages: the arrow's rows at its right top; a variable takes the
    // place of the edit's selection, a browsed file that of the whole text, its $ doubled (EIF_BROWSE_TEMPLATE)
    const QtDialogControl* button = Control(buttonId);
    if (!openRows_ || button == nullptr)
        return;
    const bool userMenu = current_ == PageUserMenu;
    const std::uint32_t editId = buttonId == IDC_INFOLINEBROWSE ? IDC_INFOLINECONTENT
                                 : buttonId == IDB_BROWSECOMMAND ? IDE_COMMAND : buttonId == IDB_BROWSEARGUMENTS ? IDE_ARGUMENTS : IDE_INITDIR;
    auto items = std::make_shared<std::vector<QtExecuteItem>>(buttonId == IDC_INFOLINEBROWSE      ? InfoLineExecuteItems()
                                                              : buttonId == IDB_BROWSECOMMAND   ? CommandExecuteItems()
                                                              : buttonId == IDB_BROWSEARGUMENTS ? ArgumentsExecuteItems(userMenu)
                                                                                                : InitDirExecuteItems());
    std::vector<QtMenuPopupRow> rows;
    std::vector<QtMenuPopupRow>* into = &rows;
    for (size_t i = 0; i < items->size(); i++)
    {
        const QtExecuteItem& item = (*items)[i];
        if (item.kind == QtExecuteKind::SubmenuEnd)
        {
            into = &rows;
            continue;
        }
        QtMenuPopupRow row;
        row.separator = item.kind == QtExecuteKind::Separator;
        row.submenu = item.kind == QtExecuteKind::Submenu;
        if (!row.separator && !row.submenu)
            row.id = static_cast<unsigned>(i + 1);
        if (!row.separator)
            row.text = String(catalog_, item.name);
        into->push_back(row);
        if (row.submenu)
            into = &rows.back().children;
    }
    const QRect global(mapToGlobal(button->Rect().topLeft()), button->Rect().size());
    QPointer<QtConfigurationDialog> self(this);
    const auto chosenRow = [](const QtConfigurationDialog* dialog) {
        return dialog->current_ == PageAppearance ? 0
               : dialog->current_ == PageUserMenu ? dialog->UserMenuSelected()
                                                  : dialog->AssociationSelected();
    };
    const auto edit = [self, editId, chosenRow, page = current_, row = chosenRow(this)]() -> QtDialogEdit* {
        return self && self->current_ == page && chosenRow(self) == row ? dynamic_cast<QtDialogEdit*>(self->Control(editId)) : nullptr;
    };
    const auto done = [self, editId] {
        self->EditUpdated(editId);
        self->SetFocusToId(editId);
        self->Repaint();
    };
    openRows_(rows, global, [self, items, edit, done](unsigned chosen) {
        QtDialogEdit* target = edit();
        if (target == nullptr || chosen == 0 || chosen > items->size())
            return;
        const QtExecuteItem& item = (*items)[chosen - 1];
        if (item.kind == QtExecuteKind::Browse)
        {
            if (self->browseFile_)
                self->browseFile_(target->Text(), [edit, done](const std::wstring& file) {
                    if (QtDialogEdit* field = edit())
                    {
                        field->SetText(HotPathLiteralExpression(file));
                        done();
                    }
                });
            return;
        }
        target->ReplaceSelection(item.text, item.back);
        const int caret = target->SelectionEnd();
        done();
        target->SetEditSelection(caret, caret); // SetFocus selects nothing: the next one goes after this one
    });
}

// ---- the edit lists ------------------------------------------------------------------------------

void QtConfigurationDialog::WireEditList(QtDialogListBox& list, QtDialogToolbarHeader& header, EditList commands)
{
    const auto c = std::make_shared<const EditList>(std::move(commands));
    QtDialogListBox* box = &list;
    const auto edit = [c, box](const std::wstring& typed) {
        // OnBeginEdit: the row's text selected whole, a typed character replacing it
        const int row = box->Selected();
        if (row < 0 || !c->modify(row))
            return;
        box->EditRow(row < c->count() ? c->text(row) : std::wstring());
        if (!typed.empty())
            box->TypeIntoEdit(typed);
    };
    const auto begin = [c, box, edit] { // OnNew: the empty row
        box->SetCurSel(c->count());
        c->select(box->Selected());
        edit(std::wstring());
    };
    const auto move = [c, box](bool up) {
        const int row = box->Selected(), to = up ? row - 1 : row + 1;
        if (row >= 0 && row < c->count() && to >= 0 && to < c->count())
            c->move(to);
    };
    list.SetOnKey([this, c, edit, begin, move](int key, Qt::KeyboardModifiers modifiers, const std::wstring& typed) {
        if (key == Qt::Key_F2)
            edit(std::wstring());
        else if (key == Qt::Key_Insert)
            begin();
        else if (key == Qt::Key_Delete)
            c->remove();
        else if ((modifiers & Qt::AltModifier) != 0 && (key == Qt::Key_Up || key == Qt::Key_Down))
            move(key == Qt::Key_Up);
        else if (!typed.empty() && typed[0] >= L' ' && (modifiers & (Qt::ControlModifier | Qt::AltModifier)) == 0)
            edit(typed);
        else
            return false;
        Repaint();
        return true;
    });
    list.SetOnEndEdit([c, box](int row, const std::wstring* text) {
        if (text != nullptr && row >= 0)
        {
            const bool added = row >= c->count();
            c->store(added ? c->count() : row, *text);
            if (added)
                box->InsertRow(-1); // the empty row again
        }
        c->select(row);
    });
    list.SetDoubleClick([edit] { edit(std::wstring()); });
    const auto from = std::make_shared<int>(-1);
    list.SetDragList(
        [c, from](int row) {
            *from = row >= 0 && row < c->count() ? row : -1;
            return *from >= 0;
        },
        [](const QPoint&) {},
        [this, c, box, from](const QPoint&) {
            const int to = box->DropRow() < 0 || box->DropRow() >= c->count() ? c->count() - 1 : box->DropRow();
            if (*from >= 0 && *from == box->Selected() && to != *from) // the same row: a plain click
                c->move(to);
            *from = -1;
            Repaint();
        });
    header.SetOnButton([this, c, edit, begin, move](int button) {
        if (FocusedId() != c->id)
            SetFocusToId(c->id);
        if (button == 1) // TLBHDR_MODIFY
            edit(std::wstring());
        else if (button == 2) // TLBHDR_NEW
            begin();
        else if (button == 3) // TLBHDR_DELETE
            c->remove();
        else if (button == 5 || button == 6) // TLBHDR_UP, TLBHDR_DOWN
            move(button == 5);
        Repaint();
    });
}

// ---- User Menu -----------------------------------------------------------------------------------

int QtConfigurationDialog::UserMenuSelected() const
{
    const auto* list = dynamic_cast<const QtDialogListBox*>(Control(IDL_MENUITEMS));
    const int row = list != nullptr ? list->Selected() : -1;
    return row >= 0 && row < static_cast<int>(userMenu_.size()) ? row : -1;
}

void QtConfigurationDialog::UserMenuToControls()
{
    // WM_INITDIALOG: the edit list box (CEditListBox: the items and the empty row after them, each with its
    // icon), its header over "Menu Contents:" (Modify, New, Delete, Up, Down), the browse arrows, the elastic
    // layout; then Transfer: the first item selected, LoadControls, EnableButtons
    userMenuLoading_ = true;
    auto* list = ReplaceControl<QtDialogListBox>(IDL_MENUITEMS);
    auto* header = ReplaceControl<QtDialogToolbarHeader>(IDS_USHEADER);
    if (list == nullptr || header == nullptr)
        return;
    list->SetNested(true);
    header->SetNested(true);
    std::vector<std::wstring> tips;
    for (std::uint32_t tip : {IDS_EDTLB_MODIFY, IDS_EDTLB_NEW, IDS_EDTLB_DELETE, IDS_EDTLB_SORT, IDS_EDTLB_UP, IDS_EDTLB_DOWN})
        tips.push_back(String(catalog_, tip));
    header->Align(list->Rect(), ConfigHeaderModify | ConfigHeaderNew | ConfigHeaderDelete | ConfigHeaderUp | ConfigHeaderDown, tips);
    ElasticLayout(IDL_MENUITEMS);
    // the rows: the larger of the small icon and the font, and 2 (CEditListBox's WM_MEASUREITEM)
    list->SetItemHeight(std::max(Text().Metrics().height, 16) + 2);
    list->SetBackground(Painter().Colors().window);
    list->ResetContent();
    for (size_t i = 0; i <= userMenu_.size(); i++)
        list->InsertRow(-1);
    list->SetDrawRow([this](QImage& image, const QRect& r, int row, bool selected, bool focused) {
        UserMenuDrawRow(image, r, row, selected, selected && focused);
    });
    list->SetRowName([this](int row) {
        return row < 0 || row >= static_cast<int>(userMenu_.size()) ? std::wstring()
               : userMenu_[static_cast<size_t>(row)].type == UserMenuItemType::Separator
                   ? String(catalog_, IDS_SEPARATOR)
                   : userMenu_[static_cast<size_t>(row)].name;
    });
    list->SetSelChange([this](int row) {
        // LBN_SELCHANGE: OnSelChanged, LoadControls, EnableButtons
        userMenuRow_ = row;
        UserMenuLoadControls();
        UserMenuEnableButtons();
    });
    EditList commands;
    commands.id = IDL_MENUITEMS;
    commands.count = [this] { return static_cast<int>(userMenu_.size()); };
    commands.text = [this](int row) { return userMenu_[static_cast<size_t>(row)].name; };
    commands.store = [this](int row, const std::wstring& text) {
        if (row >= static_cast<int>(userMenu_.size()))
            userMenu_.push_back(ConfigNewUserMenuItem(text));
        else
            userMenu_[static_cast<size_t>(row)].name = text;
        userMenuChanged_ = true;
    };
    commands.select = [this](int row) {
        userMenuRow_ = row;
        UserMenuLoadControls();
        UserMenuEnableButtons();
    };
    commands.modify = [this](int row) { return ConfigUserMenuCommandsAt(userMenu_, row).modify; };
    commands.remove = [this] { UserMenuDelete(); };
    commands.move = [this](int to) { UserMenuMove(to < UserMenuSelected()); }; // one place for a dragged row too (MoveItem)
    WireEditList(*list, *header, std::move(commands));
    list->SetEditInset(16 + 2);
    for (std::uint32_t id : {IDB_BROWSECOMMAND, IDB_BROWSEARGUMENTS, IDB_BROWSEINITDIR})
        if (auto* browse = dynamic_cast<QtDialogPushButton*>(Control(id)))
            browse->SetSallyButton(QtDialogPushButton::SallyRightArrow); // ChangeToArrowButton
    UserMenuFitRuleTitle();
    if (auto* edit = dynamic_cast<QtDialogEdit*>(Control(IDE_UM_SHOWWHEN_FILE)))
        edit->SetCue(String(catalog_, IDS_UM_FILEMASK_CUE));
    if (auto* edit = dynamic_cast<QtDialogEdit*>(Control(IDE_UM_SHOWWHEN_FOLDER)))
        edit->SetCue(String(catalog_, IDS_UM_FOLDERMASK_CUE));
    if (userMenuRow_ < 0 || userMenuRow_ > static_cast<int>(userMenu_.size()))
        userMenuRow_ = 0;
    list->SetCurSel(userMenuRow_);
    userMenuLoading_ = false;
    UserMenuLoadControls();
    UserMenuEnableButtons();
}

void QtConfigurationDialog::UserMenuFromControls()
{
    UserMenuStoreControls();
}

std::wstring QtConfigurationDialog::UserMenuRuleNote(int row) const
{
    return ConfigUserMenuRuleSummary(userMenu_, row, String(catalog_, IDS_UM_SHOWWHEN_FILE_HINT), String(catalog_, IDS_UM_SHOWWHEN_FOLDER_HINT));
}

void QtConfigurationDialog::UserMenuFitRuleTitle()
{
    // the check box sits on the group's frame as its title: only as wide as its text, so the frame shows after it
    QtDialogControl* check = Control(IDC_UM_SHOWWHEN);
    const QtDialogControl* group = Control(IDC_UM_SHOWWHEN_GROUP);
    if (check == nullptr || group == nullptr)
        return;
    const auto units = DialogUnitsToPixels({0, 0, 14, 4}, BaseUnits()); // the box with its gap, and spare room
    const QRect box = check->Rect(), frame = group->Rect();
    const int width = std::min(Text().TextWidth(check->Text()) + static_cast<int>(units.cx + units.cy),
                               frame.right() + 1 - box.left() - static_cast<int>(units.cy));
    check->SetRect(QRect(box.topLeft(), QSize(width, box.height())));
}

void QtConfigurationDialog::UserMenuDrawRow(QImage& image, const QRect& r, int row, bool selected, bool focused) const
{
    // CEditListBox's WM_DRAWITEM: the fill (the highlight when selected; the dark theme's inactive selection while
    // the list has no focus), the item's name after the icon's place, vertically centred
    const QtControlColors& c = Painter().Colors();
    const SalRgb highlight = c.dark ? DialogDarkHighlight : c.highlight;
    const SalRgb highlightText = c.dark ? SalRgb{255, 255, 255} : c.highlightText;
    const SalRgb back = selected ? (focused || !c.dark ? highlight : DialogDarkInactiveSelection) : c.window;
    QPainter(&image).fillRect(r, QColor(back.R, back.G, back.B));
    if (row < 0 || row >= static_cast<int>(userMenu_.size()))
        return;
    const UserMenuItemValue& item = userMenu_[static_cast<size_t>(row)];
    const std::wstring text = item.type == UserMenuItemType::Separator ? String(catalog_, IDS_SEPARATOR) : item.name;
    const SalRgb ink = selected && (focused || !c.dark) ? highlightText : c.windowText;
    const int imageWidth = 16 + 5;
    std::wstring iconFile;
    int iconIndex = 0;
    SalIconPixels ownIcon;
    if (item.type == UserMenuItemType::Item && SplitUserMenuIcon(item.icon, iconFile, iconIndex) &&
        QtFileOwnIcon(iconFile, iconIndex, 16, ownIcon))
        QPainter(&image).drawImage(QPoint(r.left() + 1, r.top() + (r.height() - 16) / 2), QtIconPicture(ownIcon));
    QRect textRect(r.left() + imageWidth, r.top(), std::max(0, r.width() - imageWidth), r.height());
    const int textY = textRect.height() / 2 - Text().Metrics().height / 2;
    const auto measure = [this](const std::wstring& part) { return Text().PlainWidth(part); };
    const auto plain = [&measure](std::wstring part, int width) { // DT_NOPREFIX | DT_END_ELLIPSIS
        if (measure(part) <= width)
            return part;
        while (!part.empty() && measure(part + L"...") > width)
            part.pop_back();
        return part + L"...";
    };
    std::wstring name = text;
    if (const std::wstring rule = UserMenuRuleNote(row); !rule.empty())
    {
        // the rule's note at the row's right end, at most half the row, so the name stays readable; 4 pixels of
        // margin on each side of both (DRAWTEXTPARAMS)
        constexpr int margin = 4;
        const int half = (r.width() - 16) / 2;
        const int noteWidth = std::min(measure(rule) + 2 * margin, half);
        const std::wstring note = plain(rule, noteWidth - 2 * margin);
        const SalRgb noteInk = selected && (focused || !c.dark) ? ink : c.grayText;
        const QRect noteRect(r.right() + 1 - noteWidth, r.top(), noteWidth, r.height());
        QImage cell = CopyLogicalRect(image, noteRect);
        Text().DrawPlain(cell, noteWidth - margin - measure(note), textY, note, QColor(noteInk.R, noteInk.G, noteInk.B));
        QPainter(&image).drawImage(noteRect.topLeft(), cell);
        textRect.setRight(noteRect.left() - 1);
        name = plain(text, textRect.width() - margin);
    }
    if (textRect.width() > 0 && !text.empty())
    {
        QImage cell = CopyLogicalRect(image, textRect);
        Text().Draw(cell, 0, textY, name, QColor(ink.R, ink.G, ink.B), false);
        QPainter(&image).drawImage(textRect.topLeft(), cell);
    }
}

void QtConfigurationDialog::UserMenuLoadControls()
{
    // LoadControls: the item's fields (empty for the empty row), the arguments and the directory selected whole
    userMenuLoading_ = true;
    const int index = UserMenuSelected();
    const UserMenuItemValue* item = index >= 0 ? &userMenu_[static_cast<size_t>(index)] : nullptr;
    auto check = [this](std::uint32_t id, bool on) {
        if (auto* box = dynamic_cast<QtDialogCheck*>(Control(id)))
            box->SetChecked(on);
    };
    check(IDC_UM_SUBMENU, item != nullptr && item->type == UserMenuItemType::SubmenuBegin);
    check(IDC_UM_SEPARATOR, item != nullptr && item->type == UserMenuItemType::Separator);
    auto text = [this](std::uint32_t id, const std::wstring& value, bool selectAll) {
        if (auto* edit = dynamic_cast<QtDialogEdit*>(Control(id)))
        {
            edit->SetText(value);
            if (selectAll)
                edit->SetEditSelection(0, -1);
        }
    };
    text(IDE_COMMAND, item != nullptr ? item->command : std::wstring(), false);
    text(IDE_ARGUMENTS, item != nullptr ? item->arguments : std::wstring(), true);
    text(IDE_INITDIR, item != nullptr ? item->initDir : std::wstring(), true);
    check(IDC_OUTPUTWND, item != nullptr && item->useWindow);
    check(IDC_THROUGHSHELL, item != nullptr && item->throughShell);
    check(IDC_CLOSESHELL, item != nullptr && item->closeShell);
    check(IDC_UM_TOOLBAR, item != nullptr && item->showInToolbar);
    check(IDC_UM_SHOWWHEN, item != nullptr && item->showWhenEnabled);
    text(IDE_UM_SHOWWHEN_FILE, item != nullptr ? item->showWhenFile : std::wstring(), false);
    text(IDE_UM_SHOWWHEN_FOLDER, item != nullptr ? item->showWhenFolder : std::wstring(), false);
    userMenuLoading_ = false;
    Repaint();
}

void QtConfigurationDialog::UserMenuChangeIcon()
{
    // IDB_UM_CHANGEICON: the item's own icon, else its program's file; OK keeps "file,index"
    const int index = UserMenuSelected();
    if (index < 0 || QtChangeIconDialog::Template(catalog_) == nullptr)
        return;
    const UserMenuItemValue& item = userMenu_[static_cast<size_t>(index)];
    std::wstring file;
    int icon = 0;
    if (!SplitUserMenuIcon(item.icon, file, icon) && !item.command.empty())
    {
        sally::usermenu::Environment environment = QtPlatformUserMenuEnvironment();
        sally::unicode::WideVarError error;
        if (!sally::usermenu::ExpandCommandText(environment, item.command, file, false, {}, error))
        {
            std::wstring text = String(catalog_, sally::usermenu::ErrorTextId(error.Kind));
            if (const size_t at = text.find(L"%s"); at != std::wstring::npos)
                text.replace(at, 2, error.Argument);
            QtMessageBox::Start(String(catalog_, IDS_ERRORTITLE), text, QtSystemIcon::Exclamation, Painter(), this);
            return;
        }
        while (file.length() > 2 && file.front() == L'"' && file.back() == L'"')
            file = file.substr(1, file.length() - 2);
    }
    auto* dialog = new QtChangeIconDialog(catalog_, file, icon, browseIcon_, Painter(), this);
    QPointer<QtConfigurationDialog> self(this);
    dialog->Open([self, dialog, index](int result) {
        dialog->deleteLater();
        if (!self || result != 1 || self->current_ != PageUserMenu || self->UserMenuSelected() != index)
            return;
        UserMenuItemValue& changed = self->userMenu_[static_cast<size_t>(index)];
        const std::wstring own = dialog->File() + L"," + std::to_wstring(dialog->Index());
        if (changed.icon != own)
        {
            changed.icon = own;
            self->userMenuChanged_ = true;
        }
        self->Repaint();
    });
}

void QtConfigurationDialog::UserMenuStoreControls()
{
    // StoreControls: the fields into the selected item, its type from the two boxes
    const int index = UserMenuSelected();
    if (userMenuLoading_ || index < 0)
        return;
    UserMenuItemValue& item = userMenu_[static_cast<size_t>(index)];
    const UserMenuItemValue before = item;
    auto checked = [this](std::uint32_t id) {
        const auto* box = dynamic_cast<const QtDialogCheck*>(Control(id));
        return box != nullptr && box->Checked();
    };
    if (const QtDialogControl* edit = Control(IDE_COMMAND))
        item.command = edit->Text();
    if (const QtDialogControl* edit = Control(IDE_ARGUMENTS))
        item.arguments = edit->Text();
    if (const QtDialogControl* edit = Control(IDE_INITDIR))
        item.initDir = edit->Text();
    if (item.type != UserMenuItemType::SubmenuEnd)
        item.type = checked(IDC_UM_SUBMENU)     ? UserMenuItemType::SubmenuBegin
                    : checked(IDC_UM_SEPARATOR) ? UserMenuItemType::Separator
                                                : UserMenuItemType::Item;
    item.useWindow = checked(IDC_OUTPUTWND);
    item.throughShell = checked(IDC_THROUGHSHELL);
    item.closeShell = checked(IDC_CLOSESHELL);
    item.showInToolbar = checked(IDC_UM_TOOLBAR);
    item.showWhenEnabled = checked(IDC_UM_SHOWWHEN);
    if (const QtDialogControl* edit = Control(IDE_UM_SHOWWHEN_FILE))
        item.showWhenFile = edit->Text();
    if (const QtDialogControl* edit = Control(IDE_UM_SHOWWHEN_FOLDER))
        item.showWhenFolder = edit->Text();
    const bool ruleChanged = item.showWhenEnabled != before.showWhenEnabled || item.showWhenFile != before.showWhenFile ||
                             item.showWhenFolder != before.showWhenFolder;
    if (ruleChanged)
        Repaint(); // the row's note
    if (ruleChanged || item.command != before.command || item.arguments != before.arguments || item.initDir != before.initDir ||
        item.type != before.type || item.useWindow != before.useWindow || item.throughShell != before.throughShell ||
        item.closeShell != before.closeShell || item.showInToolbar != before.showInToolbar)
        userMenuChanged_ = true;
}

void QtConfigurationDialog::UserMenuEnableButtons()
{
    // EnableButtons: a real item (not the empty row, not a submenu's end) enables the fields; a separator or a
    // submenu has no command; the shell's boxes follow Execute Through Shell and Open Shell Window; a disabled
    // edit or box is cleared
    const bool oldLoading = userMenuLoading_;
    userMenuLoading_ = true;
    const int index = UserMenuSelected();
    const bool valid = index >= 0 && userMenu_[static_cast<size_t>(index)].type != UserMenuItemType::SubmenuEnd;
    auto checked = [this](std::uint32_t id) {
        const auto* box = dynamic_cast<const QtDialogCheck*>(Control(id));
        return box != nullptr && box->Checked();
    };
    auto enable = [this](std::uint32_t id, bool on, bool clear) {
        QtDialogControl* control = Control(id);
        if (control == nullptr)
            return;
        control->SetEnabled(on);
        if (!on && clear)
        {
            if (auto* box = dynamic_cast<QtDialogCheck*>(control))
                box->SetChecked(false);
            else if (dynamic_cast<QtDialogEdit*>(control) != nullptr)
                control->SetText(std::wstring());
        }
    };
    const bool separator = checked(IDC_UM_SEPARATOR);
    const bool submenu = checked(IDC_UM_SUBMENU);
    enable(IDC_UM_SUBMENU, valid && !separator, true);
    enable(IDC_UM_SEPARATOR, valid && !submenu, true);
    const bool command = valid && !separator && !submenu;
    enable(IDB_UM_CHANGEICON, command, false);
    enable(IDE_COMMAND, command, true);
    enable(IDE_ARGUMENTS, command, true);
    enable(IDE_INITDIR, command, true);
    enable(IDB_BROWSECOMMAND, command, false);
    enable(IDB_BROWSEARGUMENTS, command, false);
    enable(IDB_BROWSEINITDIR, command, false);
    enable(IDC_THROUGHSHELL, command, true);
    const bool throughShell = checked(IDC_THROUGHSHELL);
    enable(IDC_OUTPUTWND, command && throughShell, true);
    const bool openShell = checked(IDC_OUTPUTWND);
    enable(IDC_CLOSESHELL, command && throughShell && openShell, true);
    enable(IDC_UM_TOOLBAR, valid, false);
    // the rule's text stays in its fields while they are disabled
    const bool canRule = valid && !separator && ConfigUserMenuCanHaveRule(userMenu_, index);
    const bool ruleOn = canRule && checked(IDC_UM_SHOWWHEN);
    enable(IDC_UM_SHOWWHEN, canRule, false);
    for (std::uint32_t id : {IDC_UM_SHOWWHEN_FILE_LABEL, IDE_UM_SHOWWHEN_FILE, IDC_UM_SHOWWHEN_FOLDER_LABEL, IDE_UM_SHOWWHEN_FOLDER})
        enable(id, ruleOn, false);
    if (QtDialogControl* note = Control(IDC_UM_SHOWWHEN_NOTE))
        note->SetText(String(catalog_, !canRule ? IDS_UM_SHOWWHEN_NOTE_NESTED : ruleOn ? IDS_UM_SHOWWHEN_NOTE_ON : IDS_UM_SHOWWHEN_NOTE_OFF));
    enable(IDC_UM_SHOWWHEN_NOTE, canRule, false);
    userMenuLoading_ = oldLoading;
    UserMenuEnableHeader();
    Repaint();
}

void QtConfigurationDialog::UserMenuEnableHeader()
{
    const ConfigUserMenuCommands can = ConfigUserMenuCommandsAt(userMenu_, UserMenuSelected());
    const unsigned mask = ConfigHeaderNew | (can.modify ? ConfigHeaderModify : 0) | (can.remove ? ConfigHeaderDelete : 0) |
                          (can.up ? ConfigHeaderUp : 0) | (can.down ? ConfigHeaderDown : 0);
    if (auto* header = dynamic_cast<QtDialogToolbarHeader*>(Control(IDS_USHEADER)))
        header->EnableButtons(mask);
}

void QtConfigurationDialog::UserMenuClicked(std::uint32_t id)
{
    // BN_CLICKED: the Submenu box adds the submenu's end after the item or deletes it; then EnableButtons and
    // StoreControls
    if (userMenuLoading_)
        return;
    if (id == IDC_UM_SUBMENU)
    {
        const int index = UserMenuSelected();
        const auto* box = dynamic_cast<const QtDialogCheck*>(Control(IDC_UM_SUBMENU));
        if (index >= 0 && box != nullptr)
        {
            const size_t before = userMenu_.size();
            const int end = UserMenuSubmenuEnd(userMenu_, index);
            ConfigUserMenuSetSubmenu(userMenu_, index, box->Checked(), String(catalog_, IDS_ENDUSERSUBMENU));
            if (auto* list = dynamic_cast<QtDialogListBox*>(Control(IDL_MENUITEMS)))
            {
                if (userMenu_.size() > before)
                    list->InsertRow(index + 1);
                else if (userMenu_.size() < before && end > index)
                    list->DeleteRow(end);
            }
            userMenuChanged_ = true;
        }
    }
    UserMenuEnableButtons();
    UserMenuStoreControls();
}

void QtConfigurationDialog::UserMenuDelete()
{
    // EDTLBN_DELETEITEM: the item gone (a submenu with its end), the next row selected
    const int index = UserMenuSelected();
    auto* list = dynamic_cast<QtDialogListBox*>(Control(IDL_MENUITEMS));
    if (index < 0 || list == nullptr || !ConfigUserMenuCommandsAt(userMenu_, index).remove)
        return;
    if (userMenu_[static_cast<size_t>(index)].type == UserMenuItemType::SubmenuBegin)
    {
        const int end = UserMenuSubmenuEnd(userMenu_, index);
        if (end > index)
        {
            userMenu_.erase(userMenu_.begin() + end);
            list->DeleteRow(end);
        }
    }
    userMenu_.erase(userMenu_.begin() + index);
    list->DeleteRow(index);
    list->SetCurSel(index);
    userMenuRow_ = index;
    userMenuChanged_ = true;
    UserMenuLoadControls();
    UserMenuEnableButtons();
}

void QtConfigurationDialog::UserMenuMove(bool up)
{
    // EDTLBN_MOVEITEM: the item swapped with its neighbour (a submenu as a block), the selection following it
    const int index = UserMenuSelected();
    auto* list = dynamic_cast<QtDialogListBox*>(Control(IDL_MENUITEMS));
    const ConfigUserMenuCommands can = ConfigUserMenuCommandsAt(userMenu_, index);
    if (index < 0 || list == nullptr || !(up ? can.up : can.down))
        return;
    const int to = ConfigUserMenuMove(userMenu_, index, up);
    if (to == index)
        return;
    list->SetCurSel(to);
    userMenuRow_ = to;
    userMenuChanged_ = true;
    UserMenuLoadControls();
    UserMenuEnableButtons();
}

void QtConfigurationDialog::EditUpdated(std::uint32_t id)
{
    if (current_ == PageAppearance && id == IDC_IDENTITY_SHADE)
        if (auto* slider = dynamic_cast<QtDialogTrackBar*>(Control(IDC_IDENTITY_SLIDER)))
            slider->SetPosition(IdentityFromControls().Shade);
    if (current_ == PageArchiveLocations && (id == IDC_P3_VIEW || id == IDC_P3_EDIT))
    {
        const auto* list = dynamic_cast<QtDialogListBox*>(Control(IDC_P3_LIST));
        if (locationLoading_ || !list || list->Selected() < 0)
            return;
        const auto& spec = packers::PredefinedArchivers[list->Selected()];
        const auto path = PackersText(id);
        packers::SetArchiverExecutable(values_.executables, id == IDC_P3_VIEW && spec.unpackVar ? spec.unpackVar : spec.packVar, path);
        if (!spec.unpackVar)
        {
            locationLoading_ = true;
            PackersSetText(IDC_P3_EDIT, path, false);
            locationLoading_ = false;
        }
        return;
    }
    if(id==IdSearchEdit){UpdateSettingsSearch();return;}
    if (id == IDE_DRVSPEC_ONERRGOTO && current_ == PageDrives && !drivesLoading_)
        drivesRescueChanged_ = true; // EN_CHANGE: IfPathIsInaccessibleGoToChanged
    if ((id == IDC_VIEW_LEFT_WIDTH || id == IDC_VIEW_RIGHT_WIDTH) && current_ == PageViews && !viewLoading_)
    {
        // EN_CHANGE of a width: the number into the selected column's width for that panel
        const int row = ViewColumnRow();
        int width = 0;
        if (viewSelected_ >= 2 && row >= 0 && EditNumber(id, width) && width >= 0 && width <= 0xffff) // else the last good one
        {
            ViewColumnConfig& c = views_.items[static_cast<size_t>(viewSelected_)].columns[static_cast<size_t>(row)];
            (id == IDC_VIEW_LEFT_WIDTH ? c.leftWidth : c.rightWidth) = static_cast<unsigned>(width);
            viewsDirty_ = true;
        }
        return;
    }
    if ((id == IDE_COMMAND || id == IDE_ARGUMENTS || id == IDE_INITDIR) &&
        (current_ == PageViewers || current_ == PageAltViewers || current_ == PageEditors))
    {
        if (associationLoading_) // DisableNotification
            return;
        // EN_CHANGE: EnableControls, StoreControls
        AssociationEnableControls();
        AssociationStoreControls();
        return;
    }
    if (current_ == PagePackers || current_ == PageUnpackers)
    {
        // EN_CHANGE: StoreControls, EnableControls (dialogsp.cpp:303-309, 701-707; DisableNotification: loading)
        if (packersLoading_)
            return;
        PackersStoreControls();
        PackersEnableControls();
        return;
    }
    if ((id == IDE_COMMAND || id == IDE_ARGUMENTS || id == IDE_INITDIR || id == IDE_UM_SHOWWHEN_FILE || id == IDE_UM_SHOWWHEN_FOLDER) &&
        current_ == PageUserMenu)
    {
        if (userMenuLoading_) // DisableNotification
            return;
        // EN_CHANGE: StoreControls, EnableButtons
        UserMenuStoreControls();
        UserMenuEnableButtons();
        return;
    }
    // EN_CHANGE of Path: StoreControls, Dirty
    if (id != IDC_HOTPATH_PATH || current_ != PageHotPaths || hotPathLoading_)
        return;
    if (const QtDialogControl* path = Control(IDC_HOTPATH_PATH); path != nullptr && hotPathSelected_ >= 0)
        hotPaths_.items[static_cast<size_t>(hotPathSelected_)].path = path->Text();
    hotPathsDirty_ = true;
}

bool QtConfigurationDialog::EditNumber(std::uint32_t id, int& value)
{
    const QtDialogControl* edit = Control(id);
    return edit != nullptr && ConfigEditLineNumber(edit->Text(), value);
}

bool QtConfigurationDialog::ValidatePage()
{
    // ValidateData: Validate, then Transfer's own number checks (EditLine), the first wrong value
    // reported (gPrompter->ShowError; WinLib's "Invalid number." with Sally's name) and focused
    auto fail = [this](std::uint32_t id, const std::wstring& title, std::uint32_t text) {
        QtMessageBox::Start(title, String(catalog_, text), QtSystemIcon::Exclamation, Painter(), this);
        SetFocusToId(id);
        return false;
    };
    int number = 0;
    if (current_ == PageKeyboard)
        // CCfgPageKeyboard::Validate: an assigned shortcut whose key is a plugin command's
        for (size_t slot = 1; slot < shellDraft_.size(); ++slot)
            if (shellDraft_[slot].kind != ShellTargetKind::Unassigned && shellConflicts && shellConflicts(slot - 1))
                return fail(KeyboardShellControls[slot], String(catalog_, IDS_CONFIGURATION), IDS_SHELL_SHORTCUT_CONFLICT);
    if (current_ == PageGeneral)
    {
        const auto* use = dynamic_cast<const QtDialogCheck*>(Control(IDC_TIMERESOLUTION));
        const auto* edit = dynamic_cast<const QtDialogEdit*>(Control(IDE_TIMERESOLUTION));
        const bool used = use != nullptr && use->Checked();
        const auto check = sally::config::ValidateGeneralTimeResolution(used, edit != nullptr ? edit->Text() : L"");
        if (check.issue == sally::config::ValidationIssue::InvalidNumber)
            return fail(IDE_TIMERESOLUTION, L"Sally", IDS_INVALIDNUMBER);
        if (check.issue == sally::config::ValidationIssue::BadTimeResolution)
            return fail(IDE_TIMERESOLUTION, String(catalog_, IDS_ERRORTITLE), IDS_BADTIMERESOLUTION);
    }
    if (current_ == PagePanels)
    {
        const auto* edit = dynamic_cast<const QtDialogEdit*>(Control(IDE_DRAGDROPDELAY));
        if (!sally::config::ValidateDragDropMinTime(edit != nullptr ? edit->Text() : L"").Ok())
            return fail(IDE_DRAGDROPDELAY, L"Sally", IDS_INVALIDNUMBER);
    }
    if (current_ == PageAppearance)
    {
        // the shade first: 0 to 100, else the field again
        if (const QtDialogControl* shade = Control(IDC_IDENTITY_SHADE);
            shade != nullptr && (shade->Text().empty() || shade->Text().size() > 3 || std::wcstol(shade->Text().c_str(), nullptr, 10) > 100))
        {
            SetFocusToId(IDC_IDENTITY_SHADE);
            return false;
        }
        // CCfgPageAppearance::Validate (dialogs_plugins_manager.cpp:2914-2924): ValidateInfoLineItems - the shared check
        // over the information line's names; its error said (ReportWideVarError's text), the field focused with the
        // wrong part selected
        const auto* line = dynamic_cast<const QtDialogEdit*>(Control(IDC_INFOLINECONTENT));
        sally::unicode::WideVarError error;
        if (line != nullptr && !sally::unicode::ValidateWideVarNames(line->Text().c_str(), PaneInfoLineNames(), error))
        {
            const std::wstring text =
                sally::usermenu::ErrorText(error, [this](std::uint32_t id) { return String(catalog_, id); });
            QtMessageBox::Start(String(catalog_, IDS_ERRORTITLE), text, QtSystemIcon::Exclamation, Painter(), this);
            SetFocusToId(IDC_INFOLINECONTENT);
            if (auto* edit = dynamic_cast<QtDialogEdit*>(Control(IDC_INFOLINECONTENT)))
                edit->SetEditSelection(error.Position1, error.Position2);
            return false;
        }
    }
    if (current_ == PageHotPaths && hotPathsDirty_)
    {
        // CCfgPageHotPath::Validate: the first named slot whose path is empty or has a bad variable selected,
        // its error said, Path focused with the wrong part selected
        ConfigHotPathProblem problem;
        if (!ConfigHotPathsValid(hotPaths_, problem))
        {
            std::wstring text;
            if (problem.empty)
                text = String(catalog_, IDS_THEPATHISINVALID);
            else
            {
                text = String(catalog_, sally::usermenu::ErrorTextId(problem.error.Kind));
                const size_t at = text.find(L"%s");
                if (at != std::wstring::npos)
                    text.replace(at, 2, problem.error.Argument);
            }
            if (auto* list = dynamic_cast<QtDialogListView*>(Control(IDC_HOTPATH_LIST)))
                list->SetItemState(problem.index, true, true);
            QtMessageBox::Start(String(catalog_, IDS_ERRORTITLE), text, QtSystemIcon::Exclamation, Painter(), this);
            SetFocusToId(IDC_HOTPATH_PATH);
            if (auto* path = dynamic_cast<QtDialogEdit*>(Control(IDC_HOTPATH_PATH)))
                path->SetEditSelection(problem.error.Position1, problem.error.Position2);
            return false;
        }
    }
    if (current_ == PageUserMenu)
    {
        // CCfgPageUserMenu::Validate: the first wrong item selected, its error said (gPrompter->ShowError), the
        // field focused with the wrong part selected (EM_SETSEL)
        ConfigUserMenuProblem problem;
        if (!ConfigUserMenuValid(userMenu_, problem))
        {
            if (auto* list = dynamic_cast<QtDialogListBox*>(Control(IDL_MENUITEMS)))
            {
                list->SetCurSel(problem.index);
                userMenuRow_ = problem.index;
                UserMenuLoadControls();
                UserMenuEnableButtons();
            }
            const std::uint32_t edit = problem.field == ConfigUserMenuField::Command        ? IDE_COMMAND
                                       : problem.field == ConfigUserMenuField::Arguments    ? IDE_ARGUMENTS
                                       : problem.field == ConfigUserMenuField::ShowWhenFile ? IDE_UM_SHOWWHEN_FILE
                                       : problem.field == ConfigUserMenuField::ShowWhenFolder
                                           ? IDE_UM_SHOWWHEN_FOLDER
                                           : IDE_INITDIR;
            if (problem.textId != 0)
            {
                std::wstring text = String(catalog_, problem.textId);
                const size_t at = text.find(L"%s");
                if (at != std::wstring::npos)
                    text.replace(at, 2, problem.argument);
                QtMessageBox::Start(String(catalog_, IDS_ERRORTITLE), text, QtSystemIcon::Exclamation, Painter(), this);
            }
            SetFocusToId(edit); // ti.ErrorOn
            if (auto* field = dynamic_cast<QtDialogEdit*>(Control(edit)))
                field->SetEditSelection(problem.position1, problem.position2);
            Repaint();
            return false;
        }
    }
    if (current_ == PageViewer && !ViewerValidate())
        return false;
    if (current_ == PageArchiveLocations && !ValidateArchiveLocations())
        return false;
    if (((current_ == PageViewers || current_ == PageAltViewers || current_ == PageEditors) && !AssociationValidate()) ||
        ((current_ == PagePackers || current_ == PageUnpackers) && !PackersValidate())) // CCfgPage(Un)Packers::Validate
        return false;
    if (current_ == PageRecycle)
    {
        // CCfgPageSystem::Validate: the masks' syntax, the wrong character selected
        const ConfigRecycleValues kept = recycle_;
        RecycleFromControls();
        const ConfigRecycleValues shown = recycle_;
        recycle_ = kept;
        int errorPos = 0;
        if (!ConfigRecycleMasksValid(shown, errorPos))
        {
            fail(IDE_RECYCLEMASKS, String(catalog_, IDS_ERRORTITLE), IDS_INCORRECTSYNTAX);
            if (auto* masks = dynamic_cast<QtDialogEdit*>(Control(IDE_RECYCLEMASKS)))
                masks->SetEditSelection(errorPos, errorPos + 1);
            return false;
        }
    }
    if (current_ == PageColors)
    {
        // CCfgPageColors::Validate (:3558-3578): every rule's masks; a bad one selected, "File mask is syntactically
        // incorrect." and its line open for editing
        if (auto* list = dynamic_cast<QtDialogListBox*>(Control(IDC_C_LIST)); list != nullptr && list->Editing())
            list->EndEdit(true);
        for (size_t i = 0; i < colors_.rules.size(); i++)
            if (sally::colors::RuleMaskError(colors_.rules[i].masks))
            {
                if (auto* list = dynamic_cast<QtDialogListBox*>(Control(IDC_C_LIST)))
                    list->SetCurSel(static_cast<int>(i));
                ColorsLoadRule();
                fail(IDC_C_LIST, String(catalog_, IDS_ERRORTITLE), IDS_INCORRECTSYNTAX);
                ColorsRuleEdit(std::wstring());
                return false;
            }
    }
    return true;
}

void QtConfigurationDialog::EnablePanelsControls()
{
    // CCfgPagePanels::EnableControls
    const auto* use = dynamic_cast<const QtDialogCheck*>(Control(IDC_DISABLEDANDD));
    if (QtDialogControl* delay = Control(IDE_DRAGDROPDELAY))
        delay->SetEnabled(ConfigPanelsDragDelayEnabled(use != nullptr && use->Checked()));
    Repaint();
}

// ---- Views ------------------------------------------------------------------------------------

void QtConfigurationDialog::ViewsToControls()
{
    // WM_INITDIALOG: Defined Views (full row select; Name, Mode, Hot Key) with its header's Modify, Delete,
    // Up and Down, Available Columns (full row select, check boxes; Name) with a header of no buttons, both
    // lists elastic; then Transfer: the ten slots, the columns' widths, the view selected (LoadControls)
    viewLoading_ = true;
    auto* list = ReplaceControl<QtDialogListView>(IDC_VIEW_LIST);
    auto* header = ReplaceControl<QtDialogToolbarHeader>(IDC_VIEWLIST_HEADER);
    auto* columns = ReplaceControl<QtDialogListView>(IDC_VIEW_LIST2);
    auto* header2 = ReplaceControl<QtDialogToolbarHeader>(IDC_VIEWLIST_HEADER2);
    if (list == nullptr || header == nullptr || columns == nullptr || header2 == nullptr)
    {
        viewLoading_ = false;
        return;
    }
    for (QtDialogControl* control : std::initializer_list<QtDialogControl*>{list, header, columns, header2})
        control->SetNested(true);
    std::vector<std::wstring> tips;
    for (std::uint32_t tip : {IDS_EDTLB_MODIFY, IDS_EDTLB_NEW, IDS_EDTLB_DELETE, IDS_EDTLB_SORT, IDS_EDTLB_UP, IDS_EDTLB_DOWN})
        tips.push_back(String(catalog_, tip));
    header->Align(list->Rect(), ConfigHeaderModify | ConfigHeaderDelete | ConfigHeaderUp | ConfigHeaderDown, tips);
    header2->Align(columns->Rect(), 0, tips);
    list->SetFullRowSelect(true);
    list->SetEnterToOwner(false); // Enter is the dialog's (OK)
    columns->SetFullRowSelect(true);
    columns->SetCheckBoxes(true);
    columns->SetEnterToOwner(false);
    list->InsertColumn(String(catalog_, IDS_HOTPATH_NAME), false);
    list->SetColumnWidth(0, 1); // dummy
    list->InsertColumn(String(catalog_, IDS_VIEW_MODE), false);
    list->SetColumnWidth(1, -2);
    list->InsertColumn(String(catalog_, IDS_HOTPATH_HOTKEY), false);
    list->SetColumnWidth(2, 1);
    list->SetColumnWidth(2, -2);
    columns->InsertColumn(String(catalog_, IDS_COLUMN_NAME), false);
    columns->SetColumnWidth(0, 1);
    ElasticLayout({IDC_VIEW_LIST, IDC_VIEW_LIST2});
    // the slots' modes (VIEW_MODE_TREE ... VIEW_MODE_TILES) and hot keys (Alt+1 ... Alt+9, Alt+0)
    std::array<std::wstring, 7> modes;
    const std::uint32_t modeIds[6] = {IDS_TREE_VIEW_NAME, IDS_BRIEF_VIEW_NAME, IDS_DETAILED_VIEW_NAME,
                                      IDS_ICONS_VIEW_NAME, IDS_THUMBNAILS_VIEW_NAME, IDS_TILES_VIEW_NAME};
    for (int i = 0; i < 6; i++)
        modes[static_cast<size_t>(i + 1)] = String(catalog_, modeIds[i]);
    list->SetDisplayInfo(
        [this, modes](int item, int column) {
            if (!ViewTemplates::InRange(item))
                return std::wstring();
            const ViewTemplate& t = views_.items[static_cast<size_t>(item)];
            if (column == 0)
                return t.name;
            if (column == 1)
                return t.mode < modes.size() ? modes[t.mode] : std::wstring();
            return L"Alt+" + std::to_wstring(item < ViewTemplateCount - 1 ? item + 1 : 0);
        },
        nullptr);
    list->SetItemCount(ViewTemplateCount);
    // the columns' widths: Name its widest text and 30, Mode its widest, Hot Key the rest
    list->SetColumnWidth(0, -2);
    list->SetColumnWidth(0, list->ColumnWidth(0) + 30);
    list->SetColumnWidth(1, -2);
    list->SetColumnWidth(2, -2);
    std::vector<std::wstring> rows;
    for (std::uint32_t id : {IDS_COLUMN_CFG_NAME, IDS_COLUMN_CFG_EXT, IDS_COLUMN_CFG_DOSNAME, IDS_COLUMN_CFG_SIZE,
                             IDS_COLUMN_CFG_TYPE, IDS_COLUMN_CFG_DATE, IDS_COLUMN_CFG_TIME, IDS_COLUMN_CFG_ATTR})
        rows.push_back(String(catalog_, id));
    columns->SetDisplayInfo(
        [rows](int item, int) { return item >= 0 && static_cast<size_t>(item) < rows.size() ? rows[static_cast<size_t>(item)] : std::wstring(); },
        nullptr);
    list->SetItemState(viewSelected_, true, true);
    if (ViewTemplates::PageColumnsListed(viewSelected_))
    {
        // the page shown again: its columns' selection as it was left (the first time Name)
        columns->SetItemCount(ViewTemplates::PageColumnRows);
        const int row = viewColumn_ >= 0 && viewColumn_ < ViewTemplates::PageColumnRows ? viewColumn_ : 0;
        columns->SetItemState(row, true, true);
        columns->SetColumnWidth(0, -2);
    }

    list->SetOnChanged([this, list] {
        // LVN_ITEMCHANGED: a newly selected view loaded, the header's buttons
        if (viewLoading_)
            return;
        int selected = -1;
        for (int i = 0; i < list->ItemCount(); i++)
            if (list->Selected(i))
                selected = i;
        if (selected >= 0 && selected != viewSelected_)
        {
            viewSelected_ = selected;
            ViewLoadControls();
        }
        ViewEnableHeader();
    });
    list->SetCanEditLabel([this](int) { return (views_.PageButtons(viewSelected_) & ConfigHeaderModify) != 0; });
    list->SetOnBeginLabelEdit([this](int) {
        viewLabelEdit_ = true;
        ViewEnableHeader();
    });
    list->SetOnEndLabelEdit([this](int item, const std::wstring* text) {
        // LVN_ENDLABELEDIT: the name cleaned; an undefined slot named starts with Name only
        viewLabelEdit_ = false;
        if (text != nullptr && views_.Rename(item, *text))
        {
            viewsDirty_ = true;
            ViewLoadControls();
        }
        ViewEnableHeader();
        Repaint();
    });
    list->SetOnKeyDown([this, list](int key, Qt::KeyboardModifiers modifiers) {
        // LVN_KEYDOWN: F2 renames (OnModify), Delete deletes, Alt+Up and Alt+Down move, Insert renames
        if (key == Qt::Key_F2)
        {
            if ((views_.PageButtons(viewSelected_) & ConfigHeaderModify) != 0)
            {
                viewsDirty_ = true;
                list->EditLabel(viewSelected_);
            }
            return true;
        }
        if (key == Qt::Key_Delete)
        {
            ViewDelete();
            return true;
        }
        if ((modifiers & Qt::AltModifier) != 0 && (key == Qt::Key_Up || key == Qt::Key_Down))
        {
            ViewMove(key == Qt::Key_Up);
            return true;
        }
        if (key == Qt::Key_Insert && !viewLabelEdit_)
        {
            list->EditLabel(viewSelected_);
            return true;
        }
        return false;
    });
    list->SetOnChar([this, list](const std::wstring& typed) {
        // CMyListView: every character to the page (no quick search); WM_USER_CHAR starts the rename with it
        if (!viewLabelEdit_)
        {
            list->EditLabel(viewSelected_);
            list->TypeIntoEdit(typed);
        }
        return true;
    });
    list->SetOnDoubleClick([list](int item) { list->EditLabel(item); }); // CMyListView's WM_LBUTTONDBLCLK
    header->SetOnButton([this, list](int button) {
        // the header's commands: the focus to the list first
        if (FocusedId() != IDC_VIEW_LIST)
            SetFocusToId(IDC_VIEW_LIST);
        if (button == 1 && (views_.PageButtons(viewSelected_) & ConfigHeaderModify) != 0) // TLBHDR_MODIFY
        {
            viewsDirty_ = true;
            list->EditLabel(viewSelected_);
        }
        else if (button == 3) // TLBHDR_DELETE
            ViewDelete();
        else if (button == 5 || button == 6) // TLBHDR_UP, TLBHDR_DOWN
            ViewMove(button == 5);
        Repaint();
    });

    columns->SetOnChecking([this](int item) {
        // LVN_ITEMCHANGING: "disagree :-)", Name stays shown
        if (item != 0)
            return true;
        ViewBeep();
        return false;
    });
    columns->SetOnChecked([this](int, bool) {
        // LVN_ITEMCHANGED of a check box: StoreControls, EnableControls
        if (viewLoading_)
            return;
        ViewStoreControls();
        ViewEnableControls();
    });
    columns->SetOnChanged([this] {
        // LVN_ITEMCHANGED of the selection: a newly selected column's widths loaded
        if (viewLoading_)
            return;
        const int row = ViewColumnRow();
        if (row >= 0 && row != viewColumn_)
        {
            viewColumn_ = row;
            ViewLoadControls();
        }
        else
            viewColumn_ = row;
    });
    columns->SetOnDoubleClick([this, columns](int item) {
        // NM_DBLCLK on the selected row: its check toggled (Name refused)
        if (item < 0 || item != ViewColumnRow())
            return;
        if (item == 0)
        {
            ViewBeep();
            return;
        }
        columns->SetItemChecked(item, !columns->ItemChecked(item));
        ViewStoreControls();
        ViewEnableControls();
    });
    viewLoading_ = false;
    ViewLoadControls();
    ViewEnableHeader();
}

void QtConfigurationDialog::ViewsFromControls()
{
    if (auto* list = dynamic_cast<QtDialogListView*>(Control(IDC_VIEW_LIST)); list != nullptr && list->Editing())
        list->EndLabelEdit(true);
}

int QtConfigurationDialog::ViewColumnRow() const
{
    const auto* columns = dynamic_cast<const QtDialogListView*>(Control(IDC_VIEW_LIST2));
    if (columns == nullptr)
        return -1;
    for (int i = 0; i < columns->ItemCount(); i++)
        if (columns->Selected(i))
            return i;
    return -1;
}

void QtConfigurationDialog::ViewLoadControls()
{
    // LoadControls: Available Columns filled (Name selected) for a view with columns, emptied for the
    // others; the view's checks and Smart Modes, the selected column's fixed flags and widths
    auto* columns = dynamic_cast<QtDialogListView*>(Control(IDC_VIEW_LIST2));
    if (columns == nullptr)
        return;
    viewLoading_ = true;
    const int index = viewSelected_;
    const bool listed = ViewTemplates::PageColumnsListed(index);
    if (!listed && columns->ItemCount() > 0)
        columns->SetItemCount(0);
    if (listed && columns->ItemCount() == 0)
    {
        columns->SetItemCount(ViewTemplates::PageColumnRows);
        columns->SetItemState(0, true, true);
        columns->SetColumnWidth(0, -2);
    }
    viewColumn_ = ViewColumnRow();
    auto check = [this](std::uint32_t id, bool on) {
        if (auto* box = dynamic_cast<QtDialogCheck*>(Control(id)))
            box->SetChecked(on);
    };
    auto number = [this](std::uint32_t id, unsigned value) {
        if (auto* edit = dynamic_cast<QtDialogEdit*>(Control(id)))
            edit->SetText(std::to_wstring(value));
    };
    if (listed)
    {
        const ViewTemplate& t = views_.items[static_cast<size_t>(index)];
        for (int row = 0; row < ViewTemplates::PageColumnRows; row++)
            columns->SetItemChecked(row, ViewTemplates::PageRowChecked(t, row));
        check(IDC_VIEW_LEFT_SMARTMODE, t.leftSmartMode);
        check(IDC_VIEW_RIGHT_SMARTMODE, t.rightSmartMode);
        if (viewColumn_ >= 0)
        {
            const ViewColumnConfig& c = t.columns[static_cast<size_t>(viewColumn_)];
            check(IDC_VIEW_LEFT_FIXED, c.leftFixed);
            check(IDC_VIEW_RIGHT_FIXED, c.rightFixed);
            number(IDC_VIEW_LEFT_WIDTH, c.leftWidth);
            number(IDC_VIEW_RIGHT_WIDTH, c.rightWidth);
        }
    }
    ViewEnableControls();
    viewLoading_ = false;
}

void QtConfigurationDialog::ViewStoreControls()
{
    // StoreControls: the checked columns are the view's (the tree and Brief never)
    const auto* columns = dynamic_cast<const QtDialogListView*>(Control(IDC_VIEW_LIST2));
    if (columns == nullptr || viewSelected_ < 2)
        return;
    std::array<bool, ViewTemplates::PageColumnRows> checked{};
    for (int row = 0; row < ViewTemplates::PageColumnRows; row++)
        checked[static_cast<size_t>(row)] = columns->ItemChecked(row);
    views_.items[static_cast<size_t>(viewSelected_)].flags = ViewTemplates::PageFlags(checked);
    viewsDirty_ = true;
}

void QtConfigurationDialog::ViewEnableControls()
{
    // EnableControls: the columns for a named view with columns; the fixed widths for its selected column
    // (cleared without one), a width only while its box is checked; the Smart Modes (cleared when off)
    const bool loading = viewLoading_;
    viewLoading_ = true;
    const bool enable = views_.PageColumnsEnabled(viewSelected_);
    const bool fixedWidth = enable && ViewColumnRow() != -1;
    auto box = [this](std::uint32_t id) { return dynamic_cast<QtDialogCheck*>(Control(id)); };
    auto enabled = [this](std::uint32_t id, bool on) {
        if (QtDialogControl* control = Control(id))
            control->SetEnabled(on);
    };
    enabled(IDC_VIEW_LIST2, enable);
    if (!fixedWidth)
    {
        for (std::uint32_t id : {IDC_VIEW_LEFT_FIXED, IDC_VIEW_RIGHT_FIXED})
            if (QtDialogCheck* check = box(id))
                check->SetChecked(false);
        for (std::uint32_t id : {IDC_VIEW_LEFT_WIDTH, IDC_VIEW_RIGHT_WIDTH})
            if (auto* edit = dynamic_cast<QtDialogEdit*>(Control(id)))
                edit->SetText(std::wstring());
    }
    if (!enable)
        for (std::uint32_t id : {IDC_VIEW_LEFT_SMARTMODE, IDC_VIEW_RIGHT_SMARTMODE})
            if (QtDialogCheck* check = box(id))
                check->SetChecked(false);
    const bool leftEdit = fixedWidth && box(IDC_VIEW_LEFT_FIXED) != nullptr && box(IDC_VIEW_LEFT_FIXED)->Checked();
    const bool rightEdit = fixedWidth && box(IDC_VIEW_RIGHT_FIXED) != nullptr && box(IDC_VIEW_RIGHT_FIXED)->Checked();
    enabled(IDC_VIEW_TEXT4, enable);
    enabled(IDC_VIEW_TEXT6, enable);
    enabled(IDC_VIEW_LEFT_FIXED, fixedWidth);
    enabled(IDC_VIEW_RIGHT_FIXED, fixedWidth);
    enabled(IDC_VIEW_LEFT_WIDTH, leftEdit);
    enabled(IDC_VIEW_RIGHT_WIDTH, rightEdit);
    enabled(IDC_VIEW_TEXT2, fixedWidth);
    enabled(IDC_VIEW_TEXT5, fixedWidth);
    enabled(IDC_VIEW_TEXT7, enable);
    enabled(IDC_VIEW_LEFT_SMARTMODE, enable);
    enabled(IDC_VIEW_RIGHT_SMARTMODE, enable);
    viewLoading_ = loading;
    Repaint();
}

void QtConfigurationDialog::ViewEnableHeader()
{
    // GetEnabledFunctions: nothing while a name is edited
    if (auto* header = dynamic_cast<QtDialogToolbarHeader*>(Control(IDC_VIEWLIST_HEADER)))
        header->EnableButtons(viewLabelEdit_ ? 0u : views_.PageButtons(viewSelected_));
}

void QtConfigurationDialog::ViewDelete()
{
    // OnDelete: a named user view's name cleared (the slot undefined), the page loaded again
    if (viewLabelEdit_ || !views_.Delete(viewSelected_))
        return;
    viewsDirty_ = true;
    ViewLoadControls();
    ViewEnableHeader();
    Repaint();
}

void QtConfigurationDialog::ViewMove(bool up)
{
    // OnMove: the view exchanged with its neighbour among the user slots, the selection following it
    auto* list = dynamic_cast<QtDialogListView*>(Control(IDC_VIEW_LIST));
    if (list == nullptr || viewLabelEdit_)
        return;
    const int from = viewSelected_;
    const int to = views_.Move(from, up);
    if (to != from)
    {
        std::swap(viewOrder_[static_cast<size_t>(from)], viewOrder_[static_cast<size_t>(to)]);
        viewsDirty_ = true;
        viewLoading_ = true;
        list->SetItemState(-1, false, false);
        list->SetItemState(to, true, true);
        viewLoading_ = false;
        viewSelected_ = to;
        ViewLoadControls();
    }
    ViewEnableHeader();
}

void QtConfigurationDialog::ViewClicked(std::uint32_t id)
{
    // BN_CLICKED of a fixed width or a Smart Mode: the selected column's flag or the view's mode for that
    // panel, then EnableControls
    if (viewLoading_ || (id != IDC_VIEW_LEFT_FIXED && id != IDC_VIEW_RIGHT_FIXED && id != IDC_VIEW_LEFT_SMARTMODE &&
                         id != IDC_VIEW_RIGHT_SMARTMODE))
        return;
    const int row = ViewColumnRow();
    const auto* box = dynamic_cast<const QtDialogCheck*>(Control(id));
    if (viewSelected_ >= 2 && row != -1 && box != nullptr)
    {
        ViewTemplate& t = views_.items[static_cast<size_t>(viewSelected_)];
        ViewColumnConfig& c = t.columns[static_cast<size_t>(row)];
        const bool checked = box->Checked();
        if (id == IDC_VIEW_LEFT_FIXED)
            c.leftFixed = checked;
        else if (id == IDC_VIEW_RIGHT_FIXED)
            c.rightFixed = checked;
        else
            t.SetSmartMode(id == IDC_VIEW_LEFT_SMARTMODE, checked);
        viewsDirty_ = true;
    }
    ViewEnableControls();
}

void QtConfigurationDialog::ViewBeep()
{
    // MessageBeep(MB_ICONASTERISK); counted for the automation (a display without sound is not heard)
    QApplication::beep();
    setProperty("beeps", property("beeps").toInt() + 1);
}

// ---- Change Drive Menu and Drive Bar -------------------------------------------------------------

void QtConfigurationDialog::ChangeDriveToControls()
{
    // WM_INITDIALOG: the letter rows' cells as wide as the widest "x:" plus 2 (InitList), the Hot Path and Plugin FS
    // hints; then Transfer
    // (IDC_STATIC_6, _7, _8: statics.rh2's IDC_STATIC_1 + 5, + 6, + 7)
    CondenseStatics({1150u + 5, std::uint32_t(IDS_CHD_HOTPATHS), 1150u + 6, std::uint32_t(IDS_CHD_PLUGINS), 1150u + 7});
    ChangeDriveRows();
}

void QtConfigurationDialog::CondenseStatics(std::initializer_list<std::uint32_t> ids)
{
    // CondenseStaticTexts: the sentence's statics one after another from the first one's left, each as wide as its
    // text (a trailing space dropped), a space between them
    int pos = -1;
    for (std::uint32_t id : ids)
        if (QtDialogControl* part = Control(id))
        {
            std::wstring text = part->Text();
            if (!text.empty() && text.back() == L' ')
                text.pop_back();
            const int width = Text().PlainWidth(text);
            QRect r = part->Rect();
            if (pos == -1)
                pos = r.left();
            part->SetRect(QRect(pos, r.top(), width, r.height()));
            pos += width + Text().PlainWidth(L" ");
        }
}

void QtConfigurationDialog::ChangeDriveRows()
{
    int widest = 0;
    for (int i = 0; i < ConfigDrivesCount; i++)
        widest = std::max(widest, Text().PlainWidth(std::wstring{static_cast<wchar_t>(L'a' + i), L':'}));
    for (std::uint32_t id : {IDL_CHD_DRIVES, IDL_CHD_SEPARATORS})
        if (auto* list = ReplaceControl<DriveLetterList>(id))
        {
            list->SetNested(true);
            list->SetCellWidth(widest + 2);
            list->SetMask(id == IDL_CHD_DRIVES ? changeDrive_.visibleDrives : changeDrive_.separatedDrives);
        }
    for (auto [id, hintId] : {std::pair<std::uint32_t, std::uint32_t>{IDS_CHD_HOTPATHS, IDS_CHDHOTPATHS_HINT},
                              {IDS_CHD_PLUGINS, IDS_CHDPLUGINS_HINT}})
        if (auto* link = dynamic_cast<QtDialogLink*>(Control(id)))
        {
            const std::wstring hint = String(catalog_, hintId);
            auto show = showHint_;
            link->SetHint([show, hint](const QPoint& at) {
                if (show)
                    show(at, hint);
            }, hint);
        }
    auto check = [this](std::uint32_t id, bool on) {
        if (auto* box = dynamic_cast<QtDialogCheck*>(Control(id)))
            box->SetChecked(on);
    };
    // Plugins.GetFirstNethoodPluginFSName: with the Network plugin the Network check box is disabled
    if (values_.networkPlugin)
        if (QtDialogControl* network = Control(IDC_CHD_SHOWNET))
            network->SetEnabled(false);
    check(IDC_CHD_SHOWMYDOC, changeDrive_.showMyDoc);
    check(IDC_CHD_SHOWANOTHER, changeDrive_.showAnother);
    check(IDC_CHD_SHOWNET, changeDrive_.showNet);
    check(IDC_CHD_SHOWCLOUDSTORAGE, changeDrive_.cloudStorage);
}

void QtConfigurationDialog::ChangeDriveFromControls()
{
    auto checked = [this](std::uint32_t id, bool& value) {
        if (auto* box = dynamic_cast<QtDialogCheck*>(Control(id)))
            value = box->Checked();
    };
    checked(IDC_CHD_SHOWMYDOC, changeDrive_.showMyDoc);
    checked(IDC_CHD_SHOWANOTHER, changeDrive_.showAnother);
    checked(IDC_CHD_SHOWNET, changeDrive_.showNet);
    checked(IDC_CHD_SHOWCLOUDSTORAGE, changeDrive_.cloudStorage);
    // GetDrivesFromListbox: the letters selected (the bits above Z dropped)
    if (const auto* list = dynamic_cast<const DriveLetterList*>(Control(IDL_CHD_DRIVES)))
        changeDrive_.visibleDrives = list->Mask();
    if (const auto* list = dynamic_cast<const DriveLetterList*>(Control(IDL_CHD_SEPARATORS)))
        changeDrive_.separatedDrives = list->Mask();
}

// ---- Drives ---------------------------------------------------------------------------------------

namespace
{
constexpr std::pair<std::uint32_t, bool ConfigDrivesValues::*> DrivesChecks[] = {
    {IDC_DRVSPEC_FLOPPYMON, &ConfigDrivesValues::floppyMon},
    {IDC_DRVSPEC_FLOPPYSIMPLE, &ConfigDrivesValues::floppySimple},
    {IDC_DRVSPEC_REMOVABLEMON, &ConfigDrivesValues::removableMon},
    {IDC_DRVSPEC_REMOVABLESIMPLE, &ConfigDrivesValues::removableSimple},
    {IDC_DRVSPEC_FIXEDMON, &ConfigDrivesValues::fixedMon},
    {IDC_DRVSPEC_FIXEDSIMPLE, &ConfigDrivesValues::fixedSimple},
    {IDC_DRVSPEC_CDROMMON, &ConfigDrivesValues::cdromMon},
    {IDC_DRVSPEC_CDROMSIMPLE, &ConfigDrivesValues::cdromSimple},
    {IDC_DRVSPEC_REMOTEMON, &ConfigDrivesValues::remoteMon},
    {IDC_DRVSPEC_REMOTESIMPLE, &ConfigDrivesValues::remoteSimple},
    {IDC_DRVSPEC_REMOTEACT, &ConfigDrivesValues::remoteDoNotRefreshOnAct},
};
}

void QtConfigurationDialog::DrivesToControls()
{
    // CCfgPageDrives::Transfer, ttDataToWindow: the boxes, the rescue path (GetIfPathIsInaccessibleGoToW: Documents'
    // while the default is used); the field's text kept by the page once it was shown
    for (const auto& [id, value] : DrivesChecks)
        if (auto* box = dynamic_cast<QtDialogCheck*>(Control(id)))
            box->SetChecked(drives_.*value);
    if (!drivesShown_)
        drivesRescueText_ = ConfigDrivesRescuePath(drives_, values_.documents);
    drivesShown_ = true;
    drivesLoading_ = true;
    if (QtDialogControl* field = Control(IDE_DRVSPEC_ONERRGOTO))
        field->SetText(drivesRescueText_);
    drivesLoading_ = false;
}

void QtConfigurationDialog::DrivesFromControls()
{
    for (const auto& [id, value] : DrivesChecks)
        if (auto* box = dynamic_cast<QtDialogCheck*>(Control(id)))
            drives_.*value = box->Checked();
    if (const QtDialogControl* field = Control(IDE_DRVSPEC_ONERRGOTO))
        drivesRescueText_ = field->Text();
}

void QtConfigurationDialog::DrivesBrowse()
{
    // IDB_BROWSECOMMAND: GetTargetDirectoryW ("Select Path", IDS_BROWSEONERRGOTOTEXT) from the field's text; the
    // chosen folder written into the field (EN_CHANGE: edited)
    const QtDialogControl* field = Control(IDE_DRVSPEC_ONERRGOTO);
    if (!browseFolder_ || field == nullptr)
        return;
    QPointer<QtConfigurationDialog> self(this);
    browseFolder_(field->Text(), IDS_BROWSEONERRGOTOTITLE, IDS_BROWSEONERRGOTOTEXT, [self](const std::wstring& folder) {
        if (self == nullptr || self->current_ != PageDrives)
            return;
        if (QtDialogControl* edit = self->Control(IDE_DRVSPEC_ONERRGOTO))
        {
            edit->SetText(folder);
            self->EditUpdated(IDE_DRVSPEC_ONERRGOTO);
        }
        self->Repaint();
    });
}

// ---- Keyboard -------------------------------------------------------------------------------------

void QtConfigurationDialog::TabsToControls()
{
    const auto& prefs=values_.tabs;
    static_cast<QtDialogCheck*>(Control(IDC_TABSATEND))->SetChecked(prefs.openAtEnd);
    static_cast<QtDialogCheck*>(Control(IDC_TREE_SELECTNEW))->SetChecked(prefs.selectNewFolder);
    static_cast<QtDialogCheck*>(Control(IDC_TREE_REVEAL_ACTIVATE))->SetChecked(prefs.showFoldersInCompanion);
    auto* typing=static_cast<QtDialogListCombo*>(Control(IDC_TREE_SEARCH_FOLLOW));
    typing->SetItems({String(catalog_, IDS_TREE_TYPING_EXIT), String(catalog_, IDS_TREE_TYPING_LIVE)});
    typing->SetSelected(prefs.typingFollow ? 1 : 0);
    Control(IDE_FIXED_DESTINATION)->SetText(prefs.fixedFolder);
    auto* dest=static_cast<QtDialogListCombo*>(Control(IDC_DESTINATION_POLICY));
    std::vector<std::wstring> labels;
    int selected=0;
    for(size_t i=0;i<std::size(tabs::DestinationChoices);++i)
    {
        labels.push_back(String(catalog_,tabs::DestinationLabels[i]));
        if(tabs::DestinationChoices[i]==tabs::NormalizeDestinationPolicy(prefs.destinationPolicy)) selected=static_cast<int>(i);
    }
    dest->SetItems(std::move(labels));
    dest->SetSelected(selected);
    dest->SetSelChange([this](int){TabDestinationChanged();});
    TabDestinationChanged();
}

void QtConfigurationDialog::TabDestinationChanged()
{
    const auto row=static_cast<QtDialogListCombo*>(Control(IDC_DESTINATION_POLICY))->Selected();
    if(row<0 || static_cast<size_t>(row)>=std::size(tabs::DestinationChoices)) return;
    const auto policy=tabs::DestinationChoices[row];
    Control(IDC_DESTINATION_NOTE)->SetText(String(catalog_,tabs::DestinationNotes[policy]));
    for(const auto id:{IDC_FIXED_DESTINATION_LABEL,IDE_FIXED_DESTINATION,IDB_FIXED_DESTINATION})
        Control(id)->SetVisible(policy==static_cast<int>(tabs::DestinationPolicy::FixedFolder));
    Repaint();
}

void QtConfigurationDialog::TabsFromControls()
{
    auto& prefs=values_.tabs;
    prefs.openAtEnd=static_cast<QtDialogCheck*>(Control(IDC_TABSATEND))->Checked();
    prefs.selectNewFolder=static_cast<QtDialogCheck*>(Control(IDC_TREE_SELECTNEW))->Checked();
    prefs.showFoldersInCompanion=static_cast<QtDialogCheck*>(Control(IDC_TREE_REVEAL_ACTIVATE))->Checked();
    prefs.typingFollow=static_cast<QtDialogListCombo*>(Control(IDC_TREE_SEARCH_FOLLOW))->Selected()==1 ? 1u : 0u;
    const auto row=static_cast<QtDialogListCombo*>(Control(IDC_DESTINATION_POLICY))->Selected();
    if(row>=0 && static_cast<size_t>(row)<std::size(tabs::DestinationChoices)) prefs.destinationPolicy=tabs::DestinationChoices[row];
    prefs.fixedFolder=Control(IDE_FIXED_DESTINATION)->Text();
}

void QtConfigurationDialog::KeyboardToControls()
{
    // CCfgPageKeyboard's WM_INITDIALOG: the sentence and its "help" link condensed (IDC_STATIC_2: statics.rh2's
    // IDC_STATIC_1 + 1); the link opens the keyboard topic without dismissing the sheet
    CondenseStatics({1150u + 1, std::uint32_t(IDC_KEYBOARD_SHORTCUTS)});
    if (auto* link = dynamic_cast<QtDialogLink*>(Control(IDC_KEYBOARD_SHORTCUTS)))
        link->SetAction([]
                        { QtDialogHost::RequestHelp(CM_HELP_KEYBOARD); });
    for (size_t slot = 0; slot < std::size(KeyboardShellControls); ++slot)
        if (auto* combo = dynamic_cast<QtDialogListCombo*>(Control(KeyboardShellControls[slot])))
            combo->SetSelChange([this, slot](int row)
                                { ShellChanged(slot, row); });
    ShellProfilesToControls(false);
}

bool QtConfigurationDialog::ShellAvailable(const ShellTarget& target) const
{
    ShellTarget resolved;
    return target.kind == ShellTargetKind::Unassigned || QtPlatformCommandShells().Resolve(target, resolved);
}

void QtConfigurationDialog::ShellProfilesToControls(bool force)
{
    // RefreshShellProfiles: the installed targets read again (IDC_SHELL_REFRESH: even when nothing seems
    // changed), each list rebuilt around the page's own choice - never the choice itself
    QtCommandShells& shells = QtPlatformCommandShells();
    shells.Refresh(force);
    const auto offered = shells.Choices([this](int id)
                                        { return String(catalog_, static_cast<std::uint32_t>(id)); });
    const auto kindLabel = [this](ShellTargetKind kind)
    {
        switch (kind)
        {
        case ShellTargetKind::Unassigned:
            return String(catalog_, IDS_SHELL_NOT_ASSIGNED);
        case ShellTargetKind::ComSpec:
            return String(catalog_, IDS_SHELL_COMSPEC);
        case ShellTargetKind::WindowsTerminalDefault:
            return String(catalog_, IDS_SHELL_WT_DEFAULT);
        default:
        {
            std::wstring text = String(catalog_, IDS_SHELL_SYSTEM_TERMINAL);
            const size_t at = text.find(L"%s");
            if (at != std::wstring::npos)
                text.erase(at, 2);
            return text;
        }
        }
    };
    const auto resolve = [&shells](const ShellTarget& target, ShellTarget& resolved)
    { return shells.Resolve(target, resolved); };
    const auto sameText = [](const std::wstring& a, const std::wstring& b)
    {
        return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](wchar_t x, wchar_t y)
                                                  { return std::towlower(static_cast<wint_t>(x)) == std::towlower(static_cast<wint_t>(y)); });
    };
    const std::wstring unavailable = String(catalog_, IDS_SHELL_UNAVAILABLE_LABEL);
    for (size_t slot = 0; slot < shellDraft_.size(); ++slot)
    {
        const ShellSlotRows rows = KeyboardShellRows(slot != 0, offered, shellDraft_[slot], kindLabel, unavailable, resolve, sameText);
        shellRows_[slot].clear();
        std::vector<std::wstring> labels;
        int widest = 0;
        for (const ShellChoice& row : rows.rows)
        {
            shellRows_[slot].push_back(row);
            labels.push_back(row.label);
            widest = std::max(widest, Text().TextWidth(row.label));
        }
        auto* combo = dynamic_cast<QtDialogListCombo*>(Control(KeyboardShellControls[slot]));
        if (combo == nullptr)
            continue;
        combo->SetItems(std::move(labels));
        combo->SetSelected(rows.selected);
        // the widest label in the page's font, the scroll bar and the list's edges (SM_CXVSCROLL, 4 SM_CXEDGE),
        // never wider than the monitor's work area
        int dropped = widest + ScrollWidth() + 4 * 2;
        if (QScreen* screen = QGuiApplication::screenAt(mapToGlobal(combo->Rect().center())))
            dropped = std::min(dropped, screen->availableGeometry().width());
        combo->SetDroppedWidth(dropped);
    }
    UpdateShellStatus();
}

void QtConfigurationDialog::ShellChanged(size_t slot, int row)
{
    // CBN_SELCHANGE: the row's target becomes the page's choice
    if (slot < shellRows_.size() && row >= 0 && static_cast<size_t>(row) < shellRows_[slot].size())
        shellDraft_[slot] = shellRows_[slot][static_cast<size_t>(row)].target;
    UpdateShellStatus();
}

void QtConfigurationDialog::UpdateShellStatus()
{
    const KeyboardShellStatus status = KeyboardShellStatusFor(
        shellDraft_, [this](const ShellTarget& target)
        { return ShellAvailable(target); },
        [this](size_t slot)
        { return shellConflicts && shellConflicts(slot); });
    if (QtDialogControl* label = Control(IDC_SHELL_STATUS))
        label->SetText(status == KeyboardShellStatus::Conflict      ? String(catalog_, IDS_SHELL_SHORTCUT_CONFLICT)
                       : status == KeyboardShellStatus::Unavailable ? String(catalog_, IDS_SHELL_PROFILE_UNAVAILABLE)
                                                                    : std::wstring());
    Repaint();
}

// ---- Language ---------------------------------------------------------------------------------------

void QtConfigurationDialog::RegionalToControls()
{
    if (QtDialogControl* field = Control(IDE_LANGUAGE))
        field->SetText(QtLanguageDisplayName(language_));
    Repaint();
}

void QtConfigurationDialog::RegionalLanguage()
{
    // CLanguageSelectorDialog on the page's choice; OK: the field again and the focus on the dialog's OK
    if (QtLanguageSelectorDialog::Template(catalog_) == nullptr)
        return;
    auto* selector = new QtLanguageSelectorDialog(catalog_, language_, Painter(), this);
    QPointer<QtConfigurationDialog> self(this);
    selector->Open([self, selector](int result) {
        selector->deleteLater();
        if (self == nullptr || result != static_cast<int>(DialogIdOk))
            return;
        self->language_ = selector->PersistedName();
        if (self->current_ == PageRegional)
            self->RegionalToControls();
        self->SetFocusToId(IdOk); // WM_NEXTDLGCTL to _TPD_IDC_OK
        self->Repaint();
    });
}

void QtConfigurationDialog::RegionalConversionTables()
{
    const SalLangDialog* tpl = catalog_.FindDialog(IDD_CONVERSION_TABLES);
    if (tpl == nullptr)
        return;
    auto dirs = std::make_shared<std::vector<QtCodeTableDirInfo>>(QtEnumerateCodeTableDirs());
    auto* dlg = new QtDialogHost(*tpl, Painter(), this);
    dlg->setObjectName(QStringLiteral("conversionTablesDialog"));
    std::wstring colDesc, colCp, colPath;
    catalog_.FindString(IDS_CONVERSION_DESCRIPTION, colDesc);
    catalog_.FindString(IDS_CONVERSION_CODEPAGE, colCp);
    catalog_.FindString(IDS_CONVERSION_PATH, colPath);

    const std::wstring current = QtSelectedCodeTableDir();
    int selectedIdx = 0;
    for (size_t i = 0; i < dirs->size(); i++)
        if ((*dirs)[i].dirName == current)
            selectedIdx = static_cast<int>(i);

    QtDialogListView* list = dynamic_cast<QtDialogListView*>(dlg->Control(IDC_CT_LIST));
    if (list != nullptr)
    {
        list->InsertColumn(colDesc, false);
        list->InsertColumn(colCp, true);
        list->InsertColumn(colPath, false);
        const int w = list->ClientWidth();
        list->SetColumnWidth(0, (std::max)(110, w / 2));
        list->SetColumnWidth(1, (std::max)(60, w / 4));
        list->SetColumnWidth(2, (std::max)(60, w - (w / 2) - (w / 4)));
        list->SetDisplayInfo(
            [dirs](int row, int col) -> std::wstring {
                if (row < 0 || static_cast<size_t>(row) >= dirs->size())
                    return std::wstring();
                const QtCodeTableDirInfo& item = (*dirs)[static_cast<size_t>(row)];
                if (col == 0)
                    return item.description;
                if (col == 1)
                    return item.winCodePage;
                return item.dirName;
            },
            nullptr);
        list->SetItemCount(static_cast<int>(dirs->size()));
        if (!dirs->empty())
            list->SetItemState(selectedIdx, true, true);
    }
    if (QtDialogControl* cp = dlg->Control(IDC_CT_CODEPAGE))
    {
        if (!dirs->empty() && selectedIdx >= 0 && static_cast<size_t>(selectedIdx) < dirs->size())
            cp->SetText((*dirs)[static_cast<size_t>(selectedIdx)].winCodePage);
    }
    if (list != nullptr)
    {
        list->SetOnChanged([dlg, list, dirs]() {
            const int row = list->FocusedItem();
            if (QtDialogControl* cp = dlg->Control(IDC_CT_CODEPAGE))
                if (row >= 0 && static_cast<size_t>(row) < dirs->size())
                    cp->SetText((*dirs)[static_cast<size_t>(row)].winCodePage);
            dlg->Repaint();
        });
    }
    dlg->Open([dlg, list, dirs](int result) {
        if (result == static_cast<int>(DialogIdOk) && list != nullptr)
        {
            const int row = list->FocusedItem();
            if (row >= 0 && static_cast<size_t>(row) < dirs->size())
                QtSetSelectedCodeTableDir((*dirs)[static_cast<size_t>(row)].dirName);
        }
        dlg->deleteLater();
    });
}

// ---- Internal Viewer ----------------------------------------------------------------------------

void QtConfigurationDialog::ViewerToControls()
{
    // WM_INITDIALOG: Font's arrow (BTF_RIGHTARROW), the two colour buttons (CColorArrowButton with the arrow), the mask
    // hint; then Transfer (ttDataToWindow): LoadControls, the boxes, the tab size, the window position (with "Save on
    // close" the kept placement forgotten), the masks, the colours
    if (auto* font = dynamic_cast<QtDialogPushButton*>(Control(IDB_VIEWERFONT)))
        font->SetSallyButton(QtDialogPushButton::SallyRightArrow);
    for (std::uint32_t id : {std::uint32_t(IDC_IV_NORMAL_TEXT), std::uint32_t(IDC_IV_SELECTED_TEXT)})
        if (auto* button = dynamic_cast<QtDialogPushButton*>(Control(id)))
            button->SetSallyButton(QtDialogPushButton::SallyColorArrow);
    if (auto* link = dynamic_cast<QtDialogLink*>(Control(IDC_FILEMASK_HINT)))
    {
        const std::wstring hint = String(catalog_, IDS_MASKS_HINT);
        auto show = showHint_;
        link->SetHint([show, hint](const QPoint& at) {
            if (show)
                show(at, hint);
        }, hint);
    }
    ViewerLoadFont();
    auto check = [this](std::uint32_t id, bool on) {
        if (auto* box = dynamic_cast<QtDialogCheck*>(Control(id)))
            box->SetChecked(on);
    };
    check(IDC_COPYFINDTEXT, viewer_.copyFindText);
    check(IDC_CRLFEOL, viewer_.eolCrlf);
    check(IDC_CREOL, viewer_.eolCr);
    check(IDC_LFEOL, viewer_.eolLf);
    check(IDC_NULLEOL, viewer_.eolNull);
    if (QtDialogControl* tab = Control(IDC_TABSIZE))
        tab->SetText(std::to_wstring(viewer_.tabSize));
    check(IDC_SAVEONCLOSE, viewer_.savePosition);
    check(IDC_SETBYMAINWINDOW, !viewer_.savePosition);
    if (QtDialogControl* hex = Control(IDC_VIEW_INHEX))
        hex->SetText(viewer_.hexMasks);
    if (QtDialogControl* text = Control(IDC_VIEW_INTEXT))
        text->SetText(viewer_.textMasks);
    ViewerShowColors();
}

void QtConfigurationDialog::ViewerFromControls()
{
    // Transfer (ttDataFromWindow): the boxes, the tab size (checked by Validate first), the position, the masks; the
    // font and the colours are the page's own copies already
    auto checked = [this](std::uint32_t id, bool& value) {
        if (auto* box = dynamic_cast<QtDialogCheck*>(Control(id)))
            value = box->Checked();
    };
    checked(IDC_COPYFINDTEXT, viewer_.copyFindText);
    checked(IDC_CRLFEOL, viewer_.eolCrlf);
    checked(IDC_CREOL, viewer_.eolCr);
    checked(IDC_LFEOL, viewer_.eolLf);
    checked(IDC_NULLEOL, viewer_.eolNull);
    int tab = viewer_.tabSize;
    if (EditNumber(IDC_TABSIZE, tab))
        viewer_.tabSize = tab;
    checked(IDC_SAVEONCLOSE, viewer_.savePosition);
    if (const QtDialogControl* hex = Control(IDC_VIEW_INHEX))
        viewer_.hexMasks = hex->Text();
    if (const QtDialogControl* text = Control(IDC_VIEW_INTEXT))
        viewer_.textMasks = text->Text();
}

void QtConfigurationDialog::ViewerLoadFont()
{
    // LoadControls: the read-only field in the viewer's font (the custom one, else GetDefaultViewerLogFont) at the
    // field's own font height (GetWindowFontHeight), its text IDS_FONTDESCRIPTION with the points of the font's
    // height, the face (LocalViewerLogFont's, whichever is used) and default or custom
    auto* edit = dynamic_cast<QtDialogEdit*>(Control(IDE_VIEWERFONT));
    if (edit == nullptr)
        return;
    const sally::viewer::ViewerFont shown = viewer_.useCustomFont ? viewer_.font : sally::viewer::DefaultViewerFont();
    QtMenuFontSpec font = QtDialogFont(L"MS Shell Dlg", 8, 400, false);
    font.face = shown.face;
    font.weight = shown.weight;
    font.italic = shown.italic != 0;
    font.fixedPitch = true;
    edit->SetFont(font);
    const sally::viewer::ViewerFont described = viewer_.useCustomFont ? viewer_.font : sally::viewer::DefaultViewerFont();
    edit->SetText(sally::viewer::ViewerFontDescription(
        String(catalog_, IDS_FONTDESCRIPTION), described,
        String(catalog_, viewer_.useCustomFont ? IDS_FONTDESCRIPTION_CST : IDS_FONTDESCRIPTION_DEF)));
}

void QtConfigurationDialog::ViewerShowColors()
{
    // NormalText->SetColor, SelectedText->SetColor: the page's colours as UpdateViewerColors resolves them
    const std::array<SalRgb, 4> c = QtViewerColors(viewer_, Painter().Colors());
    if (auto* normal = dynamic_cast<QtDialogPushButton*>(Control(IDC_IV_NORMAL_TEXT)))
        normal->SetColorSample(c[sally::viewer::ViewerFgNormal], c[sally::viewer::ViewerBkNormal]);
    if (auto* selected = dynamic_cast<QtDialogPushButton*>(Control(IDC_IV_SELECTED_TEXT)))
        selected->SetColorSample(c[sally::viewer::ViewerFgSelected], c[sally::viewer::ViewerBkSelected]);
}

void QtConfigurationDialog::ViewerFontMenu()
{
    // IDB_VIEWERFONT: Use default font (checked when it is) and Use custom font... at the button's right top; the
    // custom one through ChooseFont (CF_FIXEDPITCHONLY, from the page's font)
    const QtDialogControl* button = Control(IDB_VIEWERFONT);
    if (!openCheckMenu_ || button == nullptr)
        return;
    std::vector<CheckRow> rows = {{1, String(catalog_, IDS_USEDEFAULTFONT), !viewer_.useCustomFont},
                                  {2, String(catalog_, IDS_USECUSTOMFONT), viewer_.useCustomFont}};
    const QRect r(mapToGlobal(button->Rect().topLeft()), button->Rect().size());
    QPointer<QtConfigurationDialog> self(this);
    openCheckMenu_(rows, r, [self](unsigned id) {
        if (self == nullptr || self->current_ != PageViewer)
            return;
        if (id == 1)
        {
            self->viewer_.useCustomFont = false;
            self->ViewerLoadFont();
        }
        if (id == 2 && self->chooseFont_)
            self->chooseFont_(self->viewer_.font,true, [self](const sally::viewer::ViewerFont& chosen) {
                if (self == nullptr)
                    return;
                self->viewer_.font = chosen;
                self->viewer_.useCustomFont = true;
                if (self->current_ == PageViewer)
                    self->ViewerLoadFont();
            });
    });
}

void QtConfigurationDialog::ViewerColorMenu(bool normal)
{
    // a colour button: Custom color of text... / Automatic color of text, a separator, the background's two (the
    // custom one checked unless SCF_DEFAULT); a custom colour through ChooseColor from the button's own, the
    // automatic one the theme's again
    const QtDialogControl* button = Control(normal ? IDC_IV_NORMAL_TEXT : IDC_IV_SELECTED_TEXT);
    if (!openCheckMenu_ || button == nullptr)
        return;
    const int fg = normal ? sally::viewer::ViewerFgNormal : sally::viewer::ViewerFgSelected;
    const int bk = normal ? sally::viewer::ViewerBkNormal : sally::viewer::ViewerBkSelected;
    const bool defaultFg = sally::viewer::ColorIsDefault(viewer_.colors[static_cast<size_t>(fg)]);
    const bool defaultBk = sally::viewer::ColorIsDefault(viewer_.colors[static_cast<size_t>(bk)]);
    std::vector<CheckRow> rows = {{1, String(catalog_, IDS_SETCOLOR_CUSTOM_FG), !defaultFg},
                                  {2, String(catalog_, IDS_SETCOLOR_SYSTEM_FG), defaultFg},
                                  {0, std::wstring(), false},
                                  {3, String(catalog_, IDS_SETCOLOR_CUSTOM_BK), !defaultBk},
                                  {4, String(catalog_, IDS_SETCOLOR_SYSTEM_BK), defaultBk}};
    const QRect r(mapToGlobal(button->Rect().topLeft()), button->Rect().size());
    QPointer<QtConfigurationDialog> self(this);
    openCheckMenu_(rows, r, [self, fg, bk](unsigned id) {
        if (self == nullptr || id == 0)
            return;
        const int index = id == 1 || id == 2 ? fg : bk;
        std::uint32_t& color = self->viewer_.colors[static_cast<size_t>(index)];
        if (id == 2 || id == 4)
        {
            color |= sally::viewer::ColorDefaultFlag << 24;
            self->ViewerShowColors();
            return;
        }
        if (!self->chooseColor_)
            return;
        const SalRgb current = QtViewerColors(self->viewer_, self->Painter().Colors())[static_cast<size_t>(index)];
        self->chooseColor_(current, self->colors_.custom.data(), [self, index](SalRgb chosen) {
            if (self == nullptr)
                return;
            std::uint32_t& c = self->viewer_.colors[static_cast<size_t>(index)];
            const std::uint32_t flags = ((c >> 24) & 0xFFu) & ~sally::viewer::ColorDefaultFlag;
            c = sally::viewer::Rgbf(chosen.R, chosen.G, chosen.B, flags);
            if (self->current_ == PageViewer)
                self->ViewerShowColors();
        });
    });
}

bool QtConfigurationDialog::ViewerValidate()
{
    // CCfgPageViewer::Validate: the tab size (EditLine: "Invalid number.", then the range on its leading digits:
    // "Tab size must be in range 1 to 30."), then the Text and the Hex masks ("File mask is syntactically
    // incorrect.", the field focused, the wrong character selected)
    int size = 0;
    const bool number = EditNumber(IDC_TABSIZE, size);
    if (!number || !sally::viewer::TabSizeValid(size))
    {
        if (!number) // one message: what is no number has no range
            QtMessageBox::Start(L"Sally", String(catalog_, IDS_INVALIDNUMBER), QtSystemIcon::Exclamation, Painter(), this);
        else
            QtMessageBox::Start(String(catalog_, IDS_ERRORTITLE), String(catalog_, IDS_BADTABSIZE), QtSystemIcon::Exclamation,
                                Painter(), this);
        SetFocusToId(IDC_TABSIZE);
        return false;
    }
    for (std::uint32_t id : {std::uint32_t(IDC_VIEW_INTEXT), std::uint32_t(IDC_VIEW_INHEX)})
    {
        const QtDialogControl* field = Control(id);
        MaskGroup group;
        int errorPos = 0;
        if (field != nullptr && !group.Prepare(field->Text(), false, errorPos))
        {
            QtMessageBox::Start(String(catalog_, IDS_ERRORTITLE), String(catalog_, IDS_INCORRECTSYNTAX), QtSystemIcon::Exclamation,
                                Painter(), this);
            SetFocusToId(id);
            if (auto* edit = dynamic_cast<QtDialogEdit*>(Control(id)))
                edit->SetEditSelection(errorPos, errorPos + 1);
            return false;
        }
    }
    return true;
}

// ---- Archivers (IDD_CFGPAGE_ARCHIVERS) ---------------------------------------------------------

void QtConfigurationDialog::ArchiveLocationsToControls()
{
    static_assert(std::size(packers::PredefinedArchivers) == archives::ExternalArchiverCount);
    auto* list = ReplaceControl<QtDialogListBox>(IDC_P3_LIST);
    list->SetNested(true);
    list->SetTextRows([labels = ArchiverChoices(catalog_)](int row)
                      { return labels.at(row); });
    list->SetItemHeight(Text().Metrics().height + 1);
    for (int i = 0; i < archives::ExternalArchiverCount; ++i)
        list->InsertRow(-1);
    list->SetSelChange([this](int row)
                       { LoadArchiveLocation(row); });
    for (auto id : {IDC_P3_VIEW_BROWSE, IDC_P3_EDIT_BROWSE})
        if (auto* button = dynamic_cast<QtDialogPushButton*>(Control(id)))
            button->SetSallyButton(QtDialogPushButton::SallyRightArrow);
    ElasticLayout(IDC_P3_LIST);
    list->SetCurSel(0);
    LoadArchiveLocation(0);
}

void QtConfigurationDialog::LoadArchiveLocation(int row)
{
    if (row < 0 || row >= archives::ExternalArchiverCount)
        return;
    const auto& spec = packers::PredefinedArchivers[row];
    locationLoading_ = true;
    const auto pack = packers::ArchiverExecutable(values_.executables, spec.packVar);
    PackersSetText(IDC_P3_VIEW, spec.unpackVar ? packers::ArchiverExecutable(values_.executables, spec.unpackVar) : pack, false);
    PackersSetText(IDC_P3_EDIT, pack, false);
    Control(IDC_P3_EDIT)->SetEnabled(spec.unpackVar != nullptr);
    Control(IDC_P3_EDIT_BROWSE)->SetEnabled(spec.unpackVar != nullptr);
    locationLoading_ = false;
}

bool QtConfigurationDialog::ValidateArchiveLocations()
{
    for (int row = 0; row < archives::ExternalArchiverCount; ++row)
    {
        const auto& spec = packers::PredefinedArchivers[row];
        for (auto id : {IDC_P3_VIEW, IDC_P3_EDIT})
        {
            if (id == IDC_P3_EDIT && !spec.unpackVar)
                continue;
            const auto path = packers::ArchiverExecutable(values_.executables, id == IDC_P3_VIEW && spec.unpackVar ? spec.unpackVar : spec.packVar);
            unicode::WideVarError error;
            const bool empty = path.find_first_not_of(L' ') == std::wstring::npos;
            if (!empty && unicode::ValidateWideVarNames(path.c_str(), usermenu::CommandVariables, error))
                continue;
            auto* list = dynamic_cast<QtDialogListBox*>(Control(IDC_P3_LIST));
            list->SetCurSel(row);
            LoadArchiveLocation(row);
            const auto message = empty ? String(catalog_, IDS_THEPATHISINVALID)
                                       : usermenu::ErrorText(error, [this](std::uint32_t text)
                                                             { return String(catalog_, text); });
            QtMessageBox::Start(String(catalog_, IDS_ERRORTITLE), message, QtSystemIcon::Exclamation, Painter(), this);
            SetFocusToId(id);
            if (auto* edit = dynamic_cast<QtDialogEdit*>(Control(id)))
                edit->SetEditSelection(empty ? 0 : error.Position1, empty ? -1 : error.Position2);
            return false;
        }
    }
    return true;
}

void QtConfigurationDialog::ArchiversToControls()
{
    // CCfgPageArchivers::Transfer (dialogsp.cpp:25-33)
    auto set = [this](std::uint32_t id, bool on) {
        if (auto* box = dynamic_cast<QtDialogCheck*>(Control(id)))
            box->SetChecked(on);
        else if (auto* btn = dynamic_cast<QtDialogPushButton*>(Control(id)))
            btn->SetChecked(on);
    };
    set(IDC_ARCH_ANOTHERPANELP, values_.anotherPanelForPack);
    set(IDC_ARCH_ANOTHERPANELU, values_.anotherPanelForUnpack);
    set(IDC_ARCH_ARCHIVENAME, values_.subdirByArchive);
}

void QtConfigurationDialog::ArchiversFromControls()
{
    auto get = [this](std::uint32_t id) {
        if (const auto* box = dynamic_cast<const QtDialogCheck*>(Control(id)))
            return box->Checked();
        if (const auto* btn = dynamic_cast<const QtDialogPushButton*>(Control(id)))
            return btn->Checked();
        return false;
    };
    values_.anotherPanelForPack = get(IDC_ARCH_ANOTHERPANELP);
    values_.anotherPanelForUnpack = get(IDC_ARCH_ANOTHERPANELU);
    values_.subdirByArchive = get(IDC_ARCH_ARCHIVENAME);
}

// ---- Packers in Pack Dialog Box, Unpackers in Unpack Dialog Box ---------------------------------

void QtConfigurationDialog::PackersToControls()
{
    // CCfgPagePackers / CCfgPageUnpackers, WM_INITDIALOG and Transfer (dialogsp.cpp:58-87, 469-500): the edit list
    // box with the entries' titles and the empty row after them, the first entry selected.
    const bool packers = current_ == PagePackers;
    const auto loadText = [this](int id) { return String(catalog_, static_cast<std::uint32_t>(id)); };
    if (packers && !values_.packers)
    {
        values_.packers.emplace();
        sally::packers::UpgradePackers(*values_.packers, 0, loadText);
        sally::packers::ConvertOldEntryTypes(*values_.packers, true, values_.zipPluginIndex, values_.tarPluginIndex,
                                             values_.pakPluginIndex, true);
    }
    if (!packers && !values_.unpackers)
    {
        values_.unpackers.emplace();
        sally::packers::UpgradeUnpackers(*values_.unpackers, 0, loadText);
        sally::packers::ConvertOldEntryTypes(*values_.unpackers, true, values_.zipPluginIndex, values_.tarPluginIndex,
                                             values_.pakPluginIndex, true);
    }
    packersLoading_ = true;
    auto* list = ReplaceControl<QtDialogListBox>(packers ? IDC_P1_LIST : IDC_P2_LIST); // dialogsp.cpp:286, 682
    auto* header = ReplaceControl<QtDialogToolbarHeader>(packers ? IDC_P1_NAME : IDC_P2_NAME); // MakeHeader :289, 685
    if (list == nullptr || header == nullptr)
        return;
    list->SetNested(true);
    header->SetNested(true);
    std::vector<std::wstring> tips;
    for (std::uint32_t tip : {IDS_EDTLB_MODIFY, IDS_EDTLB_NEW, IDS_EDTLB_DELETE, IDS_EDTLB_SORT, IDS_EDTLB_UP, IDS_EDTLB_DOWN})
        tips.push_back(String(catalog_, tip));
    header->Align(list->Rect(), ConfigHeaderModify | ConfigHeaderNew | ConfigHeaderDelete | ConfigHeaderUp | ConfigHeaderDown, tips);
    ElasticLayout(packers ? IDC_P1_LIST : IDC_P2_LIST); // ElasticVerticalLayout(1, IDC_P1_LIST) :296, 694
    list->SetItemHeight(std::max(Text().Metrics().height + 4, 16));
    list->SetBackground(Painter().Colors().window);
    list->ResetContent();
    const int count = packers ? values_.packers->Count() : values_.unpackers->Count();
    for (int i = 0; i <= count; i++)
        list->InsertRow(-1);
    list->SetDrawRow([this](QImage& image, const QRect& r, int row, bool selected, bool focused) {
        AssociationDrawRow(image, r, row, selected, focused);
    });
    list->SetRowName([this](int row) { return AssociationRowText(row).value_or(std::wstring()); });
    list->SetSelChange([this](int) {
        // LBN_SELCHANGE: LoadControls, EnableControls (dialogsp.cpp:311-316, 709-714)
        PackersLoadControls();
        PackersEnableControls();
    });
    list->SetOnKey([this, list](int key, Qt::KeyboardModifiers modifiers, const std::wstring& typed) {
        // CEditListBox's WM_KEYDOWN (F2 edits, Insert a new entry, Delete) and WM_CHAR (a character starts the edit
        // with it), Alt+Up and Alt+Down move the entry - as the Archives Associations page's list
        if (key == Qt::Key_F2)
            PackersEdit(std::wstring());
        else if (key == Qt::Key_Insert)
            PackersNew();
        else if (key == Qt::Key_Delete)
            PackersDelete();
        else if ((modifiers & Qt::AltModifier) != 0 && (key == Qt::Key_Up || key == Qt::Key_Down))
            PackersMove(key == Qt::Key_Up);
        else if (!typed.empty() && typed[0] >= L' ' && (modifiers & (Qt::ControlModifier | Qt::AltModifier)) == 0)
            PackersEdit(typed);
        else
            return false;
        Repaint();
        return true;
    });
    list->SetOnEndEdit([this](int row, const std::wstring* text) { PackersEndEdit(row, text); });
    list->SetDoubleClick([this] { PackersEdit(std::wstring()); }); // CEditListBox's WM_LBUTTONDBLCLK
    header->SetOnButton([this, packers, list](int button) {
        if (FocusedId() != (packers ? IDC_P1_LIST : IDC_P2_LIST))
            SetFocusToId(packers ? IDC_P1_LIST : IDC_P2_LIST);
        if (button == 1) // TLBHDR_MODIFY
            PackersEdit(std::wstring());
        else if (button == 2) // TLBHDR_NEW
            PackersNew();
        else if (button == 3) // TLBHDR_DELETE: EDTLBN_DELETEITEM (dialogsp.cpp:417-424, 801-808)
            PackersDelete();
        else if (button == 5 || button == 6) // TLBHDR_UP, TLBHDR_DOWN: EDTLBN_MOVEITEM2 (:407-415, 791-799)
            PackersMove(button == 5);
        Repaint();
    });
    // ChangeToArrowButton (dialogsp.cpp:291-294, 687-688); their menus come with part c
    for (std::uint32_t id : packers ? std::vector<std::uint32_t>{IDC_P1_CPCMD_BROWSE, IDC_P1_CPARG_BROWSE, IDC_P1_MVCMD_BROWSE, IDC_P1_MVARG_BROWSE}
                                    : std::vector<std::uint32_t>{IDC_P2_EXCMD_BROWSE, IDC_P2_EXARG_BROWSE})
        if (auto* browse = dynamic_cast<QtDialogPushButton*>(Control(id)))
            browse->SetSallyButton(QtDialogPushButton::SallyRightArrow);
    // Transfer: "External Program" (IDS_PUT_EXTERNAL) then the plugins that pack or unpack (GetCustomPackerIndex,
    // dialogsp.cpp:63-77, 474-488)
    if (auto* type = dynamic_cast<QtDialogListCombo*>(Control(packers ? IDC_P1_TYPE : IDC_P2_TYPE)))
    {
        type->SetItems(WithPluginChoices({String(catalog_, IDS_PUT_EXTERNAL)}, packers ? values_.customPackPlugins : values_.customUnpackPlugins));
        type->SetSelChange([this](int) {
            // CBN_SELCHANGE: StoreControls, EnableControls (dialogsp.cpp:303-309, 701-707)
            PackersStoreControls();
            PackersEnableControls();
        });
    }
    list->SetCurSel(0);
    packersLoading_ = false;
    PackersLoadControls();
    PackersEnableControls();
}

void QtConfigurationDialog::PackersCommandMenu(std::uint32_t buttonId, std::uint32_t editId)
{
    // TrackExecuteMenu(CmdCustomPackers) (dialogsp.cpp:320-345, 718-723; pack_format_config.cpp:340-357): the
    // archivers' program variables (common/PackerConfig.h PackerPrograms), separator, and "Browse for Executable"
    // (EXECUTE_BROWSE, IDS_PACK_EXE_BROWSE)
    const QtDialogControl* button = Control(buttonId);
    if (!openMenu_ || button == nullptr)
        return;
    const auto& programs = sally::packers::PackerPrograms;
    std::vector<std::pair<unsigned, std::wstring>> rows;
    for (size_t i = 0; i < std::size(programs); i++)
        rows.emplace_back(static_cast<unsigned>(i + 1), String(catalog_, static_cast<std::uint32_t>(programs[i].textId)));
    const unsigned browseId = static_cast<unsigned>(std::size(programs) + 1);
    rows.emplace_back(0u, std::wstring());
    rows.emplace_back(browseId, String(catalog_, IDS_PACK_EXE_BROWSE));
    const QRect global(mapToGlobal(button->Rect().topLeft()), button->Rect().size());
    const int page = current_;
    QPointer<QtConfigurationDialog> self(this);
    openMenu_(rows, global, [self, page, editId, browseId](unsigned chosen) {
        const auto& table = sally::packers::PackerPrograms;
        if (self == nullptr || self->current_ != page || chosen == 0)
            return;
        auto* edit = dynamic_cast<QtDialogEdit*>(self->Control(editId));
        if (edit == nullptr)
            return;
        if (chosen == browseId)
        {
            if (!self->browseFile_)
                return;
            self->browseFile_(sally::packers::PackerCommandPath(edit->Text()), [self, page, editId](const std::wstring& chosenFile) {
                if (self == nullptr || self->current_ != page)
                    return;
                auto* field = dynamic_cast<QtDialogEdit*>(self->Control(editId));
                if (field == nullptr)
                    return;
                const std::wstring file = sally::packers::PackerBrowsedCommand(NativePathFlavor(), chosenFile);
                field->SetText(file);
                self->EditUpdated(editId);
                self->SetFocusToId(editId);
                field->SetEditSelection(static_cast<int>(file.size()), static_cast<int>(file.size()));
                self->Repaint();
            });
            return;
        }
        if (chosen > std::size(table))
            return;
        const std::wstring text = std::wstring(L"$(") + table[chosen - 1].variable + L")";
        edit->SetText(text);
        self->EditUpdated(editId); // EN_CHANGE: StoreControls
        self->SetFocusToId(editId);
        edit->SetEditSelection(static_cast<int>(text.size()), static_cast<int>(text.size()));
        self->Repaint();
    });
}

void QtConfigurationDialog::PackersArgumentsMenu(std::uint32_t buttonId, std::uint32_t editId)
{
    // TrackExecuteMenu(ArgsCustomPackers) (dialogsp.cpp:327-345, 725-730; common/PackerConfig.h PackerArguments):
    // inserts $(Variable) replacing the current selection in the Arguments edit
    const QtDialogControl* button = Control(buttonId);
    if (!openMenu_ || button == nullptr)
        return;
    const auto& args = sally::packers::PackerArguments;
    std::vector<std::pair<unsigned, std::wstring>> rows;
    for (size_t i = 0; i < std::size(args); i++)
        rows.emplace_back(args[i].textId == 0 ? 0u : static_cast<unsigned>(i + 1),
                          args[i].textId == 0 ? std::wstring() : String(catalog_, static_cast<std::uint32_t>(args[i].textId)));
    const QRect global(mapToGlobal(button->Rect().topLeft()), button->Rect().size());
    const int page = current_;
    QPointer<QtConfigurationDialog> self(this);
    openMenu_(rows, global, [self, page, editId](unsigned chosen) {
        const auto& table = sally::packers::PackerArguments;
        if (self == nullptr || self->current_ != page || chosen == 0 || chosen > std::size(table) ||
            table[chosen - 1].variable == nullptr)
            return;
        auto* edit = dynamic_cast<QtDialogEdit*>(self->Control(editId));
        if (edit == nullptr)
            return;
        const std::wstring text = std::wstring(L"$(") + table[chosen - 1].variable + L")";
        edit->ReplaceSelection(text);
        const int caret = edit->SelectionEnd();
        self->EditUpdated(editId); // EN_CHANGE: StoreControls
        self->SetFocusToId(editId);
        edit->SetEditSelection(caret, caret);
        self->Repaint();
    });
}

void QtConfigurationDialog::PackersFromControls()
{
    // an edit still open is kept (as ArchiveAssocFromControls)
    auto* list = dynamic_cast<QtDialogListBox*>(Control(current_ == PagePackers ? IDC_P1_LIST : IDC_P2_LIST));
    if (list != nullptr && list->Editing())
        list->EndEdit(true);
}

void QtConfigurationDialog::PackersNew()
{
    // OnNew: the empty row selected and its name edited (as the Archives Associations page)
    auto* list = dynamic_cast<QtDialogListBox*>(Control(current_ == PagePackers ? IDC_P1_LIST : IDC_P2_LIST));
    if (list == nullptr)
        return;
    const int count = current_ == PagePackers ? values_.packers->Count() : values_.unpackers->Count();
    list->SetCurSel(count);
    PackersLoadControls();
    PackersEnableControls();
    PackersEdit(std::wstring());
}

void QtConfigurationDialog::PackersEdit(const std::wstring& typed)
{
    // OnBeginEdit: the selected entry's name (the empty row: nothing), all selected; a typed character replaces it
    auto* list = dynamic_cast<QtDialogListBox*>(Control(current_ == PagePackers ? IDC_P1_LIST : IDC_P2_LIST));
    if (list == nullptr || list->Selected() < 0)
        return;
    const int index = PackersSelected();
    std::wstring title;
    if (index >= 0)
        title = current_ == PagePackers ? values_.packers->items[static_cast<size_t>(index)].title
                                        : values_.unpackers->items[static_cast<size_t>(index)].title;
    list->EditRow(title);
    if (!typed.empty())
        list->TypeIntoEdit(typed);
}

void QtConfigurationDialog::PackersEndEdit(int row, const std::wstring* text)
{
    auto* list = dynamic_cast<QtDialogListBox*>(Control(current_ == PagePackers ? IDC_P1_LIST : IDC_P2_LIST));
    if (list == nullptr)
        return;
    // EDTLBN_GETDISPINFO, edtlbSetData (dialogsp.cpp:371-392, 755-776): the empty row's name a new External Program
    // - a packer with "Support long names" and "Pack to archive and then delete from disk" checked, an unpacker with
    // "Support long names" - no extension and empty commands; another row's its new name (SetPackerTitle); then
    // LoadControls, EnableControls
    const bool packers = current_ == PagePackers;
    const int count = packers ? values_.packers->Count() : values_.unpackers->Count();
    if (text != nullptr && row >= 0)
    {
        if (row >= count)
        {
            if (packers)
            {
                sally::packers::PackerEntry e;
                e.type = sally::packers::PackerTypeExternal;
                e.title = *text;
                e.supportLongNames = true;
                e.supportMove = true;
                const int index = values_.packers->Add(false);
                values_.packers->items[static_cast<size_t>(index)] = sally::packers::PackerEntry::Filled(e, false);
                if (values_.packers->preferred == -1) // SetPacker: the first valid entry becomes the preferred one
                    values_.packers->preferred = index;
            }
            else
            {
                sally::packers::UnpackerEntry e;
                e.type = sally::packers::UnpackerTypeExternal;
                e.title = *text;
                e.supportLongNames = true;
                const int index = values_.unpackers->Add(false);
                values_.unpackers->items[static_cast<size_t>(index)] = sally::packers::UnpackerEntry::Filled(e, false);
                if (values_.unpackers->preferred == -1)
                    values_.unpackers->preferred = index;
            }
            list->InsertRow(-1);
        }
        else if (packers)
            values_.packers->items[static_cast<size_t>(row)].title = *text;
        else
            values_.unpackers->items[static_cast<size_t>(row)].title = *text;
        (packers ? values_.packersDirty : values_.unpackersDirty) = true;
    }
    PackersLoadControls();
    PackersEnableControls();
}

int QtConfigurationDialog::PackersSelected() const
{
    const bool packers = current_ == PagePackers;
    const auto* list = dynamic_cast<const QtDialogListBox*>(Control(packers ? IDC_P1_LIST : IDC_P2_LIST));
    const int count = packers ? (values_.packers ? values_.packers->Count() : 0)
                              : (values_.unpackers ? values_.unpackers->Count() : 0);
    const int row = list != nullptr ? list->Selected() : -1;
    return row >= 0 && row < count ? row : -1;
}

void QtConfigurationDialog::PackersSetText(std::uint32_t id, const std::wstring& value, bool selectAll)
{
    if (auto* edit = dynamic_cast<QtDialogEdit*>(Control(id)))
    {
        edit->SetText(value);
        if (selectAll)
            edit->SetEditSelection(0, -1); // EM_SETSEL 0, -1: so a pick from the arrow's menu replaces it
    }
}

void QtConfigurationDialog::PackersSetChecked(std::uint32_t id, bool checked)
{
    // CheckDlgButton(..., checked ? BST_CHECKED : BST_UNCHECKED)
    if (auto* box = dynamic_cast<QtDialogPushButton*>(Control(id)))
        box->SetChecked(checked);
}

bool QtConfigurationDialog::PackersChecked(std::uint32_t id) const
{
    // IsDlgButtonChecked(...) == BST_CHECKED
    const auto* box = dynamic_cast<const QtDialogPushButton*>(Control(id)); // BS_AUTOCHECKBOX: a button
    return box != nullptr && box->Checked();
}

std::wstring QtConfigurationDialog::PackersText(std::uint32_t id) const
{
    return Control(id) != nullptr ? Control(id)->Text() : std::wstring();
}

void QtConfigurationDialog::PackersLoadControls()
{
    // LoadControls (dialogsp.cpp:121-179, 546-594): the extension, the type in the combo (External Program: 0; a
    // plugin's entry: 1 + its position in customPackPlugins/customUnpackPlugins, -1 when unlisted), an external
    // entry's commands (the arguments selected whole), the options; no entry: everything empty
    packersLoading_ = true;
    const int index = PackersSelected();
    auto comboFor = [](int type, bool external, const std::vector<std::pair<int, std::wstring>>& plugins) {
        if (external)
            return 0;
        if (type < 0)
        {
            const int target = -type - 1;
            for (size_t i = 0; i < plugins.size(); i++)
                if (plugins[i].first == target)
                    return static_cast<int>(i) + 1;
        }
        return -1;
    };
    if (current_ == PagePackers)
    {
        const sally::packers::PackerEntry e = index >= 0 ? values_.packers->items[static_cast<size_t>(index)] : sally::packers::PackerEntry();
        const bool copy = index >= 0 && e.IsExternal();
        const bool move = copy && e.supportMove;
        PackersSetText(IDC_P1_EXT, index >= 0 ? e.ext : std::wstring(), false);
        if (auto* combo = dynamic_cast<QtDialogListCombo*>(Control(IDC_P1_TYPE)))
            combo->SetSelected(index >= 0 ? comboFor(e.type, e.IsExternal(), values_.customPackPlugins) : -1);
        PackersSetText(IDC_P1_CPCMD, copy ? e.cmdExecCopy : std::wstring(), false);
        PackersSetText(IDC_P1_CPARG, copy ? e.cmdArgsCopy : std::wstring(), true);
        PackersSetChecked(IDC_P1_MOVE, move);
        PackersSetText(IDC_P1_MVCMD, move ? e.cmdExecMove : std::wstring(), false);
        PackersSetText(IDC_P1_MVARG, move ? e.cmdArgsMove : std::wstring(), true);
        PackersSetChecked(IDC_P1_LONG, index >= 0 && e.supportLongNames);
        PackersSetChecked(IDC_P1_ANSI, index >= 0 && e.needANSIListFile);
    }
    else
    {
        const sally::packers::UnpackerEntry e = index >= 0 ? values_.unpackers->items[static_cast<size_t>(index)] : sally::packers::UnpackerEntry();
        const bool copy = index >= 0 && e.IsExternal();
        PackersSetText(IDC_P2_EXT, index >= 0 ? e.ext : std::wstring(), false);
        if (auto* combo = dynamic_cast<QtDialogListCombo*>(Control(IDC_P2_TYPE)))
            combo->SetSelected(index >= 0 ? comboFor(e.type, e.IsExternal(), values_.customUnpackPlugins) : -1);
        PackersSetText(IDC_P2_EXCMD, copy ? e.cmdExecExtract : std::wstring(), false);
        PackersSetText(IDC_P2_EXARG, copy ? e.cmdArgsExtract : std::wstring(), true);
        PackersSetChecked(IDC_P2_LONG, index >= 0 && e.supportLongNames);
        PackersSetChecked(IDC_P2_ANSI, index >= 0 && e.needANSIListFile);
    }
    packersLoading_ = false;
    Repaint();
}

void QtConfigurationDialog::PackersStoreControls()
{
    // StoreControls (dialogsp.cpp:181-237, 596-642): the fields into the selected entry at once (Dirty); External
    // Program keeps the commands and options, the move ones only with "Pack to archive and then delete from disk"
    // (Entry::Filled: what SetPacker/SetUnpacker keep); a plugin combo selection maps to -pluginIndex - 1; an
    // unlisted selection (-1) keeps the entry's stored type unchanged
    const int index = PackersSelected();
    if (packersLoading_ || index < 0)
        return;
    const bool packers = current_ == PagePackers;
    const auto* combo = dynamic_cast<const QtDialogListCombo*>(Control(packers ? IDC_P1_TYPE : IDC_P2_TYPE));
    const int sel = combo != nullptr ? combo->Selected() : -1;
    const auto& plugins = packers ? values_.customPackPlugins : values_.customUnpackPlugins;
    const bool external = sel == 0;
    const bool pluginSel = sel >= 1 && static_cast<size_t>(sel - 1) < plugins.size();
    if (packers)
    {
        values_.packersDirty = true;
        sally::packers::PackerEntry& e = values_.packers->items[static_cast<size_t>(index)];
        sally::packers::PackerEntry src;
        src.type = external ? sally::packers::PackerTypeExternal : (pluginSel ? -plugins[static_cast<size_t>(sel - 1)].first - 1 : e.type);
        src.title = e.title;
        src.ext = PackersText(IDC_P1_EXT);
        src.cmdExecCopy = PackersText(IDC_P1_CPCMD);
        src.cmdArgsCopy = PackersText(IDC_P1_CPARG);
        src.supportMove = PackersChecked(IDC_P1_MOVE);
        src.cmdExecMove = PackersText(IDC_P1_MVCMD);
        src.cmdArgsMove = PackersText(IDC_P1_MVARG);
        src.supportLongNames = PackersChecked(IDC_P1_LONG);
        src.needANSIListFile = PackersChecked(IDC_P1_ANSI);
        e = sally::packers::PackerEntry::Filled(src, (external || pluginSel) ? false : e.oldType);
    }
    else
    {
        values_.unpackersDirty = true;
        sally::packers::UnpackerEntry& e = values_.unpackers->items[static_cast<size_t>(index)];
        sally::packers::UnpackerEntry src;
        src.type = external ? sally::packers::UnpackerTypeExternal : (pluginSel ? -plugins[static_cast<size_t>(sel - 1)].first - 1 : e.type);
        src.title = e.title;
        src.ext = PackersText(IDC_P2_EXT);
        src.cmdExecExtract = PackersText(IDC_P2_EXCMD);
        src.cmdArgsExtract = PackersText(IDC_P2_EXARG);
        src.supportLongNames = PackersChecked(IDC_P2_LONG);
        src.needANSIListFile = PackersChecked(IDC_P2_ANSI);
        e = sally::packers::UnpackerEntry::Filled(src, (external || pluginSel) ? false : e.oldType);
    }
}

void QtConfigurationDialog::PackersEnableControls()
{
    // EnableControls (dialogsp.cpp:239-275, 644-671): the extension and the combo with an entry; External Program
    // enables the commands with their arrows and the options, the move ones only while checked
    if (packersLoading_)
        return;
    const bool valid = PackersSelected() >= 0;
    const auto* combo = dynamic_cast<const QtDialogListCombo*>(Control(current_ == PagePackers ? IDC_P1_TYPE : IDC_P2_TYPE));
    const bool copy = valid && combo != nullptr && combo->Selected() == 0;
    auto enable = [this](std::initializer_list<std::uint32_t> ids, bool on) {
        for (std::uint32_t id : ids)
            if (QtDialogControl* control = Control(id))
                control->SetEnabled(on);
    };
    if (current_ == PagePackers)
    {
        enable({IDC_P1_EXT, IDC_P1_TYPE}, valid);
        enable({IDC_P1_CPCMD, IDC_P1_CPCMD_BROWSE, IDC_P1_CPARG, IDC_P1_CPARG_BROWSE, IDC_P1_MOVE, IDC_P1_LONG, IDC_P1_ANSI}, copy);
        enable({IDC_P1_MVCMD, IDC_P1_MVCMD_BROWSE, IDC_P1_MVARG, IDC_P1_MVARG_BROWSE}, copy && PackersChecked(IDC_P1_MOVE));
    }
    else
    {
        enable({IDC_P2_EXT, IDC_P2_TYPE}, valid);
        enable({IDC_P2_EXCMD, IDC_P2_EXCMD_BROWSE, IDC_P2_EXARG, IDC_P2_EXARG_BROWSE, IDC_P2_LONG, IDC_P2_ANSI}, copy);
    }
    // CEditListBox's commands, as AssociationEnableHeader: New always, Modify and Delete on an entry, Up and Down
    // where it can move
    const int index = PackersSelected();
    const int count = current_ == PagePackers ? values_.packers->Count() : values_.unpackers->Count();
    unsigned mask = ConfigHeaderNew;
    if (index >= 0)
    {
        mask |= ConfigHeaderModify | ConfigHeaderDelete;
        if (index > 0)
            mask |= ConfigHeaderUp;
        if (index + 1 < count)
            mask |= ConfigHeaderDown;
    }
    if (auto* header = dynamic_cast<QtDialogToolbarHeader*>(Control(current_ == PagePackers ? IDC_P1_NAME : IDC_P2_NAME)))
        header->EnableButtons(mask);
    Repaint();
}

void QtConfigurationDialog::PackersDelete()
{
    // EDTLBN_DELETEITEM: DeletePacker / DeleteUnpacker (the preferred entry follows), the next row selected
    const int index = PackersSelected();
    auto* list = dynamic_cast<QtDialogListBox*>(Control(current_ == PagePackers ? IDC_P1_LIST : IDC_P2_LIST));
    if (index < 0 || list == nullptr)
        return;
    if (current_ == PagePackers)
    {
        values_.packers->Delete(index);
        values_.packersDirty = true;
    }
    else
    {
        values_.unpackers->Delete(index);
        values_.unpackersDirty = true;
    }
    list->DeleteRow(index);
    list->SetCurSel(index);
    PackersLoadControls();
    PackersEnableControls();
}

void QtConfigurationDialog::PackersMove(bool up)
{
    // EDTLBN_MOVEITEM2: MovePacker / MoveUnpacker to the neighbour's place, the selection following it
    const int index = PackersSelected();
    auto* list = dynamic_cast<QtDialogListBox*>(Control(current_ == PagePackers ? IDC_P1_LIST : IDC_P2_LIST));
    const int count = current_ == PagePackers ? values_.packers->Count() : values_.unpackers->Count();
    const int to = index + (up ? -1 : 1);
    if (index < 0 || list == nullptr || to < 0 || to >= count)
        return;
    if (current_ == PagePackers)
    {
        values_.packers->Move(index, to);
        values_.packersDirty = true;
    }
    else
    {
        values_.unpackers->Move(index, to);
        values_.unpackersDirty = true;
    }
    list->SetCurSel(to);
    PackersLoadControls();
    PackersEnableControls();
}

bool QtConfigurationDialog::PackersValidate()
{
    // Validate (dialogsp.cpp:91-118, 503-544), in order: an external entry needs a non-blank command (the packers'
    // move command too while moving is on): "The path is invalid." (ValidatePathIsNotEmpty); an unpacker's masks,
    // trailing spaces cut, must not be empty nor wrong: "File mask is syntactically incorrect." (IDS_INCORRECTSYNTAX)
    // with the bad character selected; the entry selected and the field focused
    const bool packers = current_ == PagePackers;
    auto* list = dynamic_cast<QtDialogListBox*>(Control(packers ? IDC_P1_LIST : IDC_P2_LIST));
    auto blank = [](const std::wstring& s) { return s.find_first_not_of(L' ') == std::wstring::npos; };
    auto fail = [&](int i, std::uint32_t field, std::uint32_t message, int errorPos) {
        if (list != nullptr)
            list->SetCurSel(i);
        PackersLoadControls();
        PackersEnableControls();
        // gPrompter->ShowError(LoadStrW(IDS_ERRORTITLE), LoadStrW(...)), as AssociationValidate shows it
        QtMessageBox::Start(String(catalog_, IDS_ERRORTITLE), String(catalog_, message), QtSystemIcon::Exclamation, Painter(), this);
        SetFocusToId(field);
        if (errorPos >= 0)
            if (auto* edit = dynamic_cast<QtDialogEdit*>(Control(field)))
                edit->SetEditSelection(errorPos, errorPos + 1);
        return false;
    };
    if (packers)
    {
        for (int i = 0; i < values_.packers->Count(); i++)
        {
            const sally::packers::PackerEntry& e = values_.packers->items[static_cast<size_t>(i)];
            if (!e.IsExternal())
                continue;
            if (blank(e.cmdExecCopy))
                return fail(i, IDC_P1_CPCMD, IDS_THEPATHISINVALID, -1);
            if (e.supportMove && blank(e.cmdExecMove))
                return fail(i, IDC_P1_MVCMD, IDS_THEPATHISINVALID, -1);
        }
        return true;
    }
    for (int i = 0; i < values_.unpackers->Count(); i++)
    {
        const sally::packers::UnpackerEntry& e = values_.unpackers->items[static_cast<size_t>(i)];
        if (e.IsExternal() && blank(e.cmdExecExtract))
            return fail(i, IDC_P2_EXCMD, IDS_THEPATHISINVALID, -1);
        std::wstring masks = e.ext;
        const size_t last = masks.find_last_not_of(L' ');
        masks.resize(last == std::wstring::npos ? 0 : last + 1);
        if (masks.empty())
            return fail(i, IDC_P2_EXT, IDS_INCORRECTSYNTAX, -1);
        int errorPos = 0;
        MaskGroup group; // CMaskGroup::PrepareMasks (dialogsp.cpp:532-534), as the page's other mask fields check
        if (!group.Prepare(masks, false, errorPos))
            return fail(i, IDC_P2_EXT, IDS_INCORRECTSYNTAX, errorPos);
    }
    return true;
}

// ---- Viewers, Alternate Viewers, Editors ---------------------------------------------------------

int QtConfigurationDialog::AssociationKind() const
{
    return current_ == PageViewers ? 0 : current_ == PageAltViewers ? 1 : 2;
}

int QtConfigurationDialog::AssociationCount(int kind) const
{
    return kind == 0   ? static_cast<int>(associations_.viewers.size())
           : kind == 1 ? static_cast<int>(associations_.altViewers.size())
                       : static_cast<int>(associations_.editors.size());
}

int QtConfigurationDialog::AssociationSelected() const
{
    const auto* list = dynamic_cast<const QtDialogListBox*>(Control(IDL_FILEMASKS));
    const int row = list != nullptr ? list->Selected() : -1;
    return row >= 0 && row < AssociationCount(AssociationKind()) ? row : -1;
}

void QtConfigurationDialog::AssociationsToControls()
{
    // WM_INITDIALOG: the edit list box (CEditListBox: rows of max(tmHeight + 4, 16), the masks and the empty row after
    // them) with its header (Modify, New, Delete, Up, Down) over "File masks priority list", the browse arrows, the
    // list elastic; Transfer: the viewer types into the combo (External Viewer, Internal Viewer, the plugins'
    // viewers: none in the Qt build), the first line selected, LoadControls, EnableControls
    associationLoading_ = true;
    const int kind = AssociationKind();
    auto* list = ReplaceControl<QtDialogListBox>(IDL_FILEMASKS);
    auto* header = ReplaceControl<QtDialogToolbarHeader>(IDS_MASKSHDR);
    if (list == nullptr || header == nullptr)
        return;
    list->SetNested(true);
    header->SetNested(true);
    std::vector<std::wstring> tips;
    for (std::uint32_t tip : {IDS_EDTLB_MODIFY, IDS_EDTLB_NEW, IDS_EDTLB_DELETE, IDS_EDTLB_SORT, IDS_EDTLB_UP, IDS_EDTLB_DOWN})
        tips.push_back(String(catalog_, tip));
    header->Align(list->Rect(), ConfigHeaderModify | ConfigHeaderNew | ConfigHeaderDelete | ConfigHeaderUp | ConfigHeaderDown, tips);
    ElasticLayout(IDL_FILEMASKS);
    list->SetItemHeight(std::max(Text().Metrics().height + 4, 16));
    list->SetBackground(Painter().Colors().window);
    list->ResetContent();
    for (int i = 0; i <= AssociationCount(kind); i++)
        list->InsertRow(-1);
    list->SetDrawRow([this](QImage& image, const QRect& r, int row, bool selected, bool focused) {
        AssociationDrawRow(image, r, row, selected, focused);
    });
    // the line's text as its name (native's list box gives MSAA each line's text); the empty line unnamed
    list->SetRowName([this](int row) { return AssociationRowText(row).value_or(std::wstring()); });
    list->SetSelChange([this](int row) {
        // LBN_SELCHANGE: LoadControls, EnableControls
        associationRow_[AssociationKind()] = row;
        AssociationLoadControls();
        AssociationEnableControls();
    });
    EditList commands;
    commands.id = IDL_FILEMASKS;
    commands.count = [this] { return AssociationCount(AssociationKind()); };
    commands.text = [this](int line) { return AssociationRowText(line).value_or(std::wstring()); };
    commands.store = [this](int line, const std::wstring& text) {
        // a new line: an external viewer or an editor, "$(Name)" in $(FullPath), its command still to be given
        const int which = AssociationKind();
        if (which == 2)
        {
            if (line >= static_cast<int>(associations_.editors.size()))
                associations_.editors.emplace_back();
            associations_.editors[static_cast<size_t>(line)].masks = text;
        }
        else
        {
            auto& items = which == 0 ? associations_.viewers : associations_.altViewers;
            if (line >= static_cast<int>(items.size()))
                items.push_back(sally::viewer::ViewerItem(std::wstring(), sally::viewer::AssociationExternal));
            items[static_cast<size_t>(line)].masks = text;
        }
        associationsDirty_[which] = true;
    };
    commands.select = [this](int line) {
        associationRow_[AssociationKind()] = line;
        AssociationLoadControls();
        AssociationEnableControls();
    };
    commands.modify = [](int) { return true; };
    commands.remove = [this] { AssociationDelete(); };
    commands.move = [this](int to) { AssociationMoveTo(to); };
    WireEditList(*list, *header, std::move(commands));
    for (std::uint32_t id : {IDB_BROWSECOMMAND, IDB_BROWSEARGUMENTS, IDB_BROWSEINITDIR})
        if (auto* browse = dynamic_cast<QtDialogPushButton*>(Control(id)))
            browse->SetSallyButton(QtDialogPushButton::SallyRightArrow); // ChangeToArrowButton
    if (auto* type = dynamic_cast<QtDialogListCombo*>(Control(IDC_VIEW_TYPE)))
    {
        type->SetItems({String(catalog_, IDS_VIEWER_EXTERNAL), String(catalog_, IDS_VIEWER_INTERNAL)});
        type->SetSelChange([this](int) {
            // CBN_SELCHANGE: EnableControls, StoreControls
            AssociationEnableControls();
            AssociationStoreControls();
        });
    }
    int& row = associationRow_[kind];
    if (row < 0 || row > AssociationCount(kind))
        row = 0;
    list->SetCurSel(row);
    associationLoading_ = false;
    AssociationLoadControls();
    AssociationEnableControls();
}

std::optional<std::wstring> QtConfigurationDialog::AssociationRowText(int row) const
{
    // an edit list's line: the masks (a highlighting rule's, a viewer's or editor's) or the archive's extension; none
    // for the empty line after the last - what the line draws and what it is named to an assistive technology
    const int kind = AssociationKind();
    if (current_ == PagePackers || current_ == PageUnpackers) // the packers' and unpackers' titles
    {
        if (current_ == PagePackers)
        {
            if (!values_.packers || row < 0 || row >= values_.packers->Count())
                return std::nullopt;
            return values_.packers->items[static_cast<size_t>(row)].title;
        }
        if (!values_.unpackers || row < 0 || row >= values_.unpackers->Count())
            return std::nullopt;
        return values_.unpackers->items[static_cast<size_t>(row)].title;
    }
    const bool archives = current_ == PageArchiveAssociations;
    const bool rules = current_ == PageColors; // the Colors page's highlighting rules: the same edit list box
    const int count = rules      ? static_cast<int>(colors_.rules.size())
                      : archives ? static_cast<int>(values_.archiveAssociations.size())
                                 : AssociationCount(kind);
    if (row < 0 || row >= count)
        return std::nullopt;
    return rules       ? colors_.rules[static_cast<size_t>(row)].masks
           : archives  ? values_.archiveAssociations[static_cast<size_t>(row)].ext
           : kind == 0 ? associations_.viewers[static_cast<size_t>(row)].masks
           : kind == 1 ? associations_.altViewers[static_cast<size_t>(row)].masks
                       : associations_.editors[static_cast<size_t>(row)].masks;
}

void QtConfigurationDialog::AssociationDrawRow(QImage& image, const QRect& r, int row, bool selected, bool focused) const
{
    // CEditListBox::OnDrawItem (DarkMode_GetColors): the fill - the highlight when selected in the focused list, the
    // inactive selection (COLOR_3DFACE; dark: its own) when selected otherwise, else the input background; the
    // empty row a focus rectangle from 4 pixels in to a third of the row; a line's masks in the input text (the
    // highlight text when selected and focused), 4 pixels in, centred, ellipsis at the end; the caret's row the
    // focus rectangle while the list has the focus
    const QtControlColors& c = Painter().Colors();
    const SalRgb highlight = c.dark ? DialogDarkHighlight : c.highlight;
    const SalRgb highlightText = c.dark ? SalRgb{255, 255, 255} : c.highlightText;
    const SalRgb inactive = c.dark ? DialogDarkInactiveSelection : c.face;
    const SalRgb input = c.window, inputText = c.windowText; // the dark palette's input colours in the dark
    const SalRgb back = selected ? (focused ? highlight : inactive) : input;
    QPainter(&image).fillRect(r, QColor(back.R, back.G, back.B));
    const std::optional<std::wstring> text = AssociationRowText(row);
    if (!text)
    {
        const QRect focus(r.left() + 4, r.top() + 2, std::max(0, (r.left() + r.width()) / 3 - (r.left() + 4)), r.height() - 4);
        Painter().FocusRect(image, focus, QPoint(0, 0));
    }
    else
    {
        const std::wstring& masks = *text;
        const SalRgb ink = selected && focused ? highlightText : inputText;
        const QRect textRect(r.left() + 4, r.top(), std::max(0, r.width() - 8), r.height());
        // DT_NOPREFIX: the '&' doubled for the ellipsis' prefix handling
        std::wstring literal;
        for (wchar_t ch : masks)
            literal += ch == L'&' ? std::wstring(L"&&") : std::wstring(1, ch);
        std::wstring shown;
        const std::wstring cut = DrawTextEndEllipsis(literal, textRect.width(), [this](const std::wstring& t) { return Text().PlainWidth(t); });
        for (size_t i = 0; i < cut.size(); i++)
        {
            if (cut[i] == L'&' && i + 1 < cut.size())
                i++;
            shown += cut[i];
        }
        if (textRect.width() > 0 && !shown.empty())
        {
            QImage cell = CopyLogicalRect(image, textRect);
            Text().Draw(cell, 0, (textRect.height() - Text().Metrics().height) / 2, shown, QColor(ink.R, ink.G, ink.B), false);
            QPainter(&image).drawImage(textRect.topLeft(), cell);
        }
    }
    if (selected && focused)
        Painter().FocusRect(image, r, QPoint(0, 0));
}

void QtConfigurationDialog::AssociationLoadControls()
{
    // LoadControls: the line's type in the combo (no line: none), its command, arguments (selected whole) and folder
    // (selected whole)
    associationLoading_ = true;
    const int kind = AssociationKind();
    const int index = AssociationSelected();
    std::wstring command, arguments, initDir;
    int type = -1;
    if (index >= 0)
    {
        if (kind == 2)
        {
            const sally::viewer::EditorAssociationItem& e = associations_.editors[static_cast<size_t>(index)];
            command = e.command;
            arguments = e.arguments;
            initDir = e.initDir;
        }
        else
        {
            const sally::viewer::ViewerAssociationItem& v =
                (kind == 0 ? associations_.viewers : associations_.altViewers)[static_cast<size_t>(index)];
            command = v.command;
            arguments = v.arguments;
            initDir = v.initDir;
            type = v.type == sally::viewer::AssociationExternal ? 0 : v.type == sally::viewer::AssociationInternal ? 1 : -1;
        }
    }
    if (auto* combo = dynamic_cast<QtDialogListCombo*>(Control(IDC_VIEW_TYPE)))
        combo->SetSelected(type);
    auto text = [this](std::uint32_t id, const std::wstring& value, bool selectAll) {
        if (auto* edit = dynamic_cast<QtDialogEdit*>(Control(id)))
        {
            edit->SetText(value);
            if (selectAll)
                edit->SetEditSelection(0, -1);
        }
    };
    text(IDE_COMMAND, command, false);
    text(IDE_ARGUMENTS, arguments, true);
    text(IDE_INITDIR, initDir, true);
    associationLoading_ = false;
    Repaint();
}

void QtConfigurationDialog::AssociationStoreControls()
{
    // StoreControls: the fields into the selected line (Dirty), a viewer's type from the combo
    const int kind = AssociationKind();
    const int index = AssociationSelected();
    if (associationLoading_ || index < 0)
        return;
    associationsDirty_[kind] = true;
    const std::wstring command = Control(IDE_COMMAND) != nullptr ? Control(IDE_COMMAND)->Text() : std::wstring();
    const std::wstring arguments = Control(IDE_ARGUMENTS) != nullptr ? Control(IDE_ARGUMENTS)->Text() : std::wstring();
    const std::wstring initDir = Control(IDE_INITDIR) != nullptr ? Control(IDE_INITDIR)->Text() : std::wstring();
    if (kind == 2)
    {
        sally::viewer::EditorAssociationItem& e = associations_.editors[static_cast<size_t>(index)];
        e.command = command;
        e.arguments = arguments;
        e.initDir = initDir;
        return;
    }
    sally::viewer::ViewerAssociationItem& v = (kind == 0 ? associations_.viewers : associations_.altViewers)[static_cast<size_t>(index)];
    v.command = command;
    v.arguments = arguments;
    v.initDir = initDir;
    if (const auto* combo = dynamic_cast<const QtDialogListCombo*>(Control(IDC_VIEW_TYPE)))
    {
        const int sel = combo->Selected();
        if (sel == 0)
            v.type = sally::viewer::AssociationExternal;
        else if (sel == 1)
            v.type = sally::viewer::AssociationInternal;
    }
}

void QtConfigurationDialog::AssociationEnableControls()
{
    // EnableControls: the combo with a line; the command, the arguments, the folder and their buttons for an external
    // viewer (the Editors page: with a line)
    const int kind = AssociationKind();
    const bool valid = AssociationSelected() >= 0;
    bool external = valid;
    if (kind != 2)
    {
        const auto* combo = dynamic_cast<const QtDialogListCombo*>(Control(IDC_VIEW_TYPE));
        external = valid && combo != nullptr && combo->Selected() == 0;
        if (QtDialogControl* type = Control(IDC_VIEW_TYPE))
            type->SetEnabled(valid);
    }
    for (std::uint32_t id : {IDE_COMMAND, IDE_ARGUMENTS, IDE_INITDIR, IDB_BROWSECOMMAND, IDB_BROWSEARGUMENTS, IDB_BROWSEINITDIR})
        if (QtDialogControl* control = Control(id))
            control->SetEnabled(external);
    AssociationEnableHeader();
    Repaint();
}

void QtConfigurationDialog::AssociationEnableHeader()
{
    // CEditListBox's commands: Delete on a line, Up and Down where it can move, Modify and New always
    const int index = AssociationSelected();
    const int count = AssociationCount(AssociationKind());
    unsigned mask = ConfigHeaderNew | ConfigHeaderModify;
    if (index >= 0)
    {
        mask |= ConfigHeaderDelete;
        if (index > 0)
            mask |= ConfigHeaderUp;
        if (index + 1 < count)
            mask |= ConfigHeaderDown;
    }
    if (auto* header = dynamic_cast<QtDialogToolbarHeader*>(Control(IDS_MASKSHDR)))
        header->EnableButtons(mask);
}

void QtConfigurationDialog::AssociationDelete()
{
    // EDTLBN_DELETEITEM: the line gone, the next row selected
    const int kind = AssociationKind();
    const int index = AssociationSelected();
    auto* list = dynamic_cast<QtDialogListBox*>(Control(IDL_FILEMASKS));
    if (index < 0 || list == nullptr)
        return;
    if (kind == 2)
        associations_.editors.erase(associations_.editors.begin() + index);
    else
    {
        auto& items = kind == 0 ? associations_.viewers : associations_.altViewers;
        items.erase(items.begin() + index);
    }
    associationsDirty_[kind] = true;
    list->DeleteRow(index);
    list->SetCurSel(index);
    associationRow_[kind] = index;
    AssociationLoadControls();
    AssociationEnableControls();
}

void QtConfigurationDialog::AssociationMoveTo(int to)
{
    // EDTLBN_MOVEITEM2: the line taken out and put in at 'to', the selection following it
    const int kind = AssociationKind();
    const int index = AssociationSelected();
    auto* list = dynamic_cast<QtDialogListBox*>(Control(IDL_FILEMASKS));
    if (index < 0 || list == nullptr || to < 0 || to >= AssociationCount(kind) || to == index)
        return;
    const auto shift = [index, to](auto& items) {
        auto moved = std::move(items[static_cast<size_t>(index)]);
        items.erase(items.begin() + index);
        items.insert(items.begin() + to, std::move(moved));
    };
    if (kind == 2)
        shift(associations_.editors);
    else
        shift(kind == 0 ? associations_.viewers : associations_.altViewers);
    associationsDirty_[kind] = true;
    list->SetCurSel(to);
    associationRow_[kind] = to;
    AssociationLoadControls();
    AssociationEnableControls();
}

bool QtConfigurationDialog::AssociationValidate()
{
    // CCfgPageViewers::Validate / CCfgPageEditors::Validate, after a change: the first wrong line selected, its error
    // said, the field focused with the wrong part selected (the masks opened for editing there)
    const int kind = AssociationKind();
    if (!associationsDirty_[kind])
        return true;
    sally::viewer::AssociationProblem problem;
    const bool good = kind == 2 ? sally::viewer::EditorAssociationsValid(associations_.editors, IDS_INCORRECTSYNTAX, problem)
                                : sally::viewer::ViewerAssociationsValid(kind == 0 ? associations_.viewers : associations_.altViewers,
                                                                         IDS_INCORRECTSYNTAX, problem);
    if (good)
        return true;
    if (auto* list = dynamic_cast<QtDialogListBox*>(Control(IDL_FILEMASKS)))
    {
        list->SetCurSel(problem.index);
        associationRow_[kind] = problem.index;
        AssociationLoadControls();
        AssociationEnableControls();
    }
    if (problem.textId != 0)
    {
        std::wstring text = String(catalog_, problem.textId);
        const size_t at = text.find(L"%s");
        if (at != std::wstring::npos)
            text.replace(at, 2, problem.argument);
        QtMessageBox::Start(String(catalog_, IDS_ERRORTITLE), text, QtSystemIcon::Exclamation, Painter(), this);
    }
    const std::uint32_t edit = problem.field == sally::viewer::AssociationField::Masks       ? IDL_FILEMASKS
                               : problem.field == sally::viewer::AssociationField::Command   ? IDE_COMMAND
                               : problem.field == sally::viewer::AssociationField::Arguments ? IDE_ARGUMENTS
                                                                                            : IDE_INITDIR;
    SetFocusToId(edit);
    if (auto* field = dynamic_cast<QtDialogEdit*>(Control(edit)))
        field->SetEditSelection(problem.position1, problem.position2);
    else if (auto* list = dynamic_cast<QtDialogListBox*>(Control(edit))) // EditLB->OnBeginEdit: the masks at the error
        list->EditRow(AssociationRowText(problem.index).value_or(std::wstring()), problem.position1, problem.position2);
    Repaint();
    return false;
}

// ---- Archives Associations in Panels ----------------------------------------------------------

void QtConfigurationDialog::ArchiveAssocToControls()
{
    // CCfgPageArchivesAssoc, WM_INITDIALOG: the edit list box (ELB_ITEMINDEXES) with its header over "File
    // Extensions" (MakeHeader), the hint link (IDS_EXTENDED_MASKS_HINT), the list elastic; Transfer (ttDataToWindow):
    // "List and Unpack:" the external archivers' titles then the plugins that list archives, "Delete and Pack:" the
    // archivers, the plugins that pack and "-- not supported --"; a row per line and the empty one, the first selected
    // (dialogsp.cpp:1063-1112, 1199-1221)
    archiveLoading_ = true;
    auto* list = ReplaceControl<QtDialogListBox>(IDC_P4_LIST);
    auto* header = ReplaceControl<QtDialogToolbarHeader>(IDC_P4_NAME);
    if (list == nullptr || header == nullptr)
        return;
    list->SetNested(true);
    header->SetNested(true);
    std::vector<std::wstring> tips;
    for (std::uint32_t tip : {IDS_EDTLB_MODIFY, IDS_EDTLB_NEW, IDS_EDTLB_DELETE, IDS_EDTLB_SORT, IDS_EDTLB_UP, IDS_EDTLB_DOWN})
        tips.push_back(String(catalog_, tip));
    header->Align(list->Rect(), ConfigHeaderModify | ConfigHeaderNew | ConfigHeaderDelete | ConfigHeaderUp | ConfigHeaderDown, tips);
    ElasticLayout(IDC_P4_LIST);
    list->SetItemHeight(std::max(Text().Metrics().height + 4, 16));
    list->SetBackground(Painter().Colors().window);
    list->ResetContent();
    for (size_t i = 0; i <= values_.archiveAssociations.size(); i++)
        list->InsertRow(-1);
    list->SetDrawRow([this](QImage& image, const QRect& r, int row, bool selected, bool focused) {
        AssociationDrawRow(image, r, row, selected, focused);
    });
    // the line's text as its name (native's list box gives MSAA each line's text); the empty line unnamed
    list->SetRowName([this](int row) { return AssociationRowText(row).value_or(std::wstring()); });
    list->SetSelChange([this](int row) {
        // LBN_SELCHANGE: LoadControls, EnableControls
        archiveRow_ = row;
        ArchiveAssocLoadControls();
        ArchiveAssocEnableControls();
    });
    list->SetOnKey([this, list](int key, Qt::KeyboardModifiers modifiers, const std::wstring& typed) {
        // CEditListBox's WM_KEYDOWN (F2 edits, Insert a new line, Delete) and WM_CHAR (a character starts the edit
        // with it), Alt+Up and Alt+Down move the line
        if (key == Qt::Key_F2)
            ArchiveAssocEdit(std::wstring());
        else if (key == Qt::Key_Insert)
        {
            list->SetCurSel(static_cast<int>(values_.archiveAssociations.size())); // OnNew: the empty row
            archiveRow_ = list->Selected();
            ArchiveAssocLoadControls();
            ArchiveAssocEdit(std::wstring());
        }
        else if (key == Qt::Key_Delete)
            ArchiveAssocDelete();
        else if ((modifiers & Qt::AltModifier) != 0 && (key == Qt::Key_Up || key == Qt::Key_Down))
            ArchiveAssocMove(key == Qt::Key_Up);
        else if (!typed.empty() && typed[0] >= L' ' && (modifiers & (Qt::ControlModifier | Qt::AltModifier)) == 0)
            ArchiveAssocEdit(typed);
        else
            return false;
        Repaint();
        return true;
    });
    list->SetOnEndEdit([this, list](int row, const std::wstring* text) {
        // EDTLBN_GETDISPINFO, edtlbSetData: the empty row's text a new line (its lister the first archiver, packing not
        // supported: SetFormat(index, text, FALSE, 0, 0)), another row's its extensions; then the empty row again
        if (text != nullptr && row >= 0)
        {
            if (row >= static_cast<int>(values_.archiveAssociations.size()))
            {
                values_.archiveAssociations.push_back({*text, false, 0, 0});
                list->InsertRow(-1);
            }
            else
                values_.archiveAssociations[static_cast<size_t>(row)].ext = *text;
            values_.archiveAssociationsDirty = true;
        }
        ArchiveAssocLoadControls();
        ArchiveAssocEnableControls();
    });
    list->SetDoubleClick([this] { ArchiveAssocEdit(std::wstring()); }); // CEditListBox's WM_LBUTTONDBLCLK
    header->SetOnButton([this, list](int button) {
        if (FocusedId() != IDC_P4_LIST)
            SetFocusToId(IDC_P4_LIST);
        if (button == 1) // TLBHDR_MODIFY
            ArchiveAssocEdit(std::wstring());
        else if (button == 2) // TLBHDR_NEW
        {
            list->SetCurSel(static_cast<int>(values_.archiveAssociations.size()));
            archiveRow_ = list->Selected();
            ArchiveAssocLoadControls();
            ArchiveAssocEdit(std::wstring());
        }
        else if (button == 3) // TLBHDR_DELETE
            ArchiveAssocDelete();
        else if (button == 5 || button == 6) // TLBHDR_UP, TLBHDR_DOWN
            ArchiveAssocMove(button == 5);
        Repaint();
    });
    if (auto* link = dynamic_cast<QtDialogLink*>(Control(IDC_FILEMASK_HINT)))
    {
        const std::wstring hint = String(catalog_, IDS_EXTENDED_MASKS_HINT);
        auto show = showHint_;
        link->SetHint([show, hint](const QPoint& at) {
            if (show)
                show(at, hint);
        }, hint);
    }
    const auto view = ArchiverChoices(catalog_, values_.panelViewPlugins);
    auto edit = ArchiverChoices(catalog_, values_.panelEditPlugins);
    edit.push_back(String(catalog_, IDS_PUT_NONE));
    for (auto [id, items] : {std::pair<std::uint32_t, const std::vector<std::wstring>*>{IDC_P4_VIEW, &view}, {IDC_P4_EDIT, &edit}})
        if (auto* combo = dynamic_cast<QtDialogListCombo*>(Control(id)))
        {
            combo->SetItems(*items);
            combo->SetSelChange([this](int) {
                // CBN_SELCHANGE: StoreControls, EnableControls
                ArchiveAssocStoreControls();
                ArchiveAssocEnableControls();
            });
        }
    if (archiveRow_ < 0 || archiveRow_ > static_cast<int>(values_.archiveAssociations.size()))
        archiveRow_ = 0;
    list->SetCurSel(archiveRow_);
    archiveLoading_ = false;
    ArchiveAssocLoadControls();
    ArchiveAssocEnableControls();
}

void QtConfigurationDialog::ArchiveAssocFromControls()
{
    if (auto* list = dynamic_cast<QtDialogListBox*>(Control(IDC_P4_LIST)); list != nullptr && list->Editing())
        list->EndEdit(true);
}

int QtConfigurationDialog::ArchiveAssocSelected() const
{
    const auto* list = dynamic_cast<const QtDialogListBox*>(Control(IDC_P4_LIST));
    const int row = list != nullptr ? list->Selected() : -1;
    return row >= 0 && row < static_cast<int>(values_.archiveAssociations.size()) ? row : -1;
}

void QtConfigurationDialog::ArchiveAssocEdit(const std::wstring& typed)
{
    // OnBeginEdit: the selected line's extensions (the empty row: nothing), all selected; a typed character replaces them
    auto* list = dynamic_cast<QtDialogListBox*>(Control(IDC_P4_LIST));
    if (list == nullptr || list->Selected() < 0)
        return;
    const int index = ArchiveAssocSelected();
    list->EditRow(index >= 0 ? values_.archiveAssociations[static_cast<size_t>(index)].ext : std::wstring());
    if (!typed.empty())
        list->TypeIntoEdit(typed);
}

void QtConfigurationDialog::ArchiveAssocLoadControls()
{
    // LoadControls: "List and Unpack:" the line's archiver (a plugin by its place among the plugins that list, after
    // the archivers), "Delete and Pack:" its packer or "-- not supported --" (the last); the empty row: neither
    archiveLoading_ = true;
    const int index = ArchiveAssocSelected();
    int unpack = -1, pack = -1;
    auto place = [](const std::vector<std::pair<int, std::wstring>>& plugins, int value) {
        // GetPanelViewCount / GetPanelEditCount: the plugin's place, -1 when it is not among them
        const int plugin = sally::archives::ArchiverPlugin(value);
        if (plugin < 0)
            return value;
        for (size_t i = 0; i < plugins.size(); i++)
            if (plugins[i].first == plugin)
                return sally::archives::ExternalArchiverCount + static_cast<int>(i);
        return -1;
    };
    if (index >= 0)
    {
        const sally::archives::ArchiveAssociationLine& line = values_.archiveAssociations[static_cast<size_t>(index)];
        unpack = place(values_.panelViewPlugins, line.unpackerIndex);
        pack = line.usePacker ? place(values_.panelEditPlugins, line.packerIndex)
                              : sally::archives::ExternalArchiverCount + static_cast<int>(values_.panelEditPlugins.size());
    }
    if (auto* combo = dynamic_cast<QtDialogListCombo*>(Control(IDC_P4_VIEW)))
        combo->SetSelected(unpack);
    if (auto* combo = dynamic_cast<QtDialogListCombo*>(Control(IDC_P4_EDIT)))
        combo->SetSelected(pack);
    archiveLoading_ = false;
    Repaint();
}

void QtConfigurationDialog::ArchiveAssocStoreControls()
{
    // StoreControls: the combos' choices into the selected line (a plugin's -index - 1; the packer past the plugins:
    // packing not supported)
    const int index = ArchiveAssocSelected();
    if (archiveLoading_ || index < 0)
        return;
    const auto* view = dynamic_cast<const QtDialogListCombo*>(Control(IDC_P4_VIEW));
    const auto* edit = dynamic_cast<const QtDialogListCombo*>(Control(IDC_P4_EDIT));
    int unpack = view != nullptr ? view->Selected() : -1;
    int pack = edit != nullptr ? edit->Selected() : -1;
    const int archivers = sally::archives::ExternalArchiverCount;
    if (unpack >= archivers)
    {
        const size_t i = static_cast<size_t>(unpack - archivers);
        unpack = i < values_.panelViewPlugins.size() ? sally::archives::PluginArchiverIndex(values_.panelViewPlugins[i].first) : 0;
    }
    bool usePacker = true;
    if (pack >= archivers)
    {
        const size_t i = static_cast<size_t>(pack - archivers);
        if (i < values_.panelEditPlugins.size())
            pack = sally::archives::PluginArchiverIndex(values_.panelEditPlugins[i].first);
        else
            usePacker = false;
    }
    sally::archives::ArchiveAssociationLine& line = values_.archiveAssociations[static_cast<size_t>(index)];
    line.unpackerIndex = unpack;
    line.usePacker = usePacker;
    line.packerIndex = usePacker ? pack : line.packerIndex;
    values_.archiveAssociationsDirty = true;
}

void QtConfigurationDialog::ArchiveAssocEnableControls()
{
    // EnableControls: the combos with a line; the header as CEditListBox's enabler (New always, Modify and Delete on a
    // line, Up and Down where it can move)
    const int index = ArchiveAssocSelected();
    const int count = static_cast<int>(values_.archiveAssociations.size());
    for (std::uint32_t id : {std::uint32_t(IDC_P4_VIEW), std::uint32_t(IDC_P4_EDIT)})
        if (QtDialogControl* control = Control(id))
            control->SetEnabled(index >= 0);
    unsigned mask = ConfigHeaderNew;
    if (index >= 0)
    {
        mask |= ConfigHeaderModify | ConfigHeaderDelete;
        if (index > 0)
            mask |= ConfigHeaderUp;
        if (index + 1 < count)
            mask |= ConfigHeaderDown;
    }
    if (auto* header = dynamic_cast<QtDialogToolbarHeader*>(Control(IDC_P4_NAME)))
        header->EnableButtons(mask);
    Repaint();
}

void QtConfigurationDialog::ArchiveAssocDelete()
{
    // EDTLBN_DELETEITEM: Config->DeleteFormat, the next row selected
    const int index = ArchiveAssocSelected();
    auto* list = dynamic_cast<QtDialogListBox*>(Control(IDC_P4_LIST));
    if (index < 0 || list == nullptr)
        return;
    values_.archiveAssociations.erase(values_.archiveAssociations.begin() + index);
    values_.archiveAssociationsDirty = true;
    list->DeleteRow(index);
    list->SetCurSel(index);
    archiveRow_ = index;
    ArchiveAssocLoadControls();
    ArchiveAssocEnableControls();
}

void QtConfigurationDialog::ArchiveAssocMove(bool up)
{
    // EDTLBN_MOVEITEM2: Config->MoveFormat, the selection following the line
    const int index = ArchiveAssocSelected();
    auto* list = dynamic_cast<QtDialogListBox*>(Control(IDC_P4_LIST));
    const int to = index + (up ? -1 : 1);
    if (index < 0 || list == nullptr || to < 0 || to >= static_cast<int>(values_.archiveAssociations.size()))
        return;
    std::swap(values_.archiveAssociations[static_cast<size_t>(index)], values_.archiveAssociations[static_cast<size_t>(to)]);
    values_.archiveAssociationsDirty = true;
    list->SetCurSel(to);
    archiveRow_ = to;
    ArchiveAssocLoadControls();
    ArchiveAssocEnableControls();
}

// ---- the holder --------------------------------------------------------------------------------

void QtConfigurationDialog::Clicked(std::uint32_t id)
{
    if (current_ == PageRecycle && (id == IDR_RECYCLE1 || id == IDR_RECYCLE2 || id == IDR_RECYCLE3))
        if (QtDialogControl* masks = Control(IDE_RECYCLEMASKS)) // only "files matching the masks" uses them
        {
            masks->SetEnabled(id == IDR_RECYCLE3);
            Repaint();
        }
    (void)id;
    if ((current_ == PagePackers || current_ == PageUnpackers) && !packersLoading_)
    {
        // BN_CLICKED: StoreControls, EnableControls (dialogsp.cpp:303-309, 701-707)
        PackersStoreControls();
        PackersEnableControls();
    }
    if (current_ == PagePanels) // BN_CLICKED: EnableControls
        EnablePanelsControls();
    if (current_ == PageGeneral && id == IDC_LONGPATH_ENABLE)
    {
        ChangeLongPaths();
        return;
    }
    if (current_ == PageGeneral)
        EnableGeneralControls();
    if (current_ == PageHistory && (id == IDC_HISTORY_SAVEHISTORY || id == IDC_HISTORY_ENABLECMDLINE))
        EnableHistoryControls();
    if (current_ == PageMainWindow)
        EnableMainWindowControls();
    if (current_ == PageIconOverlays && id == IDC_ICONOVRLS_ENABLE)
        if (const auto* box = dynamic_cast<const QtDialogCheck*>(Control(id)))
            if (QtDialogControl* list = Control(IDC_ICONOVRLS_LIST))
            {
                list->SetEnabled(box->Checked());
                Repaint();
            }
    if (current_ == PageAppearance && (id == IDC_FULLROWSELECT || id == IDC_FULLROWHIGHLIGHT))
    {
        // BN_CLICKED (dialogs_plugins_manager.cpp:2979-2990): the two exclude each other - the one checked clears
        // the other
        auto* clicked = dynamic_cast<QtDialogCheck*>(Control(id));
        auto* other = dynamic_cast<QtDialogCheck*>(Control(id == IDC_FULLROWSELECT ? IDC_FULLROWHIGHLIGHT : IDC_FULLROWSELECT));
        if (clicked != nullptr && other != nullptr && clicked->Checked())
        {
            other->SetChecked(false);
            Repaint();
        }
    }
    if (current_ == PageViews)
        ViewClicked(id);
    if (current_ == PageUserMenu)
        UserMenuClicked(id);
    if (current_ == PageSecurity)
        SecurityClicked(id);
}

// ---- Security -----------------------------------------------------------------------------------

void QtConfigurationDialog::IconOverlaysToControls()
{
    // CCfgPageIconOvrls: every handler registered in Windows, checked unless its name is in the disabled list
    auto* list = ReplaceControl<QtDialogListView>(IDC_ICONOVRLS_LIST);
    auto* header = ReplaceControl<QtDialogToolbarHeader>(IDC_ICONOVRLS_HEADER);
    if (list == nullptr || header == nullptr)
        return;
    list->SetNested(true);
    header->SetNested(true);
    header->Align(list->Rect(), 0, {});
    ElasticLayout(IDC_ICONOVRLS_LIST);
    list->SetFullRowSelect(true);
    list->SetCheckBoxes(true);
    list->SetEnterToOwner(false);
    list->InsertColumn(String(catalog_, IDS_ICONOVRLS_NAME), false);
    list->InsertColumn(String(catalog_, IDS_ICONOVRLS_DESCR), false);
    const auto& handlers = QtIconOverlayHandlers();
    list->SetDisplayInfo([&handlers](int item, int column) {
        const auto& handler = handlers[static_cast<size_t>(item)];
        return column == 0 ? handler.name : handler.description;
    }, nullptr);
    list->SetItemCount(static_cast<int>(handlers.size()));
    for (size_t i = 0; i < handlers.size(); i++)
        list->SetItemChecked(static_cast<int>(i), !configuration::IsOverlayDisabled(appearance_.disabledOverlays, handlers[i].name));
    const int client = list->RowsWidth();
    list->SetColumnWidth(0, client / 2);
    list->SetColumnWidth(1, client - client / 2);
    if (!handlers.empty())
        list->SetItemState(0, true, true);
    auto* box = dynamic_cast<QtDialogCheck*>(Control(IDC_ICONOVRLS_ENABLE));
    if (box != nullptr)
        box->SetChecked(appearance_.customOverlays);
    list->SetEnabled(appearance_.customOverlays);
}

void QtConfigurationDialog::IconOverlaysFromControls()
{
    if (const auto* box = dynamic_cast<const QtDialogCheck*>(Control(IDC_ICONOVRLS_ENABLE)))
        appearance_.customOverlays = box->Checked();
    if (const auto* list = dynamic_cast<const QtDialogListView*>(Control(IDC_ICONOVRLS_LIST)))
    {
        std::vector<configuration::OverlayChoice> choices;
        const auto& handlers = QtIconOverlayHandlers();
        for (size_t i = 0; i < handlers.size(); i++)
            choices.push_back({handlers[i].name, !list->ItemChecked(static_cast<int>(i))});
        appearance_.disabledOverlays = configuration::MergeDisabledOverlayNames(appearance_.disabledOverlays, choices);
    }
}

void QtConfigurationDialog::SecurityToControls()
{
    // WM_INITDIALOG: the information text; the box from the password manager (not Transfer: it acts at once)
    if (QtDialogControl* info = Control(IDC_STATIC_2))
        info->SetText(String(catalog_, QtPasswordManager().Damaged() ? IDS_MASTERPASSWORD_STORE_DAMAGED : IDS_CFGSEC_MASTERPWD_INFO));
    if (auto* box = dynamic_cast<QtDialogCheck*>(Control(IDC_SEC_ENABLE_MASTERPWD)))
    {
        box->SetChecked(QtPasswordManager().IsUsingMasterPassword());
        box->SetEnabled(!QtPasswordManager().Damaged());
    }
    SecurityEnableControls();
}

void QtConfigurationDialog::SecurityEnableControls()
{
    const auto* box = dynamic_cast<const QtDialogCheck*>(Control(IDC_SEC_ENABLE_MASTERPWD));
    if (QtDialogControl* change = Control(IDC_SEC_CHANGE_MASTERPWD))
        change->SetEnabled(box != nullptr && box->Checked() && !QtPasswordManager().Damaged());
}

void QtConfigurationDialog::SecurityNotify()
{
    // NotifyAboutMasterPasswordChange: ShowInfo for both, set and removed, titled "Master Password Changed"
    const bool set = QtPasswordManager().IsUsingMasterPassword();
    QtMessageBox::Start(String(catalog_, IDS_MASTERPASSWORD_CHANGED_TITLE),
                        String(catalog_, set ? IDS_MASTERPASSWORD_SET : IDS_MASTERPASSWORD_REMOVED),
                        QtSystemIcon::Asterisk, Painter(), this);
}

void QtConfigurationDialog::SecurityClicked(std::uint32_t id)
{
    using Kind = QtMasterPasswordDialog::Kind;
    if (id != IDC_SEC_ENABLE_MASTERPWD && id != IDC_SEC_CHANGE_MASTERPWD)
        return;
    auto* box = dynamic_cast<QtDialogCheck*>(Control(IDC_SEC_ENABLE_MASTERPWD));
    if (box == nullptr)
        return;
    SecurityEnableControls();
    // the box checked: Change (Cancel unchecks it again); unchecked: Remove (OK removes it, Cancel checks it again);
    // the button: Change (when it ended with no master password, the box unchecked and the focus moved to it)
    const bool checking = id == IDC_SEC_ENABLE_MASTERPWD && box->Checked();
    const Kind kind = id == IDC_SEC_CHANGE_MASTERPWD || checking ? Kind::Change : Kind::Remove;
    if (QtMasterPasswordDialog::Template(catalog_, kind) == nullptr)
        return;
    auto* dialog = new QtMasterPasswordDialog(catalog_, kind, QtPasswordManager(), Painter(), this);
    dialog->change = changeMasterPassword;
    QPointer<QtConfigurationDialog> self(this);
    dialog->Open([self, dialog, id, kind](int result) {
        dialog->deleteLater();
        if (self == nullptr)
            return;
        auto* check = dynamic_cast<QtDialogCheck*>(self->Control(IDC_SEC_ENABLE_MASTERPWD));
        const bool ok = result == static_cast<int>(DialogIdOk);
        if (ok && kind == Kind::Remove)
        {
            // SetMasterPassword(NULL)
            const RegistryResult removed = self->changeMasterPassword              ? self->changeMasterPassword(std::string())
                                           : QtPasswordManager().SetMaster({}, {}) ? RegistryResult::Ok()
                                                                                   : RegistryResult::Error(ERROR_INVALID_STATE);
            if (!self)
                return;
            if (!removed.success)
            {
                if (check != nullptr)
                    check->SetChecked(true);
                QtMessageBox::Start(String(self->catalog_, IDS_ERROR), QtPlatformErrorText(removed.errorCode), QtSystemIcon::Exclamation,
                                    self->Painter(), self);
                self->SecurityEnableControls();
                self->Repaint();
                return;
            }
        }
        if (ok)
        {
            if (id == IDC_SEC_CHANGE_MASTERPWD && !QtPasswordManager().IsUsingMasterPassword() && check != nullptr)
            {
                check->SetChecked(false);
                self->SetFocusToId(IDC_SEC_ENABLE_MASTERPWD);
            }
            self->SecurityNotify();
        }
        else if (id == IDC_SEC_ENABLE_MASTERPWD && check != nullptr)
            check->SetChecked(kind == Kind::Remove); // Cancel: the box back as it was
        self->SecurityEnableControls();
        self->Repaint();
    });
}

bool QtConfigurationDialog::ForwardedKey(std::uint32_t id, int key, Qt::KeyboardModifiers modifiers)
{
    if(key==Qt::Key_F && modifiers==Qt::ControlModifier){StartSettingsSearch();return true;}
    if(searchOpen_ && key==Qt::Key_Escape)
    {
        Command(Control(IdSearchEdit)->Text().empty()?IdSearchClose:IdSearchClear);
        return true;
    }
    if(searchOpen_ && (id==IdSearchEdit || id==IdSearchList) && (key==Qt::Key_Return || key==Qt::Key_Enter) && Control(IdSearchList)->Visible())
    {
        GoToResult(std::max(0,searchList_->Selected()),true);
        return true;
    }
    // the holder's message loop: Ctrl+Tab and Ctrl+Shift+Tab step through the pages (OnCtrlTab), the
    // focus kept on the tree or put on the page's first tab stop
    const bool ctrl = (modifiers & Qt::ControlModifier) != 0;
    if (!ctrl || (key != Qt::Key_Tab && key != Qt::Key_Backtab))
        return false;
    const bool shift = key == Qt::Key_Backtab || (modifiers & Qt::ShiftModifier) != 0;
    const bool onTree = FocusedId() == IdTree;
    SelectPage(TreePropCtrlTab(current_, PageCount(), shift));
    if (!onTree)
    {
        // GetNextDlgTabItem(the page, NULL): its first tab stop, else the tree
        for (size_t i = shown_.first; i < shown_.first + shown_.count; i++)
        {
            const QtDialogControl* control = ControlAtIndex(i);
            if (control->Visible() && control->Enabled() && (control->Style() & DialogStyleTabStop) != 0)
            {
                SetFocusTo(static_cast<int>(i));
                return true;
            }
        }
        SetFocusToId(IdTree);
    }
    return true;
}

void QtConfigurationDialog::Command(std::uint32_t id)
{
    if (current_ == PageGeneral && id == IDC_PROFILE_MANAGE && values_.profiles)
    {
        QPointer<QtConfigurationDialog> self(this);
        OpenQtProfileManager(catalog_, *values_.profiles, profileDraft_.value_or(L""), *this, [self] {
            if (self && self->current_ == PageGeneral) self->LoadProfileChoices();
        });
        return;
    }
    if (current_ == PageAppearance && (id == IDB_CONFIGURATIONFONT || id == IDB_PANELFONT))
    {
        ConfigurationFontMenu(id == IDB_PANELFONT);
        return;
    }
    if (current_ == PageAppearance && id == IDC_INFOLINEBROWSE)
    {
        ExecuteMenu(id);
        return;
    }
    if (current_ == PageAppearance && id == IDC_IDENTITY_PREVIEW)
    {
        if (previewIdentity)
            previewIdentity(IdentityFromControls(), this);
        return;
    }
    if(id==IdSearchOpen){StartSettingsSearch();return;}
    if(id==IdSearchClose || id==IdSearchClear)
    {
        searchOpen_=id==IdSearchClear;
        Control(IdSearchEdit)->SetText({});
        UpdateSettingsSearch();
        SetFocusToId(searchOpen_?IdSearchEdit:IdTree);
        return;
    }
    if(current_==PageTabs && id==IDB_FIXED_DESTINATION)
    {
        if(browseFolder_)
        {
            QPointer<QtConfigurationDialog> self(this);
            browseFolder_(Control(IDE_FIXED_DESTINATION)->Text(),IDS_DESTINATION_FIXED,IDS_DESTINATION_NOTE_FIXED,[self](const std::wstring& folder){
                if(self && self->current_==PageTabs && !folder.empty()) self->Control(IDE_FIXED_DESTINATION)->SetText(folder);
            });
        }
        return;
    }
    if (current_ == PageKeyboard && id == IDC_SHELL_REFRESH)
    {
        ShellProfilesToControls(true); // the catalog only; never the page's choices
        return;
    }
    if(current_ == PageKeyboard && id == IDC_ACTION_KEYBOARD && editShortcuts)
    {
        editShortcuts();
        return;
    }
    if (current_ == PageSecurity && id == IDC_SEC_CHANGE_MASTERPWD)
    {
        SecurityClicked(id); // a push button's BN_CLICKED
        return;
    }
    if (id == IdOk || id == DialogIdOk || id == IdApply)
    {
        // _TPD_IDC_OK: the shown page checked (ValidateData), every visited page's values taken
        if (!ValidatePage())
            return;
        if(current_==PageTabs) TabsFromControls();
        if(pages_[PageTabs].visited && values_.tabs.destinationPolicy==static_cast<int>(tabs::DestinationPolicy::FixedFolder) &&
           !tabs::IsAbsoluteDestinationFolder(values_.tabs.fixedFolder))
        {
            if(current_!=PageTabs) SelectPage(PageTabs);
            SetFocusToId(IDE_FIXED_DESTINATION);
            QtMessageBox::Start(String(catalog_,IDS_ERRORTITLE),String(catalog_,IDS_DESTINATION_INVALID),QtSystemIcon::Exclamation,Painter(),this);
            return;
        }
        if (current_ == PagePanels)
            PanelsFromControls();
        if (current_ == PageGeneral)
            GeneralFromControls();
        if (current_ == PageHistory)
            HistoryFromControls();
        if (current_ == PageRecycle)
            RecycleFromControls();
        if (current_ == PageMainWindow)
            MainWindowFromControls();
        if (current_ == PageAppearance)
            AppearanceFromControls();
        if (current_ == PageIconOverlays)
            IconOverlaysFromControls();
        if (current_ == PageColors)
            ColorsFromControls();
        if (current_ == PageHotPaths)
            HotPathsFromControls();
        if (current_ == PageViews)
            ViewsFromControls();
        if (current_ == PageChangeDrive)
            ChangeDriveFromControls();
        if (current_ == PageDrives)
            DrivesFromControls();
        if (current_ == PageUserMenu)
            UserMenuFromControls();
        if (current_ == PageViewer)
            ViewerFromControls();
        if (current_ == PageViewers || current_ == PageAltViewers || current_ == PageEditors)
            AssociationsFromControls();
        if (current_ == PageArchivers)
            ArchiversFromControls();
        if (current_ == PageArchiveAssociations)
            ArchiveAssocFromControls();
        if (current_ == PagePackers || current_ == PageUnpackers)
            PackersFromControls();
        // CCfgPageViewer::Transfer (ttDataFromWindow): the kept placement forgotten when "Save on close" is changed
        if (viewer_.savePosition != values_.viewer.savePosition)
            viewer_.placement.reset();
        values_.viewer = viewer_;
        values_.associations = associations_;
        // CCfgPageKeyboard::Transfer (ttDataFromWindow)
        values_.shellDefault = shellDraft_[0];
        std::copy(shellDraft_.begin() + 1, shellDraft_.end(), values_.shellShortcuts.begin());
        values_.changeDrive = changeDrive_;
        // CCfgPageDrives::Transfer: the rescue path changed only when its field was edited
        if (drivesRescueChanged_)
            ConfigDrivesSetRescue(drives_, drivesRescueText_, values_.documents, NativePathFlavor() == PathFlavor::Windows);
        values_.drives = drives_;
        // CCfgPageRegional::Transfer: another language (without regard to case) is said to need a restart and becomes
        // the configured one; the dialog ends once the message is closed
        const bool changedLanguage=!SalSameLanguage(values_.language, language_) && !language_.empty();
        if(changedLanguage) values_.language=language_;
        values_.userMenu = userMenu_;
        values_.userMenuChanged = userMenuChanged_;
        values_.views = views_; // Transfer: MainWindow->ViewTemplates.Load(*Config)
        values_.viewOrder = viewOrder_;
        values_.viewsDirty = viewsDirty_;
        values_.hotPaths = hotPaths_;
        values_.confirmations = confirmations_;
        values_.mainWindow = mainWindow_;
        values_.appearance = appearance_;
        values_.colors = colors_;
        values_.general = general_;
        values_.history = history_;
        values_.recycle = recycle_;
        values_.panels = panels_;
        if(changedLanguage)
            QtMessageBox::Start(String(catalog_, IDS_INFOTITLE), String(catalog_, IDS_LANGUAGE_CHANGE), QtSystemIcon::Asterisk,
                                Painter(), this, [this,save=id!=IdApply](int) { FinishDraft(save); });
        else FinishDraft(id!=IdApply);
        return;
    }
    if (id == IdHelp)
    {
        // the current page's topic (CTreePropHolderDlg's _TPD_IDC_HELP: the child dialog's HelpID, its template)
        QtDialogHost::Command(id);
        return;
    }
    if (current_ == PageViewer && id == IDB_VIEWERFONT)
    {
        ViewerFontMenu();
        return;
    }
    if (current_ == PageViewer && (id == IDC_IV_NORMAL_TEXT || id == IDC_IV_SELECTED_TEXT))
    {
        ViewerColorMenu(id == IDC_IV_NORMAL_TEXT);
        return;
    }
    if (current_ == PageColors)
    {
        ColorsStoreRuleAttributes(); // the boxes kept before a command changes the rules (Up, Down, Delete, ...)
        for (int i = 0; i < 5; i++)
        {
            if (id == ColorItemButtons[i])
            {
                ColorsButtonMenu(i);
                return;
            }
            if (id == RuleButtonIds[i])
            {
                ColorsRuleButtonMenu(i);
                return;
            }
        }
        for (const auto& [box, bit] : RuleAttributeBoxes)
            if (id == box)
                ColorsStoreRuleAttributes(); // BN_CLICKED: StoreMasks (the box has changed its own state)
    }
    if ((current_ == PageUserMenu || (current_ >= PageViewers && current_ <= PageEditors)) &&
        (id == IDB_BROWSECOMMAND || id == IDB_BROWSEARGUMENTS || id == IDB_BROWSEINITDIR))
    {
        ExecuteMenu(id);
        return;
    }
    if (id == IDB_UM_CHANGEICON && current_ == PageUserMenu)
    {
        UserMenuChangeIcon();
        return;
    }
    if (id == IDB_LANGUAGE && current_ == PageRegional)
    {
        RegionalLanguage();
        return;
    }
    if (id == IDB_CONVERSION && current_ == PageRegional)
    {
        RegionalConversionTables();
        return;
    }
    if (id == IDB_BROWSECOMMAND && current_ == PageDrives)
    {
        DrivesBrowse();
        return;
    }
    if (id == IDC_HOTPATH_BROWSE && current_ == PageHotPaths)
    {
        PathBrowseMenu(id, IDC_HOTPATH_PATH);
        return;
    }
    if (current_ == PageArchiveLocations && (id == IDC_P3_VIEW_BROWSE || id == IDC_P3_EDIT_BROWSE))
    {
        PathBrowseMenu(id, id == IDC_P3_VIEW_BROWSE ? IDC_P3_VIEW : IDC_P3_EDIT);
        return;
    }
    if (current_ == PagePackers || current_ == PageUnpackers)
    {
        // the arrows beside the commands: TrackExecuteMenu(CmdCustomPackers) (dialogsp.cpp:320-338, 718-723)
        if (id == IDC_P1_CPCMD_BROWSE || id == IDC_P1_MVCMD_BROWSE || id == IDC_P2_EXCMD_BROWSE)
        {
            PackersCommandMenu(id, id == IDC_P1_CPCMD_BROWSE ? IDC_P1_CPCMD : id == IDC_P1_MVCMD_BROWSE ? IDC_P1_MVCMD : IDC_P2_EXCMD);
            return;
        }
        // the arrows beside the arguments: TrackExecuteMenu(ArgsCustomPackers) (dialogsp.cpp:327-345, 725-730)
        if (id == IDC_P1_CPARG_BROWSE || id == IDC_P1_MVARG_BROWSE || id == IDC_P2_EXARG_BROWSE)
        {
            PackersArgumentsMenu(id, id == IDC_P1_CPARG_BROWSE ? IDC_P1_CPARG : id == IDC_P1_MVARG_BROWSE ? IDC_P1_MVARG : IDC_P2_EXARG);
            return;
        }
    }
    if (id == IDC_HISTORY_CLEARHISTORY && current_ == PageHistory)
    {
        // "Do you really want to clear all history...?" Yes: every history cleared, then said so
        QtMessageBox::Start(String(catalog_, IDS_QUESTION), String(catalog_, IDS_CLEARHISTORY_CNFRM), QtSystemIcon::Question,
                            Painter(), this,
                            [this](int answer) {
                                if (answer != 6) // IDYES
                                    return;
                                auto cleared = [this, alive = QPointer<QtConfigurationDialog>(this)] {
                                    if (alive.isNull()) // closed while the main window's message was up
                                        return;
                                    QtMessageBox::Start(String(catalog_, IDS_INFOTITLE), String(catalog_, IDS_HISTORY_WAS_CLEARED),
                                                        QtSystemIcon::Asterisk, Painter(), this);
                                };
                                if (clearHistory_)
                                    clearHistory_(cleared);
                                else
                                    cleared();
                            },
                            QtMessageBoxButtons::YesNo);
        return;
    }
    if (id == DialogIdCancel)
    {
        End(static_cast<int>(DialogIdCancel));
        return;
    }
    QtDialogHost::Command(id);
}
}
