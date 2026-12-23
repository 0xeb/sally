// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"

#include "filesbox.h"
#include "cfgdlg.h"
#include "plugins.h"
#include "fileswnd.h"
#include "editwnd.h"
#include "mainwnd.h"
#include "stswnd.h"
#include "shellib.h"
#include "snooper.h"
#include "common/ui/AccessibleWin32.h"

#include <vector>
#include "darkmode.h"

static void FillRectWithColor(HDC hDC, const RECT* rect, COLORREF color)
{
    HGDIOBJ oldBrush = SelectObject(hDC, GetStockObject(DC_BRUSH));
    SetDCBrushColor(hDC, color);
    FillRect(hDC, rect, (HBRUSH)GetStockObject(DC_BRUSH));
    SelectObject(hDC, oldBrush);
}

//****************************************************************************
//
// CBottomBar
//

CBottomBar::CBottomBar()
    : CWindow(ooStatic)
{
    HScrollBar = NULL;
    VertScrollSpace = FALSE;
    RelayWindow = NULL;
}

CBottomBar::~CBottomBar()
{
    if (HWindow != NULL)
        DetachWindow();
}

void CBottomBar::LayoutChilds()
{
    if (HScrollBar != NULL)
    {
        RECT cR;
        GetClientRect(HWindow, &cR);

        if (VertScrollSpace)
            cR.right -= GetSystemMetrics(SM_CXVSCROLL);
        SetWindowPos(HScrollBar, NULL, 0, 0, cR.right, cR.bottom, SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

LRESULT
CBottomBar::WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
        /*
    case WM_ERASEBKGND:
    {
      if (VertScrollSpace)
      {
        RECT r;
        GetClientRect(HWindow, &r);
        r.left = r.right - GetSystemMetrics(SM_CXVSCROLL);
        FillRect((HDC)wParam, &r, DialogBrush);
      }
      return TRUE;
    }
*/
    case WM_ERASEBKGND:
    {
        return TRUE;
    }

    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hDC = HANDLES(BeginPaint(HWindow, &ps));
        RECT r;
        GetClientRect(HWindow, &r);
        r.left = r.right - GetSystemMetrics(SM_CXVSCROLL);
        DarkModeMainFramePalette palette;
        if (DarkMode_GetMainFramePalette(&palette))
            FillRectWithColor(hDC, &r, palette.Fill);
        else
            FillRect(hDC, &r, HDialogBrush);
        HANDLES(EndPaint(HWindow, &ps));
        return 0;
    }

    case WM_SIZE:
    {
        LayoutChilds();
        return 0;
    }

    case WM_USER_MOUSEWHEEL:
    case WM_USER_MOUSEHWHEEL:
    {
        // allow the wheel to work over the horizontal scrollbar too
        return SendMessage(GetParent(HWindow), uMsg, wParam, lParam);
    }

    case WM_HSCROLL:
    {
        if (RelayWindow != NULL)
            return RelayWindow->WindowProc(uMsg, wParam, lParam);
        break;
    }
    }
    return CWindow::WindowProc(uMsg, wParam, lParam);
}

//****************************************************************************
//
// CHeaderLine
//

BOOL ResolveHeaderColumnSort(DWORD id, BOOL extensionInName, BOOL supportSorting, CSortType& result)
{
    if (!supportSorting)
        return FALSE;
    switch (id)
    {
    case COLUMN_ID_NAME:
        result = extensionInName ? stExtension : stName;
        return TRUE;
    case COLUMN_ID_EXTENSION:
        result = stExtension;
        return TRUE;
    case COLUMN_ID_SIZE:
        result = stSize;
        return TRUE;
    case COLUMN_ID_DATE:
    case COLUMN_ID_TIME:
        result = stTime;
        return TRUE;
    case COLUMN_ID_ATTRIBUTES:
        result = stAttr;
        return TRUE;
    default:
        return FALSE;
    }
}

CHeaderLine::CHeaderLine()
    : CWindow(ooStatic)
{
    Parent = NULL;
    Columns = NULL;
    // CFilesBox::LayoutChilds sets them, but skips a list with an empty client area (a panel
    // zoomed away); HitTest, PaintAllItems and the accessible rectangles read them regardless
    // (the Debug heap's 0xCDCDCDCD showed as the height)
    Width = 0;
    Height = 0;
    HotIndex = -1; // no column is highlighted
    HotExt = FALSE;
    DownIndex = -1; // no column is pressed
    DownVisible = FALSE;
    DragIndex = -1; // no column is changing width
    MouseIsTracked = FALSE;
    OldDragColWidth = -1;
}

CHeaderLine::~CHeaderLine()
{
    if (HWindow != NULL)
        DetachWindow();
}

void CHeaderLine::PaintAllItems(HDC hDC, HRGN hUpdateRgn)
{
    if (hUpdateRgn != NULL)
        SelectClipRgn(hDC, hUpdateRgn);

    int left = Parent->XOffset;
    int right = Parent->XOffset;

    // This optimization was causing problems during an FTP client connection:
    // while the welcome window was displayed, the repaint was clipped by it,
    // and because the window had CS_SAVEBITS, closing it produced
    // nonsensical columns.
    /*
  RECT clipRect;
  int clipRectType = GetClipBox(hDC, &clipRect);
  if (clipRectType == SIMPLEREGION || clipRectType == COMPLEXREGION)
  {
    left += clipRect.left;
    right += clipRect.right;
  }
  else
  */
    right += Width;
    //  TRACE_I("PaintAllItems left:"<<left<<" right"<<right);

    int x = 0;
    int width = 0;
    int columnsCount = Columns->Count;
    int i;
    for (i = 0; i <= columnsCount; i++)
    {
        if (i < columnsCount)
            width = Columns->At(i).Width;
        else
            width = 60000; // the right side is definitely off-screen, so painting will occur
        if (!((x < left && x + width <= left) || (x >= right && x + width > right)))
            PaintItem(hDC, i, x);
        x += width; // the last addition doesn't matter - we exit the loop anyway
    }

    if (hUpdateRgn != NULL)
        SelectClipRgn(hDC, NULL); // remove the clip region if we set it
    ValidateRect(HWindow, NULL);
}

#define SORT_SRC_SIZE HeaderSortBitmapWidth // size of one arrow in the HHeaderSort bitmap (two arrows side by side: up, down)

// size of the sort arrow on screen: 8 px at 100% DPI, scaled with the system DPI
static int GetSortBitmapSize()
{
    return HeaderSortPixels(GetSystemDPI());
}

#define SORT_BITMAP_W GetSortBitmapSize() // width of the arrow for sorting
#define SORT_BITMAP_H GetSortBitmapSize() // height of the arrow for sorting

// draws the sort arrow (HHeaderSort is selected into hArrowDC) scaled to the current DPI;
// COLORONCOLOR keeps the 3-color pixel art crisp (no blended colors)
static void DrawSortArrow(HDC hDC, HDC hArrowDC, int x, int y, BOOL reverse)
{
    int size = GetSortBitmapSize();
    int oldMode = SetStretchBltMode(hDC, COLORONCOLOR);
    StretchBlt(hDC, x, y, size, size,
               hArrowDC, reverse ? SORT_SRC_SIZE : 0, 0, SORT_SRC_SIZE, SORT_SRC_SIZE, SRCCOPY);
    SetStretchBltMode(hDC, oldMode);
}

void CHeaderLine::PaintItem(HDC hDC, int index, int x)
{
    if (index > Columns->Count)
    {
        TRACE_E("CHeaderLine::PaintItem() index=" << index << " out of range! count=" << Columns->Count);
        return;
    }

    if (x == -1)
    {
        x = 0;
        int i;
        for (i = 0; i < index; i++)
            x += Columns->At(i).Width;
    }
    x -= Parent->XOffset;

    BOOL first = index == 0;
    BOOL last = index == Columns->Count;

    //  if (!last)
    //    TRACE_I("PaintItem index:"<<index<<"   x:"<<x<<"   width:"<<Columns->At(index).Width);

    RECT r;
    r.top = 0;
    r.left = 0;
    r.bottom = Height;
    if (!last)
        r.right = Columns->At(index).Width;
    else
        r.right = Width;

    DarkModeMainFramePalette palette;
    BOOL useDarkChrome = DarkMode_GetMainFramePalette(&palette);
    COLORREF headerTextColor = useDarkChrome ? RGB(232, 232, 232) : GetSysColor(COLOR_BTNTEXT);

    // clear the background
    RECT r2;
    r2 = r;
    r2.top++;
    r2.bottom--;
    if (useDarkChrome)
        FillRectWithColor(ItemBitmap.HMemDC, &r2, palette.Fill);
    else
        FillRect(ItemBitmap.HMemDC, &r2, HDialogBrush);

    if (!last)
    {
        CColumn* column = &Columns->At(index);
        BOOL hot1 = HotIndex == index && (index > 0 || !HotExt);
        BOOL hot2 = HotIndex == index && index == 0 && HotExt;

        // column name
        HFONT hOldFont = (HFONT)SelectObject(ItemBitmap.HMemDC, hot1 && Configuration.SingleClick ? FontUL : Font);
        int oldMode = SetBkMode(ItemBitmap.HMemDC, TRANSPARENT);
        COLORREF oldColor = SetTextColor(ItemBitmap.HMemDC, hot1 ? GetCOLORREF(CurrentColors[HOT_PANEL]) : headerTextColor);
        int nameLen = SalStrLen(column->Name);
        // label, arrow and "Ext" placed as common/ui/HeaderLineLayout.h places them (shared with the Qt frontend)
        TextOutW(ItemBitmap.HMemDC, r.left + HeaderLabelInset, HeaderLabelY(r.bottom, FontCharHeight), column->Name, nameLen);

        SIZE sz;
        sz.cx = 0;
        HDC hMemDC = NULL;
        BOOL sort = FALSE;
        CFilesWindow* panel = Parent->Parent;
        if (column->ID == COLUMN_ID_NAME && panel->SortType == stName)
            sort = TRUE;
        else if (column->ID == COLUMN_ID_SIZE && panel->SortType == stSize)
            sort = TRUE;
        else if ((column->ID == COLUMN_ID_DATE || column->ID == COLUMN_ID_TIME) && panel->SortType == stTime)
            sort = TRUE;
        else if (column->ID == COLUMN_ID_EXTENSION && panel->SortType == stExtension)
            sort = TRUE;
        else if (column->ID == COLUMN_ID_ATTRIBUTES && panel->SortType == stAttr)
            sort = TRUE;

        // arrow indicating sort direction
        GetTextExtentPoint32W(ItemBitmap.HMemDC, column->Name, nameLen, &sz);
        hMemDC = HANDLES(CreateCompatibleDC(hDC));
        SelectObject(hMemDC, HHeaderSort);
        if (sort)
            DrawSortArrow(ItemBitmap.HMemDC, hMemDC,
                          r.left + HeaderSortArrowX(sz.cx, SORT_BITMAP_W),
                          HeaderSortArrowY(r.bottom, SORT_BITMAP_H),
                          panel->ReverseSort);

        // "Ext" inside the "Name" column
        if (index == 0 && !Parent->Parent->IsExtensionInSeparateColumn() &&
            (Parent->Parent->ValidFileData & VALID_DATA_EXTENSION)) // note: I uncommented the extension test so that "Ext" can be hidden from the "Name" column (this condition already applies when "Ext" is highlighted)
        {
            if (sz.cx == 0) // measure now if we have no size yet
                GetTextExtentPoint32W(ItemBitmap.HMemDC, column->Name, nameLen, &sz);
            int textLeft = r.left + HeaderExtLabelX(sz.cx, SORT_BITMAP_W);
            SelectObject(ItemBitmap.HMemDC, hot2 && Configuration.SingleClick ? FontUL : Font);
            SetTextColor(ItemBitmap.HMemDC, hot2 ? GetCOLORREF(CurrentColors[HOT_PANEL]) : headerTextColor);
            wchar_t* colExtStr = column->Name + nameLen + 1; // the text "Ext" is stored after the name (in the same buffer)
            int colExtStrLen = (int)wcslen(colExtStr);
            TextOutW(ItemBitmap.HMemDC, textLeft, HeaderLabelY(r.bottom, FontCharHeight),
                    colExtStr, colExtStrLen);
            if (panel->SortType == stExtension)
            {
                // arrow indicating sort direction
                GetTextExtentPoint32W(ItemBitmap.HMemDC, colExtStr, colExtStrLen, &sz);

                DrawSortArrow(ItemBitmap.HMemDC, hMemDC,
                              textLeft + sz.cx + SORT_BITMAP_W,
                              HeaderSortArrowY(r.bottom, SORT_BITMAP_H),
                              panel->ReverseSort);
            }
        }
        if (hMemDC != NULL)
            HANDLES(DeleteDC(hMemDC));

        SetTextColor(ItemBitmap.HMemDC, oldColor);
        SetBkMode(ItemBitmap.HMemDC, oldMode);
        SelectObject(ItemBitmap.HMemDC, hOldFont);
    }

    // draw the border lines
    if (useDarkChrome)
    {
        HGDIOBJ oldPen = SelectObject(ItemBitmap.HMemDC, GetStockObject(DC_PEN));
        SetDCPenColor(ItemBitmap.HMemDC, palette.LineDark);
        MoveToEx(ItemBitmap.HMemDC, r.left, r.top, NULL);
        LineTo(ItemBitmap.HMemDC, r.right, r.top);
        if (first)
        {
            MoveToEx(ItemBitmap.HMemDC, r.left, r.top, NULL);
            LineTo(ItemBitmap.HMemDC, r.left, r.bottom);
        }
        else
        {
            MoveToEx(ItemBitmap.HMemDC, r.left, r.top + 2, NULL);
            LineTo(ItemBitmap.HMemDC, r.left, r.bottom - 2);
        }

        MoveToEx(ItemBitmap.HMemDC, r.left, r.bottom - 1, NULL);
        LineTo(ItemBitmap.HMemDC, r.right, r.bottom - 1);
        if (!last)
        {
            MoveToEx(ItemBitmap.HMemDC, r.right - 1, r.top + 2, NULL);
            LineTo(ItemBitmap.HMemDC, r.right - 1, r.bottom - 2);
        }
        SelectObject(ItemBitmap.HMemDC, oldPen);
    }
    else
    {
        HPEN hOldPen = (HPEN)SelectObject(ItemBitmap.HMemDC, BtnHilightPen);
        MoveToEx(ItemBitmap.HMemDC, r.left, r.top, NULL);
        LineTo(ItemBitmap.HMemDC, r.right, r.top);
        if (first)
        {
            MoveToEx(ItemBitmap.HMemDC, r.left, r.top, NULL);
            LineTo(ItemBitmap.HMemDC, r.left, r.bottom);
        }
        else
        {
            MoveToEx(ItemBitmap.HMemDC, r.left, r.top + 2, NULL);
            LineTo(ItemBitmap.HMemDC, r.left, r.bottom - 2);
        }

        SelectObject(ItemBitmap.HMemDC, BtnShadowPen);
        MoveToEx(ItemBitmap.HMemDC, r.left, r.bottom - 1, NULL);
        LineTo(ItemBitmap.HMemDC, r.right, r.bottom - 1);
        if (!last)
        {
            MoveToEx(ItemBitmap.HMemDC, r.right - 1, r.top + 2, NULL);
            LineTo(ItemBitmap.HMemDC, r.right - 1, r.bottom - 2);
        }
        SelectObject(ItemBitmap.HMemDC, hOldPen);
    }

    if (DownVisible && DownIndex == index)
        InvertRect(ItemBitmap.HMemDC, &r);

    BitBlt(hDC, x + r.left, r.top,
           r.right - r.left, r.bottom - r.top,
           ItemBitmap.HMemDC, 0, 0, SRCCOPY);
}

void CHeaderLine::PaintItem2(int index)
{
    HDC hDC = HANDLES(GetDC(HWindow));
    PaintItem(hDC, index);
    HANDLES(ReleaseDC(HWindow, hDC));
}

void CHeaderLine::SetMinWidths()
{
    int columnsCount = Columns->Count;

    HDC hDC = Parent->HPrivateDC;
    HFONT hOldFont = (HFONT)SelectObject(hDC, Font);

    SIZE sz;
    int i;
    for (i = 0; i < columnsCount; i++)
    {
        CColumn* column = &Columns->At(i);
        GetTextExtentPoint32W(hDC, column->Name, SalStrLen(column->Name), &sz);
        const int labelWidth = sz.cx;
        // when measuring the "Name" column and the next column isn't "Ext"
        // and integration of "Ext" into "Name" is allowed, add the width of "Ext"
        const bool extInName = i == 0 && !Parent->Parent->IsExtensionInSeparateColumn() &&
                               (Parent->Parent->ValidFileData & VALID_DATA_EXTENSION);
        int extWidth = 0;
        if (extInName)
        {
            wchar_t* colExtStr = column->Name + wcslen(column->Name) + 1; // the text "Ext" is stored after the name (in the same buffer)
            GetTextExtentPoint32W(hDC, colExtStr, (int)wcslen(colExtStr), &sz);
            extWidth = sz.cx;
        }
        // the label inside its edges, the sort arrow when it sorts, "Ext" and its arrow in the
        // Name column (common/ui/HeaderLineLayout.h, shared with the Qt frontend)
        CSortType supportedSort;
        const bool sortable = ResolveHeaderColumnSort(column->ID, FALSE, column->SupportSorting, supportedSort) != FALSE;
        column->MinWidth = HeaderColumnMinWidth(labelWidth, sortable, extInName, extWidth, SORT_BITMAP_W);
    }
    SelectObject(hDC, hOldFont);
}

CHeaderHitTestEnum
CHeaderLine::HitTest(int xPos, int yPos, int& index, BOOL& extInName)
{
    extInName = FALSE;
    // the columns and their dividers (common/ui/HeaderLineLayout.h, shared with the Qt frontend)
    std::vector<int> widths;
    std::vector<bool> fixed;
    for (int i = 0; i < Columns->Count; i++)
    {
        widths.push_back(Columns->At(i).Width);
        fixed.push_back(Columns->At(i).FixedWidth == 1);
    }
    const HeaderHitResult r = HeaderHitTest(widths, fixed, Parent->XOffset, xPos, yPos, Width, Height);
    if (r.hit == HeaderHit::None)
        return hhtNone;
    index = r.index;
    if (r.hit == HeaderHit::Divider)
        return hhtDivider;
    if (index == 0 && (Parent->Parent->ValidFileData & VALID_DATA_EXTENSION) &&
        !Parent->Parent->IsExtensionInSeparateColumn())
    {
        // measure the base text
        CColumn* column = &Columns->At(0);
        SIZE sz;
        HFONT hOldFont = (HFONT)SelectObject(ItemBitmap.HMemDC, Font);
        GetTextExtentPoint32W(ItemBitmap.HMemDC, column->Name, SalStrLen(column->Name), &sz);
        SelectObject(ItemBitmap.HMemDC, hOldFont);
        if (xPos - r.columnLeft >= HeaderExtPartLeft(sz.cx, SORT_BITMAP_W))
            extInName = TRUE;
    }
    return hhtItem;
}

void CHeaderLine::Cancel()
{
    ClearCurrentToolTip(HWindow);
    MouseIsTracked = FALSE;
    if (DownVisible && DownIndex != -1)
    {
        DownVisible = FALSE;
        PaintItem2(DownIndex);
    }
    DragIndex = -1;
    DownIndex = -1;
    if (HotIndex != -1)
    {
        int hi = HotIndex;
        HotIndex = -1;
        PaintItem2(hi);
    }
    if (MainWindow->HDisabledKeyboard == HWindow)
        MainWindow->HDisabledKeyboard = NULL;
    if (OldDragColWidth != -1)
    {
        Parent->Parent->OnHeaderLineColWidthChanged();
        OldDragColWidth = -1;
    }
}

// The parts a click sorts by: each column, and "Ext" in the Name column (HitTest's split).
namespace
{
struct HeaderPart
{
    int column;
    bool ext;
};
}

static std::vector<HeaderPart> HeaderParts(const TDirectArray<CColumn>& columns, bool extInName)
{
    std::vector<HeaderPart> parts;
    for (int i = 0; i < columns.Count; i++)
    {
        parts.push_back({i, false});
        if (i == 0 && extInName)
            parts.push_back({0, true});
    }
    return parts;
}

SalAccessibleNode CHeaderLine::AccessibleSelf() const
{
    return AccessibleSurface(SalAccessibleRole::Client, std::wstring(), SalAccessibleClientRect(HWindow));
}

int CHeaderLine::AccessibleChildCount() const
{
    const bool extInName = !Parent->Parent->IsExtensionInSeparateColumn() && (Parent->Parent->ValidFileData & VALID_DATA_EXTENSION);
    return (int)HeaderParts(*Columns, extInName).size();
}

SalAccessibleNode CHeaderLine::AccessibleChild(int index) const
{
    const bool extInName = !Parent->Parent->IsExtensionInSeparateColumn() && (Parent->Parent->ValidFileData & VALID_DATA_EXTENSION);
    const HeaderPart part = HeaderParts(*Columns, extInName)[index];
    const CColumn& column = Columns->At(part.column);
    int left = -Parent->XOffset;
    for (int i = 0; i < part.column; i++)
        left += Columns->At(i).Width;
    // the label; "Ext" is stored after the Name column's label, in the same buffer
    std::wstring label = column.Name;
    int right = left + column.Width;
    if (part.column == 0 && extInName)
    {
        HDC dc = HANDLES(GetDC(HWindow));
        HFONT oldFont = (HFONT)SelectObject(dc, Font);
        SIZE sz;
        GetTextExtentPoint32W(dc, column.Name, SalStrLen(column.Name), &sz);
        SelectObject(dc, oldFont);
        HANDLES(ReleaseDC(HWindow, dc));
        const int split = left + HeaderExtPartLeft(sz.cx, SORT_BITMAP_W);
        if (part.ext)
        {
            label = column.Name + wcslen(column.Name) + 1;
            left = split;
        }
        else
        {
            right = split;
        }
    }
    const CFilesWindow* panel = Parent->Parent;
    CSortType sort;
    const bool sortable = ResolveHeaderColumnSort(column.ID, part.ext, column.SupportSorting, sort) != FALSE;
    const bool sorted = sortable && sort == panel->SortType &&
                        (part.column != 0 || !extInName || part.ext == (panel->SortType == stExtension));
    return AccessibleColumnHeader(label, sorted ? LoadStrW(panel->ReverseSort ? IDS_ACC_SORTED_DESC : IDS_ACC_SORTED_ASC) : L"",
                                  sortable ? std::wstring(LoadStrW(IDS_ACC_PRESS)) : std::wstring(),
                                  {left, 0, right, Height});
}

bool CHeaderLine::AccessibleDoDefaultAction(int index)
{
    // what a click does: sort by the part, or reverse the sort when it already sorts by it
    const bool extInName = !Parent->Parent->IsExtensionInSeparateColumn() && (Parent->Parent->ValidFileData & VALID_DATA_EXTENSION);
    const HeaderPart part = HeaderParts(*Columns, extInName)[index];
    const CColumn& column = Columns->At(part.column);
    CSortType sort;
    if (!ResolveHeaderColumnSort(column.ID, part.ext, column.SupportSorting, sort))
        return false;
    Parent->Parent->ChangeSortType(sort, TRUE);
    return true;
}

LRESULT
CHeaderLine::WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    // accessibility (common/ui/AccessibleWin32.h)
    if (uMsg == WM_GETOBJECT)
    {
        LRESULT accessible;
        if (SalAccessibleGetObject(HWindow, wParam, lParam, this, accessible))
            return accessible;
    }
    else if (uMsg == WM_NCDESTROY)
    {
        SalAccessibleWindowGone(HWindow);
    }
    switch (uMsg)
    {
    case WM_ERASEBKGND:
    {
        return TRUE;
    }

    case WM_SIZE:
    {
        ItemBitmap.Enlarge(1, HIWORD(lParam));
        break;
    }

    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hDC = HANDLES(BeginPaint(HWindow, &ps));
        PaintAllItems(hDC, NULL); // repaint the area that needs it
        HANDLES(EndPaint(HWindow, &ps));
        return 0;
    }

    case WM_SETCURSOR:
    {
        if (MouseIsTracked)
            return TRUE;
        break;
    }

    case WM_CAPTURECHANGED:
    {
        HWND hwndNewCapture = (HWND)lParam;
        if (hwndNewCapture != HWindow)
            Cancel();
        break;
    }

    case WM_USER_MOUSEWHEEL:
    case WM_USER_MOUSEHWHEEL:
    {
        // allow the wheel to work over the header line too
        return SendMessage(Parent->HWindow, uMsg, wParam, lParam);
    }

    case WM_MOUSELEAVE:
    {
        Cancel();
        break;
    }

    case WM_DESTROY: // if the cursor is over the header line + an item is highlighted, clear the highlight before destruction
    case WM_CANCELMODE:
    {
        if (GetCapture() == HWindow)
            ReleaseCapture();
        Cancel();
        break;
    }

    case WM_USER_TTGETTEXTW:
    {
        // The body has been commented out since long before this program - the header's
        // per-column tooltips are not wired up - so this only returns "no text".
        /*
      DWORD id = wParam;
      wchar_t *text = (wchar_t *)lParam;
      if (id != 0xFFFF)  // divider
      {
        WORD index = id & 0x0000FFFF;
        BOOL ext = id & 0xFFFF0000;
        if (!ext && index < Columns->Count)
          lstrcpynW(text, Columns->At(i).Description, TOOLTIP_TEXT_MAX);
        if (ext && Columns->Count >= 2)
          lstrcpynW(text, Columns->At(1).Description, TOOLTIP_TEXT_MAX); // get the description for a detached extension
      }
*/
        return 0;
    }

    case WM_MOUSEMOVE:
    {
        int xPos = (short)LOWORD(lParam);
        int yPos = (short)HIWORD(lParam);
        BOOL mPressed = (wParam & (MK_LBUTTON | MK_RBUTTON | MK_MBUTTON)) != 0;
        int index;
        BOOL extInName;
        CHeaderHitTestEnum ht = HitTest(xPos, yPos, index, extInName);
        if (DownIndex != -1)
        {
            BOOL oldDownVisible = DownVisible;
            if (DownVisible && (ht == hhtNone || ht == hhtDivider || index != DownIndex))
                DownVisible = FALSE;
            else if (!DownVisible && ht == hhtItem && index == DownIndex)
                DownVisible = TRUE;
            if (DownVisible != oldDownVisible)
            {
                PaintItem2(DownIndex);
            }
        }
        if (DragIndex != -1)
        {
            int x = -Parent->XOffset;
            int i;
            for (i = 0; i < DragIndex; i++)
                x += Columns->At(i).Width;
            CColumn* column = &Columns->At(DragIndex);
            int newWidth = HeaderDragWidth(x, xPos, (int)column->MinWidth); // common/ui/HeaderLineLayout.h
            if (newWidth != (int)column->Width)
            {
                int delta = newWidth - (int)column->Width;
                column->Width = newWidth;
                // redraw the header line
                HDC hDC = HANDLES(GetDC(HWindow));
                HRGN hUpdateRgn = HANDLES(CreateRectRgn(0, 0, 0, 0));
                RECT r;
                r.left = x + column->Width;
                r.top = 0;
                r.right = Width;
                r.bottom = Height;
                //          TRACE_I("left:"<<r.left<<" right:"<<r.right<<" delta:"<<delta);
                ScrollWindowEx(HWindow, delta, 0,
                               &r, &r, hUpdateRgn, NULL, 0);
                // add the dragged column to the region to repaint
                HRGN hColRgn = HANDLES(CreateRectRgn(x, r.top, x + column->Width, r.bottom));
                CombineRgn(hUpdateRgn, hUpdateRgn, hColRgn, RGN_OR);
                HANDLES(DeleteObject(hColRgn));
                // let the header repaint
                PaintAllItems(hDC, hUpdateRgn);
                HANDLES(DeleteObject(hUpdateRgn));
                HANDLES(ReleaseDC(HWindow, hDC));

                int totalWidth = Parent->ItemWidth + delta;
                Parent->SetItemWidthHeight(totalWidth, Parent->ItemHeight);
                Parent->SetupScrollBars(UPDATE_HORZ_SCROLL);
                Parent->CheckAndCorrectBoundaries();

                // redraw the panel
                r = Parent->FilesRect;
                r.left = x + column->Width;
                hUpdateRgn = HANDLES(CreateRectRgn(0, 0, 0, 0));
                ScrollWindowEx(Parent->HWindow, delta, 0,
                               &r, &r, hUpdateRgn, NULL, 0);
                // add the dragged column to the region to repaint
                hColRgn = HANDLES(CreateRectRgn(x, r.top, x + column->Width, r.bottom));
                CombineRgn(hUpdateRgn, hUpdateRgn, hColRgn, RGN_OR);
                HANDLES(DeleteObject(hColRgn));
                // let the panel repaint
                Parent->PaintAllItems(hUpdateRgn, 0);
                HANDLES(DeleteObject(hUpdateRgn));
            }
        }
        if (DownIndex == -1 && DragIndex == -1)
        {
            if (ht == hhtItem)
                SetCurrentToolTip(HWindow, HotIndex | HotExt << 16);
            else
                SetCurrentToolTip(HWindow, 0xFFFF);
            int oldHotIndex = HotIndex;
            BOOL oldHotExt = HotExt;
            if (!mPressed && (ht == hhtItem || ht == hhtDivider))
            {
                if (!MouseIsTracked)
                {
                    TRACKMOUSEEVENT tme;
                    tme.cbSize = sizeof(tme);
                    tme.dwFlags = TME_LEAVE;
                    tme.hwndTrack = HWindow;
                    TrackMouseEvent(&tme);
                    MouseIsTracked = TRUE;
                }
                if (ht == hhtItem)
                {
                    CSortType supportedSort;
                    if (ResolveHeaderColumnSort(Columns->At(index).ID, extInName, Columns->At(index).SupportSorting, supportedSort))
                    {
                        HotIndex = index;
                        HotExt = extInName;
                        if (Configuration.SingleClick)
                            SetHandCursor();
                        else
                            SetCursor(LoadCursor(NULL, IDC_ARROW));
                    }
                    else
                    {
                        HotIndex = -1;
                        HotExt = FALSE;
                        SetCursor(LoadCursor(NULL, IDC_ARROW));
                    }
                }
                else
                {
                    HotIndex = -1;
                    SetCursor(LoadCursor(HInstance, MAKEINTRESOURCE(IDC_SPLIT)));
                }
            }
            if (ht == hhtNone)
            {
                SetCurrentToolTip(NULL, 0);
                if (MouseIsTracked)
                {
                    if (GetCapture() == HWindow)
                        ReleaseCapture();
                    HotIndex = -1;
                    if (Configuration.SingleClick)
                        SetCursor(LoadCursor(NULL, IDC_ARROW));
                }
            }
            if (HotIndex != oldHotIndex || oldHotExt != HotExt)
            {
                HDC hDC = HANDLES(GetDC(HWindow));
                if (oldHotIndex != -1 && (HotIndex != oldHotIndex))
                    PaintItem(hDC, oldHotIndex);
                if (HotIndex != -1)
                    PaintItem(hDC, HotIndex);
                HANDLES(ReleaseDC(HWindow, hDC));
            }
        }
        return 0;
    }

    case WM_LBUTTONDBLCLK:
    case WM_LBUTTONDOWN:
    {
        MainWindow->CancelPanelsUI(); // cancel QuickSearch and QuickEdit
        SetCurrentToolTip(NULL, 0);
        int xPos = (short)LOWORD(lParam);
        int yPos = (short)HIWORD(lParam);
        int index;
        BOOL extInName;
        CHeaderHitTestEnum ht = HitTest(xPos, yPos, index, extInName);
        CSortType requestedSort;
        if (ht == hhtItem && ResolveHeaderColumnSort(Columns->At(index).ID, extInName, Columns->At(index).SupportSorting, requestedSort))
        {
            HotIndex = -1;
            DownIndex = index;
            DownVisible = TRUE;
            SetCapture(HWindow);
            MainWindow->HDisabledKeyboard = HWindow;

            PaintItem2(DownIndex);
        }
        if (ht == hhtDivider)
        {
            if (uMsg == WM_LBUTTONDOWN)
            {
                OldDragColWidth = Columns->At(index).Width;
                SetCapture(HWindow);
                DragIndex = index;
                MainWindow->HDisabledKeyboard = HWindow;
            }
        }
        return 0;
    }

    case WM_LBUTTONUP:
    {
        SetCurrentToolTip(NULL, 0);
        int xPos = (short)LOWORD(lParam);
        int yPos = (short)HIWORD(lParam);
        int index;
        BOOL extInName;
        CHeaderHitTestEnum ht = HitTest(xPos, yPos, index, extInName);
        if (DownVisible && GetCapture() == HWindow)
        {
            ReleaseCapture();
            Cancel();
            if (ht == hhtItem && index >= 0 && index < Columns->Count)
            {
                CColumn* column = &Columns->At(index);
                CSortType st;
                if (ResolveHeaderColumnSort(column->ID, index == 0 && extInName, column->SupportSorting, st))
                    Parent->Parent->ChangeSortType(st, TRUE);
            }
        }
        else
        {
            if (GetCapture() == HWindow)
                ReleaseCapture();
            Cancel();
        }
        return 0;
    }
    }
    return CWindow::WindowProc(uMsg, wParam, lParam);
}
