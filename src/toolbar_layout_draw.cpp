// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"

#include "bitmap.h"
#include "toolbar.h"
#include "svg.h"
#include "darkmode.h"
#include "common/ui/ToolBarLayout.h"
#include "common/ui/DriveBarSpec.h"

//*****************************************************************************
//
// CToolBar
//

#define TB_SP_WIDTH ToolBarSeparatorWidth // separator width (common/ui/ToolBarLayout.h)

#define TB_ICON_TB ToolBarImageMargin // pixels above/below the icon, frame included (common/ui/ToolBarLayout.h)
#define TB_TEXT_TB ToolBarTextMargin

static void FillRectWithColor(HDC hDC, const RECT* r, COLORREF color)
{
    HGDIOBJ oldBrush = SelectObject(hDC, GetStockObject(DC_BRUSH));
    SetDCBrushColor(hDC, color);
    FillRect(hDC, r, (HBRUSH)GetStockObject(DC_BRUSH));
    SelectObject(hDC, oldBrush);
}

static void DrawDarkToolbarFrame(HDC hDC, const RECT* r, BOOL pressed)
{
    HGDIOBJ oldPen = SelectObject(hDC, GetStockObject(DC_PEN));

    // common/ui/DriveBarSpec.h, shared with the Qt frontend
    const COLORREF shadow = RGB(ToolBarDarkFrameShadow.R, ToolBarDarkFrameShadow.G, ToolBarDarkFrameShadow.B);
    const COLORREF light = RGB(ToolBarDarkFrameLight.R, ToolBarDarkFrameLight.G, ToolBarDarkFrameLight.B);
    COLORREF upperLeft = pressed ? shadow : light;
    COLORREF lowerRight = pressed ? light : shadow;
    COLORREF border = RGB(ToolBarDarkFrameBorder.R, ToolBarDarkFrameBorder.G, ToolBarDarkFrameBorder.B);

    SetDCPenColor(hDC, border);
    MoveToEx(hDC, r->left, r->top, NULL);
    LineTo(hDC, r->right - 1, r->top);
    LineTo(hDC, r->right - 1, r->bottom - 1);
    LineTo(hDC, r->left, r->bottom - 1);
    LineTo(hDC, r->left, r->top);

    if (r->right - r->left > 2 && r->bottom - r->top > 2)
    {
        SetDCPenColor(hDC, upperLeft);
        MoveToEx(hDC, r->left + 1, r->bottom - 2, NULL);
        LineTo(hDC, r->left + 1, r->top + 1);
        LineTo(hDC, r->right - 2, r->top + 1);

        SetDCPenColor(hDC, lowerRight);
        MoveToEx(hDC, r->right - 2, r->top + 1, NULL);
        LineTo(hDC, r->right - 2, r->bottom - 2);
        LineTo(hDC, r->left + 1, r->bottom - 2);
    }

    SelectObject(hDC, oldPen);
}

static COLORREF ToolBarRgb(SalRgb c)
{
    return RGB(c.R, c.G, c.B);
}

// the dark colours: common/ui/ToolBarLayout.h, shared with the Qt frontend
static COLORREF GetToolBarBkColor()
{
    return DarkMode_ShouldUseDark() ? ToolBarRgb(ToolBarDarkColors.Face) : GetSysColor(COLOR_BTNFACE);
}

static COLORREF GetToolBarTextColor()
{
    return DarkMode_ShouldUseDark() ? ToolBarRgb(ToolBarDarkColors.Text) : GetSysColor(COLOR_BTNTEXT);
}

static COLORREF GetToolBarTextShadowColor()
{
    return DarkMode_ShouldUseDark() ? ToolBarRgb(ToolBarDarkColors.TextShadow) : GetSysColor(COLOR_BTNSHADOW);
}

static COLORREF GetToolBarTextHilightColor()
{
    return DarkMode_ShouldUseDark() ? ToolBarRgb(ToolBarDarkColors.TextHilight) : GetSysColor(COLOR_BTNHILIGHT);
}

void CToolBar::SetFont()
{
    CALL_STACK_MESSAGE1("CToolBar::SetFont()");
    BOOL changed = FALSE;
    FontHeight = 0;

    if (Style & TLB_STYLE_TEXT)
    {
        HFont = (UseBoldFont && EnvFontBold != NULL) ? EnvFontBold : EnvFont; // bold bottom-bar shortcut labels

        HDC hDC = HANDLES(GetDC(NULL));
        TEXTMETRIC tm;
        HFONT hOldFont = (HFONT)SelectObject(hDC, HFont);
        GetTextMetrics(hDC, &tm);
        FontHeight = tm.tmHeight;
        SelectObject(hDC, hOldFont);
        HANDLES(ReleaseDC(NULL, hDC));

        changed = TRUE;
    }
    if (changed)
    {
        DirtyItems = TRUE;
        if (HWindow != NULL)
            InvalidateRect(HWindow, NULL, FALSE);
    }
}

int CToolBar::SetHotItem(int index)
{
    CALL_STACK_MESSAGE2("CToolBar::SetHotItem(%d)", index);
    if (HWindow == NULL)
    {
        TRACE_E("HWindow == NULL");
        return -1;
    }
    if (index == HotIndex)
        return HotIndex;
    int oldHotIndex = HotIndex;
    HotIndex = index;
    if (oldHotIndex != -1)
        DrawItem(oldHotIndex);
    if (HotIndex != -1)
        DrawItem(HotIndex);

    if (InserMarkIndex != -1)
    {
        HDC hDC = HANDLES(GetDC(HWindow));
        DrawInsertMark(hDC);
        HANDLES(ReleaseDC(HWindow, hDC));
    }
    return oldHotIndex;
}

int CToolBar::HitTest(int xPos, int yPos)
{
    CALL_STACK_MESSAGE_NONE
    if (HWindow == NULL)
    {
        TRACE_E("HWindow == NULL");
        return -1;
    }
    BOOL vertical = (Style & TLB_STYLE_VERTICAL) != 0;
    if (xPos >= 0 && xPos <= Width && yPos >= 0 && yPos < Height)
    {
        int i;
        for (i = 0; i < Items.Count; i++)
        {
            CToolBarItem* item = Items[i];
            if (item->Style & TLBI_STYLE_SEPARATOR)
                continue;
            if (vertical)
            {
                int xOffset = (Width - item->Width) / 2;
                if (yPos >= item->Offset && yPos < item->Offset + item->Height &&
                    xPos >= xOffset && xPos < xOffset + item->Width)
                {
                    return i;
                }
            }
            else
            {
                int yOffset = (Height - item->Height) / 2;
                if (xPos >= item->Offset && xPos < item->Offset + item->Width &&
                    yPos >= yOffset && yPos < yOffset + item->Height)
                {
                    return i;
                }
            }
        }
    }
    return -1;
}

BOOL CToolBar::HitTest(int xPos, int yPos, int& index, BOOL& dropDown)
{
    CALL_STACK_MESSAGE_NONE
    if (HWindow == NULL)
    {
        TRACE_E("HWindow == NULL");
        return FALSE;
    }
    BOOL vertical = (Style & TLB_STYLE_VERTICAL) != 0;
    Refresh();
    if (xPos >= 0 && xPos <= Width && yPos >= 0 && yPos < Height)
    {
        int i;
        for (i = 0; i < Items.Count; i++)
        {
            CToolBarItem* item = Items[i];
            const bool separator = (item->Style & TLBI_STYLE_SEPARATOR) != 0;
            if (vertical)
            {
                if (separator)
                    item->Width = Width - 2;
                // common/ui/ToolBarLayout.h, shared with the Qt frontend
                if (ToolBarItemHit(true, Width, Height, item->Offset, item->Width, item->Height, separator, xPos, yPos))
                {
                    if ((item->Style & TLBI_STYLE_SEPARATEDROPDOWN) &&
                        xPos >= item->Offset + item->Width - SVGArrowDropDown.GetWidth() - 4)
                        dropDown = TRUE;
                    else
                        dropDown = FALSE;
                    index = i;
                    return TRUE;
                }
            }
            else
            {
                if (separator)
                    item->Height = Height - 2 * Padding.ToolBarVertical; // separator has no height set - set it now
                if (ToolBarItemHit(false, Width, Height, item->Offset, item->Width, item->Height, separator, xPos, yPos))
                {
                    if ((item->Style & TLBI_STYLE_SEPARATEDROPDOWN) &&
                        xPos >= item->Offset + item->Width - SVGArrowDropDown.GetWidth() - 4)
                        dropDown = TRUE;
                    else
                        dropDown = FALSE;
                    index = i;
                    return TRUE;
                }
            }
        }
    }
    return FALSE;
}

BOOL CToolBar::InsertMarkHitTest(int xPos, int yPos, int& index, BOOL& after)
{
    CALL_STACK_MESSAGE5("CToolBar::InsertMarkHitTest(%d, %d, %d, %d)", xPos,
                        yPos, index, after);
    if (HWindow == NULL)
    {
        TRACE_E("HWindow == NULL");
        return FALSE;
    }
    if (yPos >= 0 && yPos < Height)
    {
        CToolBarItem* item = NULL;
        int i;
        for (i = 0; i < Items.Count; i++)
        {
            item = Items[i];
            if (item->Style & TLBI_STYLE_SEPARATOR)
                item->Height = Height - 2 * Padding.ToolBarVertical; // separator has no height set - set it now
            int yOffset = (Height - item->Height) / 2;
            if (xPos >= item->Offset && xPos < item->Offset + item->Width &&
                yPos >= yOffset && yPos < yOffset + item->Height)
            {
                int margin = 6;
                int iconSize = GetIconSizeForSystemDPI(ICONSIZE_16);
                if (item->Width < iconSize)
                    margin = 3;
                index = i;
                if (xPos <= item->Offset + margin)
                {
                    if (index > 0)
                    {
                        // prefer returning that we are after the previous item (flicker reduction)
                        index--;
                        after = TRUE;
                    }
                    else
                        after = FALSE;
                    return TRUE;
                }
                if (xPos >= item->Offset + item->Width - margin)
                {
                    after = TRUE;
                    return TRUE;
                }
                // point is over the button but not close enough to its edge
                return FALSE;
            }
        }
        if (item == NULL)
        {
            // no item
            index = -1;
            after = FALSE;
            return TRUE;
        }
        if (xPos >= item->Offset + item->Width)
        {
            // after the last item
            index = Items.Count - 1;
            after = TRUE;
            return TRUE;
        }
    }
    return FALSE;
}

void CToolBar::SetInsertMark(int index, BOOL after)
{
    CALL_STACK_MESSAGE3("CToolBar::SetInsertMark(%d, %d)", index, after);
    if (HWindow == NULL)
    {
        TRACE_E("HWindow == NULL");
        return;
    }
    if (InserMarkIndex != index || InserMarkAfter != after)
    {
        HDC hDC = HANDLES(GetDC(HWindow));
        InserMarkIndex = index;
        InserMarkAfter = after;
        DrawAllItems(hDC);
        HANDLES(ReleaseDC(HWindow, hDC));
    }
}

BOOL CToolBar::Refresh()
{
    CALL_STACK_MESSAGE1("CToolBar::Refresh()");
    if (!DirtyItems || HWindow == NULL)
        return FALSE;
    BOOL vertical = (Style & TLB_STYLE_VERTICAL) != 0;
    int offset = 0;
    int maxWidth = 0;
    int maxHeight = 0;
    HFONT hOldFont = NULL;
    if (Style & TLB_STYLE_TEXT)
        hOldFont = (HFONT)SelectObject(CacheBitmap->HMemDC, HFont);
    int i;
    for (i = 0; i < Items.Count; i++)
    {
        CToolBarItem* item = Items[i];
        if (item->Style & TLBI_STYLE_SEPARATOR)
        {
            if (vertical)
                item->Height = TB_SP_WIDTH;
            else
                item->Width = TB_SP_WIDTH;
        }
        else
        {
            // need to determine width based on content

            int textWidth = 0;

            BOOL iconPresent = FALSE;
            BOOL textPresent = FALSE;
            BOOL innerDropPresent = FALSE;
            BOOL outterDropPresent = FALSE;

            if ((Style & TLB_STYLE_IMAGE) && (item->HIcon != NULL || item->ImageIndex != -1))
                iconPresent = TRUE;

            if (!vertical && (Style & TLB_STYLE_TEXT) && (item->Style & TLBI_STYLE_SHOWTEXT) && item->Text != NULL && *item->Text != 0)
            {
                // if the item contains text, measure it
                RECT r;
                r.left = 0;
                r.top = 0;
                r.right = 0;
                r.bottom = 0;
                DWORD noPrefix = item->Style & TLBI_STYLE_NOPREFIX ? DT_NOPREFIX : 0;
                DrawTextW(CacheBitmap->HMemDC, item->Text, item->TextLen,
                         &r, DT_NOCLIP | DT_LEFT | DT_SINGLELINE | noPrefix | DT_CALCRECT);
                textWidth = r.right;
                textPresent = TRUE;
            }

            if (!vertical && (item->Style & TLBI_STYLE_WHOLEDROPDOWN))
                innerDropPresent = TRUE;

            if (!vertical && (item->Style & TLBI_STYLE_SEPARATEDROPDOWN))
                outterDropPresent = TRUE;

            // the item's layout: common/ui/ToolBarLayout.h, shared with the Qt frontend
            ToolBarItemSpec spec;
            spec.image = iconPresent != FALSE;
            if (iconPresent)
            {
                int iconSize = GetIconSizeForSystemDPI(ICONSIZE_16);
                spec.imageWidth = item->HIcon != NULL ? iconSize : ImageWidth;
                spec.imageHeight = item->HIcon != NULL ? iconSize : ImageHeight;
            }
            spec.text = textPresent != FALSE;
            spec.textWidth = textWidth;
            spec.fontHeight = FontHeight;
            spec.innerDropDown = innerDropPresent != FALSE;
            spec.outerDropDown = outterDropPresent != FALSE;
            spec.fixedWidth = (item->Style & TLBI_STYLE_FIXEDWIDTH) != 0;
            spec.dropDownWidth = SVGArrowDropDown.GetWidth();
            ToolBarPaddingSpec padding;
            padding.iconLeft = Padding.IconLeft;
            padding.iconRight = Padding.IconRight;
            padding.buttonIconText = Padding.ButtonIconText;
            padding.textLeft = Padding.TextLeft;
            padding.textRight = Padding.TextRight;
            const ToolBarItemLayout layout = ComputeToolBarItem(spec, padding);
            if (iconPresent)
                item->IconX = (WORD)layout.iconX;
            if (textPresent)
                item->TextX = (WORD)layout.textX;
            if (innerDropPresent)
                item->InnerX = (WORD)layout.innerX;
            if (outterDropPresent)
                item->OutterX = (WORD)layout.outerX;
            const int width = layout.width;
            const int height = layout.height;

            if (!(item->Style & TLBI_STYLE_FIXEDWIDTH))
                item->Width = width;
            item->Height = height;
        }
        item->Offset = offset;
        maxWidth = max(maxWidth, item->Width);
        maxHeight = max(maxHeight, item->Height);
        offset += vertical ? item->Height : item->Width;
    }
    if (hOldFont != NULL)
        SelectObject(CacheBitmap->HMemDC, hOldFont);
    CacheBitmap->Enlarge(maxWidth, maxHeight);
    DirtyItems = FALSE; // must set before paint to avoid recursion

    if (HWindow != NULL)
    {
        InvalidateRect(HWindow, NULL, FALSE);
        UpdateWindow(HWindow);
        return TRUE;
    }
    else
        return FALSE;
}

void CToolBar::DrawDropDown(HDC hDC, int x, int y, BOOL grayed)
{
    CALL_STACK_MESSAGE_NONE
    SVGArrowDropDown.AlphaBlend(hDC,
                                x,
                                y,
                                -1, -1,
                                grayed ? SVGSTATE_DISABLED : SVGSTATE_ENABLED);
}

void CToolBar::DrawItem(int index)
{
    CALL_STACK_MESSAGE2("CToolBar::DrawItem(%d)", index);
    if (HWindow == NULL)
    {
        TRACE_E("HWindow == NULL");
        return;
    }
    if (Refresh())
        return; // if everything was repainted, nothing else to do

    HDC hDC = HANDLES(GetDC(HWindow));
    DrawItem(hDC, index);
    HANDLES(ReleaseDC(HWindow, hDC));
}

void CToolBar::DrawItem(HDC hDC, int index)
{
    CALL_STACK_MESSAGE_NONE
    if (HWindow == NULL)
    {
        TRACE_E("HWindow == NULL");
        return;
    }
    if (index < 0 || index >= Items.Count)
    {
        // we had several crashes in CToolBar::DrawItem
        TRACE_E("index=" << index << " Items.Count=" << Items.Count);
        return;
    }
    BOOL vertical = (Style & TLB_STYLE_VERTICAL) != 0;
    BOOL useDarkToolbar = DarkMode_ShouldUseDark();

    CToolBarItem* item = Items[index];
    int width = item->Width;
    int height = item->Height;
    int centerOffset;
    if (vertical)
        centerOffset = (Width - width) / 2;
    else
        centerOffset = ToolBarItemTop(Height, height); // common/ui/ToolBarLayout.h

    //  TRACE_I("TB DrawItem index:"<<index<<" x:"<<item->Offset);

    // podmazu plochu podkladovou barvou
    RECT r1;
    r1.left = 0;
    r1.top = 0;
    if (vertical)
    {
        r1.right = Width;
        r1.bottom = height;
    }
    else
    {
        r1.right = width;
        r1.bottom = Height;
    }
    if (useDarkToolbar)
        FillRectWithColor(CacheBitmap->HMemDC, &r1, GetToolBarBkColor());
    else
        FillRect(CacheBitmap->HMemDC, &r1, HDialogBrush);

    if (item->Style & TLBI_STYLE_SEPARATOR)
    {
        COLORREF separatorDark = useDarkToolbar ? ToolBarRgb(ToolBarDarkSeparator) : GetSysColor(COLOR_BTNSHADOW);
        COLORREF separatorLight = useDarkToolbar ? RGB(45, 45, 48) : GetSysColor(COLOR_BTNHIGHLIGHT);
        if (vertical)
        {
            int y = height / 2 - 1;
            HGDIOBJ hOldPen = SelectObject(CacheBitmap->HMemDC, GetStockObject(DC_PEN));
            SetDCPenColor(CacheBitmap->HMemDC, separatorDark);
            MoveToEx(CacheBitmap->HMemDC, 1, y, NULL);
            LineTo(CacheBitmap->HMemDC, Width - 1, y);
            if (!useDarkToolbar)
            {
                SetDCPenColor(CacheBitmap->HMemDC, separatorLight);
                MoveToEx(CacheBitmap->HMemDC, 1, y + 1, NULL);
                LineTo(CacheBitmap->HMemDC, Width - 1, y + 1);
            }
            SelectObject(CacheBitmap->HMemDC, hOldPen);
        }
        else
        {
            int x = ToolBarSeparatorX(width);
            HGDIOBJ hOldPen = SelectObject(CacheBitmap->HMemDC, GetStockObject(DC_PEN));
            SetDCPenColor(CacheBitmap->HMemDC, separatorDark);
            MoveToEx(CacheBitmap->HMemDC, x, 1, NULL);
            LineTo(CacheBitmap->HMemDC, x, Height - 1);
            if (!useDarkToolbar)
            {
                SetDCPenColor(CacheBitmap->HMemDC, separatorLight);
                MoveToEx(CacheBitmap->HMemDC, x + 1, 1, NULL);
                LineTo(CacheBitmap->HMemDC, x + 1, Height - 1);
            }
            SelectObject(CacheBitmap->HMemDC, hOldPen);
        }
    }
    else
    {
        int imgW = 0;
        int imgH = 0;
        BOOL iconPresent = FALSE;
        BOOL textPresent = FALSE;
        BOOL innerDropPresent = FALSE;
        BOOL outterDropPresent = FALSE;
        if ((Style & TLB_STYLE_IMAGE) && (item->HIcon != NULL || item->ImageIndex != -1))
        {
            iconPresent = TRUE;
            if (item->HIcon != NULL)
            {
                int iconSize = GetIconSizeForSystemDPI(ICONSIZE_16);
                imgW = iconSize;
                imgH = iconSize;
            }
            else
            {
                if (HImageList == NULL)
                    TRACE_E("CToolBar::DrawItem HImageList is not assigned.");

                imgW = ImageWidth;
                imgH = ImageHeight;
            }
        }
        if (!vertical && (Style & TLB_STYLE_TEXT) && (item->Style & TLBI_STYLE_SHOWTEXT) && item->Text != NULL && *item->Text != 0)
            textPresent = TRUE;
        if (!vertical && (item->Style & TLBI_STYLE_WHOLEDROPDOWN))
            innerDropPresent = TRUE;
        if (!vertical && (item->Style & TLBI_STYLE_SEPARATEDROPDOWN))
            outterDropPresent = TRUE;

        RECT r;
        r.left = 0;
        r.top = centerOffset;
        r.right = width;
        r.bottom = r.top + height;

        BOOL grayed = !Customizing && (item->State & TLBI_STATE_GRAYED);
        if (HelpMode && HotIndex == index)
            grayed = FALSE; // in help mode, disabled items are highlighted too
        // the frame's decision (common/ui/ToolBarLayout.h, shared with the Qt frontend)
        const ToolBarItemLook look = ToolBarItemLookFor(
            HotIndex == index, (item->State & TLBI_STATE_CHECKED) != 0, (item->State & TLBI_STATE_PRESSED) != 0,
            (item->State & TLBI_STATE_DROPDOWNPRESSED) != 0, grayed != FALSE, Customizing != FALSE, outterDropPresent != FALSE);
        const BOOL bodyDown = look.bodyDown; // is the body pressed?
        const BOOL dropDown = look.dropDownDown; // is the drop down pressed?
        const BOOL checked = look.checked;

        // draw frame
        if (look.body != ToolBarFrame::None)
        {
            if (outterDropPresent)
                r.right -= 2 + SVGArrowDropDown.GetWidth() + 2;

            if (checked)
            {
                if (look.dither)
                {
                    // dithered pressed background
                    SetBrushOrgEx(CacheBitmap->HMemDC, 0, r.top, NULL);
                    HBRUSH hOldBrush = (HBRUSH)SelectObject(CacheBitmap->HMemDC, HDitherBrush);
                    // the dither's colours (common/ui/DriveBarSpec.h, shared with the Qt frontend)
                    int oldTextColor = SetTextColor(CacheBitmap->HMemDC, useDarkToolbar ? ToolBarRgb(ToolBarDarkDitherFace) : GetSysColor(COLOR_BTNFACE));
                    int oldBkColor = SetBkColor(CacheBitmap->HMemDC, useDarkToolbar ? ToolBarRgb(ToolBarDarkDitherHighlight) : GetSysColor(COLOR_3DHILIGHT));
                    PatBlt(CacheBitmap->HMemDC, r.left + 1, r.top + 1,
                           r.right - r.left - 2, r.bottom - r.top - 2, PATCOPY);
                    SetTextColor(CacheBitmap->HMemDC, oldTextColor);
                    SetBkColor(CacheBitmap->HMemDC, oldBkColor);
                    SelectObject(CacheBitmap->HMemDC, hOldBrush);
                }
            }

            // frame around body
            const BOOL sunken = look.body == ToolBarFrame::Sunken;
            if (useDarkToolbar)
                DrawDarkToolbarFrame(CacheBitmap->HMemDC, &r, sunken);
            else
                DrawEdge(CacheBitmap->HMemDC, &r, sunken ? BDR_SUNKENOUTER : BDR_RAISEDINNER, BF_RECT);

            if (look.dropDown != ToolBarFrame::None)
            {
                // frame around drop down
                r.left = r.right;
                r.right = width;
                const BOOL dropSunken = look.dropDown == ToolBarFrame::Sunken;
                if (useDarkToolbar)
                    DrawDarkToolbarFrame(CacheBitmap->HMemDC, &r, dropSunken);
                else
                    DrawEdge(CacheBitmap->HMemDC, &r, dropSunken ? BDR_SUNKENOUTER : BDR_RAISEDINNER, BF_RECT);
            }
        }

        if (iconPresent)
        {
            if (grayed)
            {
                // draw either with background (faster) or transparent when checked
                int offset = bodyDown ? 1 : 0;
                int x = item->IconX + offset;
                int y = ToolBarImageY(centerOffset, item->Height, imgH, bodyDown != FALSE);
                int iconSize = GetIconSizeForSystemDPI(ICONSIZE_16);
                if (item->HIcon != NULL)
                    DrawIconEx(CacheBitmap->HMemDC, x, y, item->HIcon, iconSize, iconSize, 0, NULL, DI_NORMAL);
                else
                {
                    HIMAGELIST hImageList = HImageList;
                    ImageList_Draw(hImageList, item->ImageIndex, CacheBitmap->HMemDC,
                                   x, y, checked ? ILD_TRANSPARENT : ILD_NORMAL);
                }
                if (item->HOverlay != NULL)
                    DrawIconEx(CacheBitmap->HMemDC, x, y, item->HOverlay, iconSize, iconSize, 0, NULL, DI_NORMAL);
            }
            else
            {
                // draw either with background (faster) or transparent when checked
                int offset = bodyDown ? 1 : 0;
                int x = item->IconX + offset;
                int y = ToolBarImageY(centerOffset, item->Height, imgH, bodyDown != FALSE);
                int iconSize = GetIconSizeForSystemDPI(ICONSIZE_16);
                if (item->HIcon != NULL)
                    DrawIconEx(CacheBitmap->HMemDC, x, y, item->HIcon, iconSize, iconSize, 0, NULL, DI_NORMAL);
                else
                {
                    HIMAGELIST hImageList = HHotImageList ? HHotImageList : HImageList;
                    //if (HHotImageList != NULL && (bodyDown || HotIndex == index))
                    //  hImageList = HHotImageList;

                    ImageList_Draw(hImageList, item->ImageIndex, CacheBitmap->HMemDC,
                                   x, y, checked ? ILD_TRANSPARENT : ILD_NORMAL);
                    //          if (!checked)
                    //          {
                    //            COLORREF bkC = ImageList_GetBkColor(hImageList);
                    //          }
                }
                if (item->HOverlay != NULL)
                    DrawIconEx(CacheBitmap->HMemDC, x, y, item->HOverlay, iconSize, iconSize, 0, NULL, DI_NORMAL);
            }
        }

        if (textPresent)
        {
            int offset = bodyDown ? 1 : 0;
            r.left = item->TextX + offset;
            r.right = width + offset;
            r.top = centerOffset + offset;
            r.bottom = r.top + item->Height;
            DWORD noPrefix = item->Style & TLBI_STYLE_NOPREFIX ? DT_NOPREFIX : 0;
            HFONT hOldFont = (HFONT)SelectObject(CacheBitmap->HMemDC, HFont);
            if (grayed)
            {
                RECT textR2 = r;
                textR2.left++;
                textR2.top++;
                textR2.right++;
                textR2.bottom++;
                SetTextColor(CacheBitmap->HMemDC, GetToolBarTextHilightColor());
                DrawTextW(CacheBitmap->HMemDC, item->Text, item->TextLen,
                         &textR2, noPrefix | DT_NOCLIP | DT_LEFT | DT_SINGLELINE | DT_VCENTER);
                SetTextColor(CacheBitmap->HMemDC, GetToolBarTextShadowColor());
            }
            else
                SetTextColor(CacheBitmap->HMemDC, GetToolBarTextColor());
            DrawTextW(CacheBitmap->HMemDC, item->Text, item->TextLen, &r,
                     noPrefix | DT_NOCLIP | DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            if (hOldFont != NULL)
                SelectObject(CacheBitmap->HMemDC, hOldFont);
        }

        if (innerDropPresent || outterDropPresent)
        {
            int y = ToolBarDropDownY(centerOffset, height, SVGArrowDropDown.GetHeight());
            if (innerDropPresent)
            {
                int offset = 0;
                if (!grayed && bodyDown)
                    offset = 1;
                DrawDropDown(CacheBitmap->HMemDC, item->InnerX + offset, y + offset, grayed);
            }
            if (outterDropPresent)
            {
                int offset = 0;
                if (!grayed && dropDown)
                    offset = 1;
                // here we only shift down - we have limited space
                DrawDropDown(CacheBitmap->HMemDC, item->OutterX, y + offset, grayed);
            }
        }
    }
    if (vertical)
        BitBlt(hDC, 0, item->Offset, Width, height, CacheBitmap->HMemDC, 0, 0, SRCCOPY);
    else
        BitBlt(hDC, item->Offset, 0, width, Height, CacheBitmap->HMemDC, 0, 0, SRCCOPY);
}

void CToolBar::DrawAllItems(HDC hDC)
{
    CALL_STACK_MESSAGE1("CToolBar::DrawAllItems()");
    if (HWindow == NULL)
    {
        TRACE_E("HWindow == NULL");
        return;
    }
    if (Refresh())
        return; // if everything was repainted, nothing else to do

    BOOL vertical = (Style & TLB_STYLE_VERTICAL) != 0;

    int start = 0;
    int end = Width;

    RECT clipRect;
    int clipRectType = GetClipBox(hDC, &clipRect);
    if (clipRectType == SIMPLEREGION || clipRectType == COMPLEXREGION)
    {
        if (vertical)
        {
            start = clipRect.top;
            end = clipRect.bottom;
        }
        else
        {
            start = clipRect.left;
            end = clipRect.right;
        }
    }
    int offset = 0;
    int length;

    int i;
    for (i = 0; i < Items.Count; i++)
    {
        CToolBarItem* item = Items[i];
        offset = item->Offset;
        if (vertical)
        {
            length = item->Height;
            if (offset < Height &&
                !((offset < start && offset + length <= start) || (offset >= end && offset + length > end)))
                DrawItem(hDC, i);
        }
        else
        {
            length = item->Width;
            if (offset < Width &&
                !((offset < start && offset + length <= start) || (offset >= end && offset + length > end)))
                DrawItem(hDC, i);
        }
        offset += length;
    }
    // domazu zbytek na konci
    if (vertical)
    {
        if (offset < Height)
        {
            length = Height;
            if (!((offset < start && offset + length <= start) || (offset >= end && offset + length > end)))
            {
                RECT r;
                r.left = 0;
                r.top = offset;
                r.right = Width;
                r.bottom = offset + length;
                if (DarkMode_ShouldUseDark())
                    FillRectWithColor(hDC, &r, GetToolBarBkColor());
                else
                    FillRect(hDC, &r, HDialogBrush);
            }
        }
    }
    else
    {
        if (offset < Width)
        {
            length = Width;
            if (!((offset < start && offset + length <= start) || (offset >= end && offset + length > end)))
            {
                RECT r;
                r.left = offset;
                r.top = 0;
                r.right = offset + length;
                r.bottom = Height;
                if (DarkMode_ShouldUseDark())
                    FillRectWithColor(hDC, &r, GetToolBarBkColor());
                else
                    FillRect(hDC, &r, HDialogBrush);
            }
        }
    }
    if (InserMarkIndex != -1)
        DrawInsertMark(hDC);
}

void CToolBar::DrawInsertMark(HDC hDC)
{
    CALL_STACK_MESSAGE1("CToolBar::DrawInsertMark()");
    if (HWindow == NULL)
    {
        TRACE_E("HWindow == NULL");
        return;
    }
    if (InserMarkIndex == -1)
        return;
    int x = 0;
    // urcime posizici
    if (InserMarkIndex >= 0 && InserMarkIndex < Items.Count)
    {
        CToolBarItem* item = Items[InserMarkIndex];
        x = item->Offset;
        if (InserMarkAfter)
            x += item->Width;
    }
    x -= 1;
    HPEN hPen = HANDLES(CreatePen(PS_SOLID, 0, RGB(0, 0, 0)));
    HPEN hOldPen = (HPEN)SelectObject(hDC, hPen);
    // vrchni dve vodorovne cary
    MoveToEx(hDC, x - 2, 0, NULL);
    LineTo(hDC, x + 4, 0);
    MoveToEx(hDC, x - 1, 1, NULL);
    LineTo(hDC, x + 3, 1);
    // dve svisle cary
    MoveToEx(hDC, x, 2, NULL);
    LineTo(hDC, x, Height - 2);
    MoveToEx(hDC, x + 1, 2, NULL);
    LineTo(hDC, x + 1, Height - 2);
    // spodni dve vodorovne cary
    MoveToEx(hDC, x - 1, Height - 2, NULL);
    LineTo(hDC, x + 3, Height - 2);
    MoveToEx(hDC, x - 2, Height - 1, NULL);
    LineTo(hDC, x + 4, Height - 1);
    SelectObject(hDC, hOldPen);
    HANDLES(DeleteObject(hPen));
}
