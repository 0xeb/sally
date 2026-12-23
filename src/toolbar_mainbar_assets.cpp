// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"

#include <cerrno>
#include <cwctype>

#include "bitmap.h"
#include "toolbar.h"
#include "common/ui/MainToolBarButtons.h"
#include "common/ui/ToolBarLayout.h"
#include "common/ui/BottomBarSpec.h"
#include "common/ui/CommandRecord.h"
#include "common/ui/AccessibleWin32.h"
#include "common/ui/ToolBarLayout.h"
#include "mainwnd.h"
#include "command_actions_native.h"
#include "common/commands/CommandSearch.h"
//#include "usermenu.h"
#include "cfgdlg.h"
#include "plugins.h"
#include "fileswnd.h"

#include "nanosvg\nanosvg.h"
#include "nanosvg\nanosvgrast.h"
#include "svg.h"

// A button's commands (its look is common/ui/MainToolBarButtons.h's)
struct CButtonData
{
    unsigned int ID : 16;           // universal Command
    unsigned int LeftID : 16;       // Command for left panel
    unsigned int RightID : 16;      // Command for right panel
    DWORD* Enabler;                 // control variable for enabling button
    DWORD* LeftEnabler;             // control variable for enabling button
    DWORD* RightEnabler;            // control variable for enabling button
};

// the button indices (TBBE_*): common/ui/MainToolBarButtons.h, shared with the Qt frontend

#define NIB1(x) x
#define NIB2(x) x,
#define NIB3(x) x

DWORD* MainMenuEnablerVariable(MainMenuEnabler enabler); // menu_builders.cpp

// A button's commands and their enabler variables (what ToolBarButtons held): the shared records
// (common/ui/CommandRecord.h) with native's variables
static CButtonData ToolBarButtonData(int tbbe)
{
    const ToolBarButtonRecord r = ToolBarButtonRecordOf(tbbe);
    CButtonData data;
    data.ID = r.active.id;
    data.LeftID = r.left.id;
    data.RightID = r.right.id;
    data.Enabler = MainMenuEnablerVariable(r.active.enabler);
    data.LeftEnabler = MainMenuEnablerVariable(r.left.enabler);
    data.RightEnabler = MainMenuEnablerVariable(r.right.enabler);
    return data;
}

//
// TopToolbar
//
// Defines all possible buttons that can be contained in TopToolbar.
// The order determines the order of buttons in the toolbar configuration dialog and can
// be changed arbitrarily.
//

DWORD TopToolBarButtons[] =
    {
        TBBE_BACK,
        TBBE_FORWARD,
        TBBE_HOTPATHSDROP,
        TBBE_PARENT_DIR,
        TBBE_ROOT_DIR,

        NIB2(TBBE_CONNECT_NET)
            TBBE_DISCONNECT_NET,
        TBBE_CREATE_DIR,
        TBBE_FIND_FILE,
        TBBE_CHANGEDIR,
        TBBE_SHARES,

        TBBE_VIEW_MODE,
        TBBE_SORT_NAME,
        TBBE_SORT_EXT,
        TBBE_SORT_SIZE,
        TBBE_SORT_DATE,

        TBBE_FILTER,
        TBBE_REFRESH,
        TBBE_SWAP_PANELS,
        TBBE_SMART_COLUMN_MODE,

        TBBE_USER_MENU_DROP,
        TBBE_CMD,

        TBBE_COPY,
        TBBE_MOVE,
        TBBE_DELETE,
        TBBE_EMAIL,

        TBBE_COMPRESS,
        TBBE_UNCOMPRESS,
        TBBE_QUICK_RENAME,
        TBBE_CHANGE_CASE,
        TBBE_CONVERT,
        TBBE_VIEW,
        TBBE_EDIT,
        TBBE_EDITNEW,
        TBBE_NEW,

        TBBE_CLIPBOARD_CUT,
        TBBE_CLIPBOARD_COPY,
        TBBE_CLIPBOARD_PASTE,
        TBBE_PASTESHORTCUT,
        TBBE_CHANGE_ATTR,
        TBBE_COMPARE_DIR,
        TBBE_DRIVE_INFO,
        TBBE_CALCDIRSIZES,
        TBBE_OCCUPIEDSPACE,
        TBBE_PERMISSIONS,
        TBBE_PROPERTIES,
        TBBE_FOCUSSHORTCUT,

        TBBE_OPEN_IN_OTHER_ACT,
        TBBE_OPEN_IN_OTHER,
        TBBE_AS_OTHER_PANEL,

        TBBE_SELECT,
        TBBE_UNSELECT,
        TBBE_INVERT_SEL,
        TBBE_SELECT_ALL,
        TBBE_UNSELECT_ALL,
        TBBE_RESELECT,
        TBBE_SEL_BY_EXT,
        TBBE_UNSEL_BY_EXT,
        TBBE_SEL_BY_NAME,
        TBBE_UNSEL_BY_NAME,
        TBBE_PREV_SELECTED,
        TBBE_NEXT_SELECTED,
        TBBE_SAVESELECTION,
        TBBE_LOADSELECTION,
        TBBE_HIDE_SELECTED,
        TBBE_HIDE_UNSELECTED,
        TBBE_SHOW_ALL,

        TBBE_PACK,
        TBBE_UNPACK,

        NIB2(TBBE_OPEN_FOLDER)
            NIB2(TBBE_OPEN_ACTIVE)
                NIB2(TBBE_OPEN_DESKTOP)
                    NIB2(TBBE_OPEN_MYCOMP)
                        NIB2(TBBE_OPEN_CONTROL)
                            NIB2(TBBE_OPEN_PRINTERS)
                                NIB2(TBBE_OPEN_NETWORK)
                                    NIB2(TBBE_OPEN_RECYCLE)
                                        NIB2(TBBE_OPEN_FONTS)
                                            NIB2(TBBE_OPEN_MYDOC)

                                                TBBE_CONFIGRATION,

        NIB2(TBBE_HELP_CONTENTS)
            NIB2(TBBE_HELP_CONTEXT)

                TBBE_TERMINATOR // terminator - must be here!
};

DWORD LeftToolBarButtons[] =
    {
        TBBE_CHANGE_DRIVE_L,
        TBBE_PARENT_DIR,
        TBBE_ROOT_DIR,
        TBBE_CHANGEDIR,
        TBBE_AS_OTHER_PANEL,
        TBBE_BACK,
        TBBE_FORWARD,
        TBBE_VIEW_MODE,
        TBBE_SORT_NAME,
        TBBE_SORT_EXT,
        TBBE_SORT_SIZE,
        TBBE_SORT_DATE,
        TBBE_FILTER,
        TBBE_REFRESH,
        TBBE_SMART_COLUMN_MODE,

        TBBE_TERMINATOR // terminator - must be here!
};

DWORD RightToolBarButtons[] =
    {
        TBBE_CHANGE_DRIVE_R,
        TBBE_PARENT_DIR,
        TBBE_ROOT_DIR,
        TBBE_CHANGEDIR,
        TBBE_AS_OTHER_PANEL,
        TBBE_BACK,
        TBBE_FORWARD,
        TBBE_VIEW_MODE,
        TBBE_SORT_NAME,
        TBBE_SORT_EXT,
        TBBE_SORT_SIZE,
        TBBE_SORT_DATE,
        TBBE_FILTER,
        TBBE_REFRESH,
        TBBE_SMART_COLUMN_MODE,

        TBBE_TERMINATOR // terminator - must be here!
};

void GetSVGIconsMainToolbar(CSVGIcon** svgIcons, int* svgIconsCount)
{
    static CSVGIcon SVGIcons[TBBE_TERMINATOR];
    for (auto i = 0; i < TBBE_TERMINATOR; i++)
    {
        SVGIcons[i].ImageIndex = MainToolBarButtons[i].ImageIndex;
        SVGIcons[i].SVGName = MainToolBarButtons[i].SVGName;
    }
    *svgIcons = SVGIcons;
    *svgIconsCount = TBBE_TERMINATOR;
}

std::vector<sally::commands::CoreMenuAction> sally::commands::CoreToolBarActions()
{
    struct Identity { unsigned Command; const wchar_t* Name; };
    static const Identity additional[] = {
        {CM_LEFTNAME, L"core.left.sort-name"}, {CM_RIGHTNAME, L"core.right.sort-name"},
        {CM_LEFTEXT, L"core.left.sort-extension"}, {CM_RIGHTEXT, L"core.right.sort-extension"},
        {CM_LEFTSIZE, L"core.left.sort-size"}, {CM_RIGHTSIZE, L"core.right.sort-size"},
        {CM_LEFTTIME, L"core.left.sort-time"}, {CM_RIGHTTIME, L"core.right.sort-time"},
        {CM_ACTIVEPARENTDIR, L"core.panel.parent-directory"}, {CM_ACTIVEROOTDIR, L"core.panel.root-directory"},
        {CM_LEFT_CHANGEDIR, L"core.left.change-directory"}, {CM_RIGHT_CHANGEDIR, L"core.right.change-directory"},
        {CM_OPEN_IN_OTHER_PANEL, L"core.panel.open-in-other"}, {CM_OPEN_IN_OTHER_PANEL_ACT, L"core.panel.focus-in-other"},
        {CM_ACTIVE_AS_OTHER, L"core.panel.use-other-path"},
        {CM_ACTIVE_SMARTMODE, L"core.panel.smart-columns"},
        {CM_LEFT_SMARTMODE, L"core.left.smart-columns"}, {CM_RIGHT_SMARTMODE, L"core.right.smart-columns"},
    };
    std::vector<CoreMenuAction> result;
    const auto add = [&](unsigned command, unsigned text, DWORD* enabler, CorePanelTarget side)
    {
        if (!command) return;
        const wchar_t* id = CoreMainMenuActionId(command);
        if (!id)
            for (const auto& row : additional) if (row.Command == command) { id = row.Name; break; }
        if (!id) return; // popup-only transports and protected native navigation are not invented commands
        const auto found = std::find_if(result.begin(), result.end(), [&](const auto& row) { return row.Command == command; });
        if (found != result.end())
        {
            if (side != CorePanelTarget::Active) found->PanelTarget = side;
            return;
        }
        result.push_back({id, command, text, static_cast<std::uint32_t>(side == CorePanelTarget::Left ? IDS_MENU_LEFT :
            side == CorePanelTarget::Right ? IDS_MENU_RIGHT : IDS_MENU_CMD), enabler, side});
    };
    for (int i = 0; i < TBBE_TERMINATOR; ++i)
    {
        const CButtonData button = ToolBarButtonData(i);
        const auto& spec = MainToolBarButtons[i];
        add(button.ID, spec.ToolTipResID, button.Enabler, CorePanelTarget::Active);
        add(button.LeftID, spec.ToolTipResID, button.LeftEnabler, CorePanelTarget::Left);
        add(button.RightID, spec.ToolTipResID, button.RightEnabler, CorePanelTarget::Right);
    }
    // Both native smart-column command numbers call ToggleSmartColumnMode.
    // Share the existing profile identity instead of creating a second action.
    for (auto& row : result)
        if (row.Command == CM_ACTIVE_SMARTMODE) row.CanonicalCommand = CM_TOGGLEELASTICSMART;
    result.push_back({L"core.panel.smart-columns", CM_TOGGLEELASTICSMART, IDS_TBTT_SMARTMODE, IDS_MENU_CMD, nullptr});
    // Attribute sorting has a real native submenu implementation but no current
    // toolbar icon. Keep it in the same sorting family with its own localized label.
    result.push_back({L"core.panel.sort-attributes", CM_ACTIVEATTR, IDS_TBTT_SORTBYATTR, IDS_MENU_CMD, nullptr});
    result.push_back({L"core.left.sort-attributes", CM_LEFTATTR, IDS_TBTT_SORTBYATTR, IDS_MENU_LEFT, nullptr, CorePanelTarget::Left});
    result.push_back({L"core.right.sort-attributes", CM_RIGHTATTR, IDS_TBTT_SORTBYATTR, IDS_MENU_RIGHT, nullptr, CorePanelTarget::Right});
    return result;
}

//****************************************************************************
//
// CreateGrayscaleAndMaskBitmaps
//
// The grey and mask bitmaps (common/ui/GrayscaleMask.h, shared with the Qt frontend's plugin host).
//

BOOL CreateGrayscaleAndMaskBitmaps(HBITMAP hSource, COLORREF transparent,
                                   HBITMAP& hGrayscale, HBITMAP& hMask)
{
    CALL_STACK_MESSAGE1("CreateGrayscaleAndMaskBitmaps(, , ,)");
    return sally::ui::CreateGrayscaleAndMaskBitmaps(hSource, transparent, hGrayscale, hMask);
}

// JRYFIXME - temporary for transition to SVG
BOOL CreateGrayscaleAndMaskBitmaps_tmp(HBITMAP hSource, COLORREF transparent, COLORREF bkColorForAlpha,
                                       HBITMAP& hGrayscale, HBITMAP& hMask)
{
    CALL_STACK_MESSAGE1("CreateGrayscaleAndMaskBitmaps(, , ,)");
    BOOL ret = FALSE;
    VOID* lpvBits = NULL;
    VOID* lpvBitsMask = NULL;
    hGrayscale = NULL;
    hMask = NULL;
    HDC hDC = HANDLES(GetDC(NULL));

    // get bitmap dimensions
    BITMAPINFO bi;
    memset(&bi, 0, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biBitCount = 0; // we don't want a palette

    if (!GetDIBits(hDC,
                   hSource,
                   0, 0,
                   NULL,
                   &bi,
                   DIB_RGB_COLORS))
    {
        TRACE_E("GetDIBits failed");
        goto exitus;
    }

    if (bi.bmiHeader.biSizeImage == 0)
    {
        TRACE_E("bi.bmiHeader.biSizeImage = 0");
        goto exitus;
    }

    // requested color depth is 24 bits
    bi.bmiHeader.biSizeImage = ((((bi.bmiHeader.biWidth * 24) + 31) & ~31) >> 3) * bi.bmiHeader.biHeight;
    // allocate required space
    lpvBits = malloc(bi.bmiHeader.biSizeImage);
    if (lpvBits == NULL)
    {
        TRACE_E("malloc failed");
        goto exitus;
    }
    lpvBitsMask = malloc(bi.bmiHeader.biSizeImage);
    if (lpvBitsMask == NULL)
    {
        TRACE_E("malloc failed");
        goto exitus;
    }

    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 24;
    bi.bmiHeader.biCompression = BI_RGB;

    // get actual data
    if (!GetDIBits(hDC,
                   hSource,
                   0, bi.bmiHeader.biHeight,
                   lpvBits,
                   &bi,
                   DIB_RGB_COLORS))
    {
        TRACE_E("GetDIBits failed");
        goto exitus;
    }

    // get actual data for mask
    if (!GetDIBits(hDC,
                   hSource,
                   0, bi.bmiHeader.biHeight,
                   lpvBitsMask,
                   &bi,
                   DIB_RGB_COLORS))
    {
        TRACE_E("GetDIBits failed");
        goto exitus;
    }

    // convert to grayscale
    BYTE* rgb;
    BYTE* rgbMask;
    rgb = (BYTE*)lpvBits;
    rgbMask = (BYTE*)lpvBitsMask;
    int i;
    for (i = 0; i < bi.bmiHeader.biWidth * bi.bmiHeader.biHeight; i++)
    {
        BYTE r = rgb[2];
        BYTE g = rgb[1];
        BYTE b = rgb[0];
        // common/ui/ToolBarLayout.h, shared with the Qt frontend
        const SalRgb pixel = {r, g, b};
        const SalRgb face = {GetRValue(bkColorForAlpha), GetGValue(bkColorForAlpha), GetBValue(bkColorForAlpha)};
        const SalRgb key = {GetRValue(transparent), GetGValue(transparent), GetBValue(transparent)};
        if (!ToolBarImageTransparent(pixel, key, face))
        {
            rgb[0] = rgb[1] = rgb[2] = ToolBarGrayImagePixel(pixel, face);
            rgbMask[0] = rgbMask[1] = rgbMask[2] = (BYTE)0;
        }
        else
            rgbMask[0] = rgbMask[1] = rgbMask[2] = (BYTE)255;
        rgb += 3;
        rgbMask += 3;
    }

    // create new bitmap from grayscale data
    hGrayscale = HANDLES(CreateDIBitmap(hDC,
                                        &bi.bmiHeader,
                                        (LONG)CBM_INIT,
                                        lpvBits,
                                        &bi,
                                        DIB_RGB_COLORS));
    if (hGrayscale == NULL)
    {
        TRACE_E("CreateDIBitmap failed");
        goto exitus;
    }

    // create new bitmap from mask data
    hMask = HANDLES(CreateDIBitmap(hDC,
                                   &bi.bmiHeader,
                                   (LONG)CBM_INIT,
                                   lpvBitsMask,
                                   &bi,
                                   DIB_RGB_COLORS));
    if (hMask == NULL)
    {
        HANDLES(DeleteObject(hGrayscale));
        hGrayscale = NULL;
        TRACE_E("CreateDIBitmap failed");
        goto exitus;
    }

    ret = TRUE;
exitus:
    if (lpvBits != NULL)
        free(lpvBits);
    if (lpvBitsMask != NULL)
        free(lpvBitsMask);
    if (hDC != NULL)
        HANDLES(ReleaseDC(NULL, hDC));
    return ret;
}

void RenderSVGImages(HDC hDC, int iconSize, COLORREF bkColor, const CSVGIcon* svgIcons, int svgIconsCount)
{
    NSVGrasterizer* rast = nsvgCreateRasterizer();
    // JRYFIXME: temporarily reading from file, switch to shared storage with toolbars
    for (int i = 0; i < svgIconsCount; i++)
        if (svgIcons[i].SVGName != NULL)
            RenderSVGImage(rast, hDC, svgIcons[i].ImageIndex * iconSize, 0, svgIcons[i].SVGName, iconSize, bkColor, TRUE);

    nsvgDeleteRasterizer(rast);
}

//****************************************************************************
//
// CreateToolbarBitmaps
//
// Extracts bitmap from resID, copies it to a new bitmap that is
// color compatible with the screen. Then appends
// the bundled stock icons to this bitmap. Reads transparent color.
// bkColorForAlpha specifies the color that will show through the transparent part of icons (WinXP)
//

BOOL CreateToolbarBitmaps(HINSTANCE hInstance, int resID, COLORREF transparent, COLORREF bkColorForAlpha,
                          HBITMAP& hMaskBitmap, HBITMAP& hGrayBitmap, HBITMAP& hColorBitmap, BOOL appendIcons,
                          const CSVGIcon* svgIcons, int svgIconsCount)
{
    CALL_STACK_MESSAGE5("CreateToolbarBitmaps(%p, %d, %x, %x, , , )", hInstance, resID, transparent, bkColorForAlpha);
    BOOL ret = FALSE;
    HDC hDC = NULL;
    HBITMAP hOldSrcBitmap = NULL;
    HBITMAP hOldTgtBitmap = NULL;
    HDC hTgtMemDC = NULL;
    HDC hSrcMemDC = NULL;
    hMaskBitmap = NULL;
    hGrayBitmap = NULL;
    hColorBitmap = NULL;

    int iconSize = GetIconSizeForSystemDPI(ICONSIZE_16); // small icon size
    int iconCount = 0;

    // Windows XP and newer use transparent icons; because we display them using a mask
    // to this temporary bitmap, we ensure that under the transparent part there is
    // gray color from the toolbar and not our purple masking color
    HBITMAP hTmpBitmap = NULL;
    HDC hTmpMemDC = NULL;
    HBITMAP hOldTmpBitmap = NULL;

    // load source bitmap
    HBITMAP hSource;
    if (resID == IDB_TOOLBAR_256) // dirty hack, should detect by resource type (RCDATA), or by PNG signature
        hSource = LoadPNGBitmap(hInstance, MAKEINTRESOURCEW(resID), 0);
    else
        hSource = HANDLES(LoadBitmap(hInstance, MAKEINTRESOURCE(resID)));
    if (hSource == NULL)
    {
        TRACE_E("LoadBitmap failed on redID " << resID);
        goto exitus;
    }

    hDC = HANDLES(GetDC(NULL));
    // get bitmap dimensions
    BITMAPINFO bi;
    memset(&bi, 0, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biBitCount = 0; // we don't want a palette
    if (!GetDIBits(hDC,
                   hSource,
                   0, 0,
                   NULL,
                   &bi,
                   DIB_RGB_COLORS))
    {
        TRACE_E("GetDIBits failed");
        goto exitus;
    }

    int tbbe_BMPCOUNT;
    int i;
    tbbe_BMPCOUNT = 0;
    if (appendIcons)
    {
        for (i = 0; i < TBBE_TERMINATOR; i++)
            if (MainToolBarButtons[i].Icon != MainToolBarIcon::Strip)
                tbbe_BMPCOUNT++;
    }

    // prepare new bitmap that will fit hSource and icons from DLL
    // extend length for icons from DLL
    iconCount = bi.bmiHeader.biWidth / 16 + tbbe_BMPCOUNT;

    //  hColorBitmap = HANDLES(CreateBitmap(width, height, bh.bV4Planes, bh.bV4BitCount, NULL));
    //because CreateBitmap() is suitable only for creating B&W bitmaps (see MSDN)
    //we are switching from sal 2.5b7 to fast CreateCompatibleBitmap()
    hColorBitmap = HANDLES(CreateCompatibleBitmap(hDC, iconSize * iconCount, iconSize));

    hTgtMemDC = HANDLES(CreateCompatibleDC(NULL));
    hSrcMemDC = HANDLES(CreateCompatibleDC(NULL));
    hOldTgtBitmap = (HBITMAP)SelectObject(hTgtMemDC, hColorBitmap);
    hOldSrcBitmap = (HBITMAP)SelectObject(hSrcMemDC, hSource);

    // for transferring icons (including transparent ones)
    hTmpBitmap = HANDLES(CreateBitmap(iconSize, iconSize, 1, 1, NULL));
    hTmpMemDC = HANDLES(CreateCompatibleDC(NULL));
    hOldTmpBitmap = (HBITMAP)SelectObject(hTmpMemDC, hTmpBitmap);

    // transfer original bitmap to new bitmap
    if (!StretchBlt(hTgtMemDC, 0, 0, (iconCount - tbbe_BMPCOUNT) * iconSize, iconSize,
                    hSrcMemDC, 0, 0, bi.bmiHeader.biWidth, bi.bmiHeader.biHeight,
                    SRCCOPY))
    {
        TRACE_E("BitBlt failed");
        goto exitus;
    }

    // discard source bitmap
    SelectObject(hSrcMemDC, hOldSrcBitmap);
    hOldSrcBitmap = NULL;

    // if we have SVG version, use it
    if (svgIcons != NULL)
    {
        RenderSVGImages(hTgtMemDC, iconSize, bkColorForAlpha, svgIcons, svgIconsCount);
    }

    // use for BitBlt hTmpMemDC->hTgtMemDC
    //SetBkColor(hTgtMemDC, transparent);
    //SetTextColor(hTgtMemDC, bkColorForAlpha);

    if (appendIcons)
    {
        // The appended slots start with undefined content (CreateCompatibleBitmap). Make them
        // transparent first, so a stock icon that cannot be loaded leaves an empty button
        // face, not a black square.
        {
            RECT appended = {(iconCount - tbbe_BMPCOUNT) * iconSize, 0, iconCount * iconSize, iconSize};
            HBRUSH transparentBrush = HANDLES(CreateSolidBrush(transparent));
            FillRect(hTgtMemDC, &appended, transparentBrush);
            HANDLES(DeleteObject(transparentBrush));
        }

        // the bundled stock icons (common/ui/StockIcons.h)
        HICON hIcon;
        for (i = 0; i < TBBE_TERMINATOR; i++)
        {
            // the bundled icon it stands for (common/ui/MainToolBarButtons.h, shared with Qt)
            StockIcon stockIcon;
            if (!MainToolBarStockIcon(MainToolBarButtons[i].Icon, stockIcon))
                continue;
            hIcon = SalLoadStockIcon(stockIcon, iconSize);
            if (hIcon == NULL)
            {
                TRACE_E("LoadImage failed on " << StockIconFileName(stockIcon));
                continue;
            }

            // prepare background for icons with alpha channel under WinXP
            DrawIconEx(hTmpMemDC, 0, 0, hIcon, iconSize, iconSize, 0, 0, DI_MASK);

            // use for BitBlt hTmpMemDC->hTgtMemDC
            SetBkColor(hTgtMemDC, transparent);
            SetTextColor(hTgtMemDC, bkColorForAlpha);
            BitBlt(hTgtMemDC, iconSize * MainToolBarButtons[i].ImageIndex, 0, iconSize, iconSize,
                   hTmpMemDC, 0, 0,
                   SRCCOPY);

            if (!DrawIconEx(hTgtMemDC, iconSize * MainToolBarButtons[i].ImageIndex, 0, hIcon,
                            iconSize, iconSize, 0, 0, DI_NORMAL))
            {
                HANDLES(DestroyIcon(hIcon));
                TRACE_E("DrawIconEx failed on " << StockIconFileName(stockIcon));
                continue;
            }
            else
            {
                /*
        // --- crazy patch BEGIN
        // John: under W2K, DrawIconEx with DI_NORMAL parameter didn't work for icon 21 (Documents)
        // for unknown reason it saturated transparent space and thus changed the 'transparent' color
        SetBkColor(hTgtMemDC, RGB(0, 0, 0));
        SetTextColor(hTgtMemDC, RGB(255, 255, 255));
        BitBlt(hTgtMemDC, ICON16_CX * MainToolBarButtons[i].ImageIndex, 0, ICON16_CX, ICON16_CX,
               hTmpMemDC, 0, 0,
               SRCAND);
        SetBkColor(hTgtMemDC, RGB(255, 0, 255));
        SetTextColor(hTgtMemDC, RGB(0, 0, 0));
        BitBlt(hTgtMemDC, ICON16_CX * MainToolBarButtons[i].ImageIndex, 0, ICON16_CX, ICON16_CX,
               hTmpMemDC, 0, 0,
               SRCPAINT);
        // --- crazy patch END
        */
                HANDLES(DestroyIcon(hIcon));
            }
        }
    }

    ret = TRUE;
exitus:
    if (hOldSrcBitmap != NULL)
        SelectObject(hSrcMemDC, hOldSrcBitmap);
    if (hOldTgtBitmap != NULL)
        SelectObject(hTgtMemDC, hOldTgtBitmap);
    if (hSrcMemDC != NULL)
        HANDLES(DeleteDC(hSrcMemDC));
    if (hTgtMemDC != NULL)
        HANDLES(DeleteDC(hTgtMemDC));
    if (hSource != NULL)
        HANDLES(DeleteObject(hSource));
    if (hDC != NULL)
        HANDLES(ReleaseDC(NULL, hDC));

    if (hOldTmpBitmap != NULL)
        SelectObject(hTmpMemDC, hOldTmpBitmap);
    if (hTmpBitmap != NULL)
        HANDLES(DeleteObject(hTmpBitmap));
    if (hTmpMemDC != NULL)
        HANDLES(DeleteDC(hTmpMemDC));

    if (ret)
    {
        ret = CreateGrayscaleAndMaskBitmaps_tmp(hColorBitmap, transparent, bkColorForAlpha, hGrayBitmap, hMaskBitmap);
        if (!ret)
        {
            HANDLES(DeleteObject(hColorBitmap));
            hColorBitmap = NULL;
        }
    }

    return ret;
}

//****************************************************************************
//
// PrepareToolTipText
//
// Searches buff for first occurrence of '\t' character. If the stripHotKey variable
// is set, inserts terminator in its place and returns. Otherwise inserts
// space in its place, shifts the rest one character to the right and adds brackets.
//

BOOL PrepareToolTipText(std::wstring& text, BOOL stripHotKey) noexcept
{
    CALL_STACK_MESSAGE2("PrepareToolTipText(, %d)", stripHotKey);
    try
    {
        text = ToolTipFromResource(text, stripHotKey != FALSE); // common/ui/AccessibleSpec.h, shared with Qt
        return TRUE;
    }
    catch (const std::bad_alloc&)
    {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
    }
    catch (const std::length_error&)
    {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
    }
    return FALSE;
}

BOOL PrepareToolTipTextForAbiBuffer(wchar_t* buffer, size_t capacity,
                                    BOOL stripHotKey) noexcept
{
    if (buffer == NULL || capacity == 0)
        return FALSE;
    const size_t length = wcsnlen(buffer, capacity);
    if (length == capacity)
        return FALSE;
    try
    {
        std::wstring text(buffer, length);
        if (!PrepareToolTipText(text, stripHotKey) || text.size() >= capacity)
            return FALSE;
        wmemcpy(buffer, text.c_str(), text.size() + 1);
        return TRUE;
    }
    catch (const std::bad_alloc&)
    {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
    }
    catch (const std::length_error&)
    {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
    }
    return FALSE;
}

//*****************************************************************************
//
// CMainToolBar
//

CMainToolBar::CMainToolBar(HWND hNotifyWindow, CMainToolBarType type, CObjectOrigin origin)
    : CToolBar(hNotifyWindow, origin)
{
    CALL_STACK_MESSAGE_NONE
    Type = type;
}

BOOL CMainToolBar::FillTII(int tbbeIndex, TLBI_ITEM_INFO2* tii, BOOL fillName)
{
    CALL_STACK_MESSAGE3("CMainToolBar::FillTII(%d, , %d)", tbbeIndex, fillName);
    if (tbbeIndex < -1 || tbbeIndex >= TBBE_TERMINATOR)
    {
        TRACE_E("tbbeIndex = " << tbbeIndex);
        return FALSE;
    }
    if (tbbeIndex != -1 && MainToolBarButtons[tbbeIndex].ImageIndex == 0xFFFF)
    {
        // old item that was removed in this version
        return FALSE;
    }

    if (tbbeIndex == -1 || tbbeIndex >= TBBE_TERMINATOR)
    {
        tii->Mask = TLBI_MASK_STYLE;
        tii->Style = TLBI_STYLE_SEPARATOR;
    }
    else
    {
        if (Type == mtbtLeft && tbbeIndex == TBBE_CHANGE_DRIVE_R)
            tbbeIndex = TBBE_CHANGE_DRIVE_L;
        if (Type == mtbtRight && tbbeIndex == TBBE_CHANGE_DRIVE_L)
            tbbeIndex = TBBE_CHANGE_DRIVE_R;
        tii->Mask = TLBI_MASK_STYLE | TLBI_MASK_ID |
                    TLBI_MASK_ENABLER | TLBI_MASK_CUSTOMDATA;
        tii->Style = 0;
        tii->CustomData = tbbeIndex;
        tii->Mask |= TLBI_MASK_IMAGEINDEX;
        tii->ImageIndex = MainToolBarButtons[tbbeIndex].ImageIndex;

        if (MainToolBarButtons[tbbeIndex].DropDown)
            tii->Style |= TLBI_STYLE_SEPARATEDROPDOWN;
        if (MainToolBarButtons[tbbeIndex].WholeDropDown)
            tii->Style |= TLBI_STYLE_WHOLEDROPDOWN | TLBI_STYLE_DROPDOWN;
        if (MainToolBarButtons[tbbeIndex].Check)
            tii->Style |= TLBI_STYLE_RADIO;
        switch (Type)
        {
        case mtbtMiddle:
        case mtbtTop:
        {
            tii->ID = ToolBarButtonData(tbbeIndex).ID;
            tii->Enabler = ToolBarButtonData(tbbeIndex).Enabler;
            break;
        }

        case mtbtLeft:
        {
            tii->ID = ToolBarButtonData(tbbeIndex).LeftID;
            tii->Enabler = ToolBarButtonData(tbbeIndex).LeftEnabler;
            break;
        }

        case mtbtRight:
        {
            tii->ID = ToolBarButtonData(tbbeIndex).RightID;
            tii->Enabler = ToolBarButtonData(tbbeIndex).RightEnabler;
            break;
        }
        }
        if (fillName)
        {
            if (tii->Name == NULL || tii->NameLen <= 0)
                return FALSE;
            std::wstring name = LoadStrOwned(
                MainToolBarButtons[tbbeIndex].ToolTipResID);
            if (!PrepareToolTipText(name, TRUE) ||
                name.size() >= static_cast<size_t>(tii->NameLen))
                return FALSE;
            wmemcpy(tii->Name, name.c_str(), name.size() + 1);
        }
    }
    return TRUE;
}

BOOL CMainToolBar::Load(const wchar_t* data)
{
    CALL_STACK_MESSAGE2("CMainToolBar::Load(%ls)", data);
    std::wstring tmp = data != NULL ? data : L"";

    RemoveAllItems();
    // tmp is wchar_t[5000]; strtok walked it as bytes. wcstok_s also drops
    // strtok's hidden global state, which this loop was relying on across two call sites.
    wchar_t* tokCtx = NULL;
    wchar_t* p = wcstok_s(tmp.data(), L",", &tokCtx);
    while (p != NULL)
    {
        wchar_t* end = nullptr;
        errno = 0;
        const auto parsed = wcstoll(p, &end, 10);
        const bool converted = end != p;
        while (end && iswspace(*end)) ++end;
        const int tbbeIndex = converted && *end == L'\0' && errno != ERANGE &&
                                     parsed >= -1 && parsed < TBBE_TERMINATOR
                                 ? static_cast<int>(parsed) : TBBE_TERMINATOR;
        if (tbbeIndex >= -1 && tbbeIndex < TBBE_TERMINATOR)
        {
            TLBI_ITEM_INFO2 tii;
            if (FillTII(tbbeIndex, &tii, FALSE))
            {
                if (!InsertItem2(0xFFFFFFFF, TRUE, &tii))
                    return FALSE;
            }
            else
            {
                TRACE_I("CMainToolBar::Load skipping tbbeIndex=" << tbbeIndex);
            }
            p = wcstok_s(NULL, L",", &tokCtx);
        }
        else
        {
            TRACE_I("CMainToolBar::Load skipping tbbeIndex=" << tbbeIndex);
            p = wcstok_s(NULL, L",", &tokCtx);
        }
    }
    return TRUE;
}

BOOL CMainToolBar::Save(std::wstring& data)
{
    CALL_STACK_MESSAGE1("CMainToolBar::Save()");
    TLBI_ITEM_INFO2 tii;
    int count = GetItemCount();
    int tbbeIndex;
    data.clear();
    int i;
    for (i = 0; i < count; i++)
    {
        tii.Mask = TLBI_MASK_STYLE | TLBI_MASK_CUSTOMDATA;
        GetItemInfo2(i, TRUE, &tii);
        if (tii.Style == TLBI_STYLE_SEPARATOR)
            tbbeIndex = -1;
        else
            tbbeIndex = tii.CustomData;
        data += std::to_wstring(tbbeIndex);
        if (i < count - 1)
            data.push_back(L',');
    }
    return TRUE;
}

int CMainToolBar::AccessibleItem(int index) const
{
    int found = -1;
    for (int i = 0; i < Items.Count; i++)
    {
        ItemFacts facts;
        if (GetItemFacts(i, facts) && !facts.separator && (int)facts.customData < TBBE_TERMINATOR && ++found == index)
            return i;
    }
    return -1;
}

SalAccessibleNode CMainToolBar::AccessibleSelf() const
{
    // the top bar, or the middle one between the panels
    return AccessibleSurface(SalAccessibleRole::ToolBar, LoadStrW(Type == mtbtMiddle ? IDS_ACC_MIDDLETOOLBAR : IDS_ACC_TOPTOOLBAR),
                             SalAccessibleClientRect(HWindow));
}

int CMainToolBar::AccessibleChildCount() const
{
    int count = 0;
    while (AccessibleItem(count) != -1)
        count++;
    return count;
}

SalAccessibleNode CMainToolBar::AccessibleChild(int index) const
{
    ItemFacts facts;
    if (!GetItemFacts(AccessibleItem(index), facts))
        return SalAccessibleNode();
    // the tooltip's text (common/ui/AccessibleSpec.h): "Name (Shortcut)"
    const std::wstring tooltip = ToolTipFromResource(LoadStrW(MainToolBarButtons[facts.customData].ToolTipResID), false);
    SalAccessibleNode node = AccessibleTooltipButton(tooltip, std::wstring(), LoadStrW(IDS_ACC_PRESS), facts.rect);
    node.state.unavailable = facts.grayed;
    return node;
}

bool CMainToolBar::AccessibleDoDefaultAction(int index)
{
    // what a click does: the button's command, unless it is greyed
    ItemFacts facts;
    if (!GetItemFacts(AccessibleItem(index), facts) || facts.grayed || facts.id == 0)
        return false;
    PostMessage(HNotifyWindow, WM_COMMAND, MAKEWPARAM(facts.id, 0), (LPARAM)HWindow);
    return true;
}

LRESULT CMainToolBar::WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    if (Type == mtbtTop || Type == mtbtMiddle)
    {
        if (uMsg == WM_GETOBJECT)
        {
            LRESULT accessible = 0;
            if (SalAccessibleGetObject(HWindow, wParam, lParam, this, accessible))
                return accessible;
        }
        else if (uMsg == WM_NCDESTROY)
        {
            SalAccessibleWindowGone(HWindow);
        }
    }
    return CToolBar::WindowProc(uMsg, wParam, lParam);
}

void CMainToolBar::OnGetToolTip(LPARAM lParam)
{
    CALL_STACK_MESSAGE2("CMainToolBar::OnGetToolTip(0x%IX)", lParam);
    TOOLBAR_TOOLTIP* tt = (TOOLBAR_TOOLTIP*)lParam;
    int tbbeIndex = tt->CustomData;
    if (tbbeIndex >= 0 && tbbeIndex < TBBE_TERMINATOR)
    {
        SalStrCopy(tt->Buffer, LoadStrW(MainToolBarButtons[tbbeIndex].ToolTipResID));
        if (tbbeIndex == TBBE_CLIPBOARD_PASTE)
        {
            CFilesWindow* activePanel = MainWindow != NULL ? MainWindow->GetActivePanel() : NULL;
            BOOL activePanelIsDisk = (activePanel != NULL && activePanel->Is(ptDisk));
            if (EnablerPastePath &&
                (!activePanelIsDisk || !EnablerPasteFiles) && // PasteFiles has priority
                !EnablerPasteFilesToArcOrFS)                  // PasteFilesToArcOrFS has priority
            {
                wchar_t tail[50];
                tail[0] = 0;
                wchar_t* p = wcsrchr(tt->Buffer, L'\t');
                if (p != NULL)
                    wcscpy(tail, p);
                else
                    p = tt->Buffer + wcslen(tt->Buffer);
                // whole chain wide: buffer, formatter, format string and LoadStr
                swprintf(p, 100, L" (%ls)%ls", LoadStrW(IDS_PASTE_CHANGE_DIRECTORY), tail);
            }
        }
        if (MainWindow && MainWindow->HWindow == HNotifyWindow)
        {
            auto& host = sally::commands::MainActions(*MainWindow);
            const auto id = host.ActionForCommand(tt->ID);
            if (!id.empty())
            {
                std::wstring text(tt->Buffer);
                text.resize(text.find(L'\t') == std::wstring::npos ? text.size() : text.find(L'\t'));
                const auto keys = host.ShortcutText(id, host.ShortcutContext());
                if (!keys.empty()) text += L"\t" + keys;
                lstrcpynW(tt->Buffer, text.c_str(), TOOLTIP_TEXT_MAX); // frozen tooltip ABI
            }
        }
        PrepareToolTipTextForAbiBuffer(tt->Buffer, TOOLTIP_TEXT_MAX, FALSE);
    }
}

BOOL CMainToolBar::OnEnumButton(LPARAM lParam)
{
    CALL_STACK_MESSAGE2("CMainToolBar::OnEnumButton(0x%IX)", lParam);
    TLBI_ITEM_INFO2* tii = (TLBI_ITEM_INFO2*)lParam;
    DWORD tbbeIndex;
    switch (Type)
    {
    case mtbtMiddle:
    case mtbtTop:
        tbbeIndex = TopToolBarButtons[tii->Index];
        break;
    case mtbtLeft:
        tbbeIndex = LeftToolBarButtons[tii->Index];
        break;
    case mtbtRight:
        tbbeIndex = RightToolBarButtons[tii->Index];
        break;
    }
    if (tbbeIndex == TBBE_TERMINATOR)
        return FALSE; // all buttons have already been provided
    FillTII(tbbeIndex, tii, TRUE);
    return TRUE;
}

void CMainToolBar::OnReset()
{
    CALL_STACK_MESSAGE1("CMainToolBar::OnReset()");
    const wchar_t* defStr = NULL;
    switch (Type)
    {
    case mtbtTop:
        defStr = DefTopToolBar;
        break;
    case mtbtMiddle:
        defStr = DefMiddleToolBar;
        break;
    case mtbtLeft:
        defStr = DefLeftToolBar;
        break;
    case mtbtRight:
        defStr = DefRightToolBar;
        break;
    }
    if (defStr != NULL)
        Load(defStr);
}

void CMainToolBar::SetType(CMainToolBarType type)
{
    CALL_STACK_MESSAGE_NONE
    Type = type;
}

//*****************************************************************************
//
// CBottomToolBar
//

#define BOTTOMTB_TEXT_MAX BottomBarLabelMax // maximum string length for one key (common/ui/BottomBarSpec.h)

namespace
{
std::wstring BottomHintDisplayText(const std::wstring& label)
{
    return sally::commands::DisplayActionText(label);
}
}
struct CBottomTBData
{
    DWORD Index;
    std::wstring Text;
};

CBottomTBData BottomTBData[btbsCount][12] =
    {
        // btbdNormal
        {
            {NIB3(TBBE_HELP_CONTENTS)}, // F1
            {TBBE_QUICK_RENAME},        // F2
            {TBBE_VIEW},                // F3
            {TBBE_EDIT},                // F4
            {TBBE_COPY},                // F5
            {TBBE_MOVE},                // F6
            {TBBE_CREATE_DIR},          // F7
            {TBBE_DELETE},              // F8
            {TBBE_USER_MENU},           // F9
            {TBBE_MENU},                // F10
            {NIB3(TBBE_CONNECT_NET)},   // F11
            {TBBE_DISCONNECT_NET},      // F12
        },
        // btbdAlt,
        {
            {TBBE_CHANGE_DRIVE_L}, // F1
            {TBBE_CHANGE_DRIVE_R}, // F2
            {TBBE_ALTVIEW},        // F3
            {TBBE_EXIT},           // F4
            {TBBE_PACK},           // F5
            {TBBE_UNPACK},         // F6
            {TBBE_FIND_FILE},      // F7
            {TBBE_TERMINATOR},     // F8
            {TBBE_UNPACK},         // F9
            {TBBE_OCCUPIEDSPACE},  // F10
            {TBBE_FILEHISTORY},    // F11
            {TBBE_DIRHISTORY},     // F12
        },
        // btbdCtrl
        {
            {TBBE_DRIVE_INFO},  // F1
            {TBBE_CHANGE_ATTR}, // F2
            {TBBE_SORT_NAME},   // F3
            {TBBE_SORT_EXT},    // F4
            {TBBE_SORT_DATE},   // F5
            {TBBE_SORT_SIZE},   // F6
            {TBBE_CHANGE_CASE}, // F7
            {TBBE_TERMINATOR},  // F8
            {TBBE_REFRESH},     // F9
            {TBBE_COMPARE_DIR}, // F10
            {TBBE_ZOOM_PANEL},  // F11
            {TBBE_FILTER},      // F12
        },
        // btbdShift
        {
            {NIB3(TBBE_HELP_CONTEXT)}, // F1
            {TBBE_TERMINATOR},         // F2
            {NIB3(TBBE_OPEN_ACTIVE)},  // F3
            {TBBE_EDITNEW},            // F4
            {TBBE_TERMINATOR},         // F5
            {TBBE_TERMINATOR},         // F6
            {TBBE_CHANGEDIR},          // F7
            {TBBE_DELETE},             // F8
            {TBBE_HOTPATHS},           // F9
            {TBBE_CONTEXTMENU},        // F10
            {TBBE_TERMINATOR},         // F11
            {TBBE_TERMINATOR},         // F12
        },
        // btbdCtrlShift
        {
            {TBBE_TERMINATOR},    // F1
            {TBBE_TERMINATOR},    // F2
            {TBBE_VIEWWITH},      // F3
            {TBBE_EDITWITH},      // F4
            {TBBE_SAVESELECTION}, // F5
            {TBBE_LOADSELECTION}, // F6
            {TBBE_TERMINATOR},    // F7
            {TBBE_TERMINATOR},    // F8
            {TBBE_SHARES},        // F9
            {TBBE_CALCDIRSIZES},  // F10
            {TBBE_FULLSCREEN},    // F11
            {TBBE_TERMINATOR},    // F12
        },
        // btbsAltShift,
        {
            {TBBE_TERMINATOR}, // F1
            {TBBE_TERMINATOR}, // F2
            {TBBE_TERMINATOR}, // F3
            {TBBE_TERMINATOR}, // F4
            {TBBE_TERMINATOR}, // F5
            {TBBE_TERMINATOR}, // F6
            {TBBE_TERMINATOR}, // F7
            {TBBE_TERMINATOR}, // F8
            {TBBE_TERMINATOR}, // F9
            {TBBE_DIRMENU},    // F10
            {TBBE_TERMINATOR}, // F11
            {TBBE_TERMINATOR}, // F12
        },
        // btbsMenu,
        {
            {NIB3(TBBE_HELP_CONTENTS)}, // F1
            {TBBE_TERMINATOR},          // F2
            {TBBE_TERMINATOR},          // F3
            {TBBE_TERMINATOR},          // F4
            {TBBE_TERMINATOR},          // F5
            {TBBE_TERMINATOR},          // F6
            {TBBE_TERMINATOR},          // F7
            {TBBE_TERMINATOR},          // F8
            {TBBE_TERMINATOR},          // F9
            {TBBE_MENU},                // F10
            {TBBE_TERMINATOR},          // F11
            {TBBE_TERMINATOR},          // F12
        },
        // Configurable Ctrl+Alt rows have no legacy defaults or resource captions.
        {{TBBE_TERMINATOR}, {TBBE_TERMINATOR}, {TBBE_TERMINATOR}, {TBBE_TERMINATOR}, {TBBE_TERMINATOR}, {TBBE_TERMINATOR}, {TBBE_TERMINATOR}, {TBBE_TERMINATOR}, {TBBE_TERMINATOR}, {TBBE_TERMINATOR}, {TBBE_TERMINATOR}, {TBBE_TERMINATOR}},
        {{TBBE_TERMINATOR}, {TBBE_TERMINATOR}, {TBBE_TERMINATOR}, {TBBE_TERMINATOR}, {TBBE_TERMINATOR}, {TBBE_TERMINATOR}, {TBBE_TERMINATOR}, {TBBE_TERMINATOR}, {TBBE_TERMINATOR}, {TBBE_TERMINATOR}, {TBBE_TERMINATOR}, {TBBE_TERMINATOR}},
};

CBottomToolBar::CBottomToolBar(HWND hNotifyWindow, CObjectOrigin origin)
    : CToolBar(hNotifyWindow, origin)
{
    CALL_STACK_MESSAGE_NONE
    State = btbsCount;
    Padding.ButtonIconText = 1; // pull text close to icon
    Padding.IconLeft = BottomBarIconLeft;   // space before icon (common/ui/BottomBarSpec.h)
    Padding.TextRight = BottomBarTextRight; // space after text
#if SALLY_BOTTOMBAR_BOLD_LABELS
    UseBoldFont = TRUE;         // bold labels (opt-in; see SALLY_BOTTOMBAR_BOLD_LABELS)
#endif
}

// Fills the 'Text' variable in the BottomTBData array, which is read from resources.
// 'state' indicates the row in the BottomTBData array and 'textResID' denotes the string resource with texts.
// Texts for individual keys are separated by ',' character.
BOOL CBottomToolBar::InitDataResRow(CBottomTBStateEnum state, int textResID)
{
    CALL_STACK_MESSAGE2("CBottomToolBar::InitDataResRow(, %d)", textResID);
    std::vector<std::wstring> labels;
    if (!BottomBarLabels(LoadStrW(textResID), (std::numeric_limits<int>::max)(), labels))
    {
        TRACE_E("Bottom Toolbar resource does not contain exactly 12 items: " << textResID);
        return FALSE;
    }
    for (int index = 0; index < 12; ++index)
    {
        auto& item = BottomTBData[state][index];
        if (state <= btbsMenu)
            item.Index = BottomBarKeyButtons[state][index];
        item.Text = item.Index == TBBE_TERMINATOR ? std::wstring{} : labels[static_cast<size_t>(index)];
    }
    return TRUE;
}

CBottomTBStateEnum BottomTBStates[btbsMenu + 1] = {btbsNormal, btbsAlt, btbsCtrl, btbsShift, btbsCtrlShift, btbsAltShift, btbsMenu};

BOOL CBottomToolBar::InitDataFromResources()
{
    CALL_STACK_MESSAGE1("CBottomToolBar::InitDataFromResources()");
    int res[btbsMenu + 1] = {IDS_BTBTEXTS, IDS_BTBTEXTS_A, IDS_BTBTEXTS_C, IDS_BTBTEXTS_S, IDS_BTBTEXTS_CS, IDS_BTBTEXTS_AS, IDS_BTBTEXTS_MENU};
    int i;
    for (i = 0; i <= btbsMenu; i++)
    {
        if (!InitDataResRow(BottomTBStates[i], res[i]))
            return FALSE;
    }
    return TRUE;
}

void CBottomToolBar::SetFont()
{
    CToolBar::SetFont();
    // Leave a real gap between the key cap and its label. It was 1px ("pull text close
    // to icon"), which renders as "F1Help"; the reference build clearly separates the two.
    Padding.ButtonIconText = (WORD)BottomBarLabelGap(FontHeight); // common/ui/BottomBarSpec.h
    SetMaxItemWidths();
}

BOOL CBottomToolBar::SetMaxItemWidths()
{
    CALL_STACK_MESSAGE1("CBottomToolBar::SetMaxItemWidths()");
    if (HWindow == NULL || Items.Count == 0)
        return TRUE;
    HFONT hOldFont = (HFONT)SelectObject(CacheBitmap->HMemDC, HFont);
    int i;
    for (i = 0; i < 12; i++)
    {
        int maxWidth = 0;
        int j;
        for (j = 0; j < btbsCount; j++)
        {
            const wchar_t* text = BottomTBData[j][i].Text.c_str();
            int textLen = static_cast<int>(BottomTBData[j][i].Text.size());

            RECT r;
            r.left = 0;
            r.top = 0;
            r.right = 0;
            r.bottom = 0;
            DrawTextW(CacheBitmap->HMemDC, text, textLen,
                     &r, DT_NOCLIP | DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_CALCRECT);
            if (r.right > maxWidth)
                maxWidth = r.right;
        }
        RECT current{};
        DrawTextW(CacheBitmap->HMemDC, HintTexts[i].c_str(), static_cast<int>(HintTexts[i].size()),
                  &current, DT_NOCLIP | DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_CALCRECT);
        if (current.right > maxWidth) maxWidth = current.right;
        // The cap is now font-sized, so use the real image width and the gap above
        // instead of the old hard-coded 17px glyph and 1px separator.
        maxWidth = (std::min)(0xffff, BottomBarItemWidth(ImageWidth, Padding.ButtonIconText, maxWidth));
        TLBI_ITEM_INFO2 tii;
        tii.Mask = TLBI_MASK_WIDTH;
        tii.Width = static_cast<WORD>(maxWidth);
        if (!SetItemInfo2(i, TRUE, &tii))
        {
            if (hOldFont != NULL)
                SelectObject(CacheBitmap->HMemDC, hOldFont);
            return FALSE;
        }
    }
    if (hOldFont != NULL)
        SelectObject(CacheBitmap->HMemDC, hOldFont);
    return TRUE;
}

BOOL CBottomToolBar::CreateWnd(HWND hParent)
{
    CALL_STACK_MESSAGE1("CBottomToolBar::CreateWnd()");
    if (!CToolBar::CreateWnd(hParent))
        return FALSE;

    RemoveAllItems();
    SetStyle(TLB_STYLE_IMAGE | TLB_STYLE_TEXT);
    int i;
    for (i = 0; i < 12; i++)
    {
        TLBI_ITEM_INFO2 tii;
        tii.Mask = TLBI_MASK_STYLE | TLBI_MASK_IMAGEINDEX | TLBI_MASK_WIDTH;
        tii.Style = TLBI_STYLE_SHOWTEXT | TLBI_STYLE_FIXEDWIDTH | TLBI_STYLE_NOPREFIX;
        tii.ImageIndex = i;
        tii.Width = 60;
        if (!InsertItem2(i, TRUE, &tii))
            return FALSE;
    }
    SetMaxItemWidths();
    return TRUE;
}

BOOL CBottomToolBar::SetState(CBottomTBStateEnum state)
{
    CALL_STACK_MESSAGE1("CBottomToolBar::SetState()");
    if (GetCapture() == HWindow && DownIndex >= 0) return TRUE; // retain the pressed identity until mouse-up
    auto* host = MainWindow && MainWindow->HWindow == HNotifyWindow ? &sally::commands::MainActions(*MainWindow) : nullptr;
    const auto generation = host ? host->Generation() : nullptr;
    const auto context = host ? host->ShortcutContext() : std::wstring{};
    if (State == state && HintGeneration == generation && HintContext == context)
        return TRUE;
    if (Items.Count != 12)
    {
        TRACE_E("Items.Count != 12");
        return FALSE;
    }
    BOOL empty = state < btbsNormal || state >= btbsCount;
    const unsigned modifiers[] = {0, sally::commands::Alt, sally::commands::Control, sally::commands::Shift,
        sally::commands::Control | sally::commands::Shift, sally::commands::Alt | sally::commands::Shift, 0,
        sally::commands::Control | sally::commands::Alt, sally::commands::Control | sally::commands::Alt | sally::commands::Shift};
    int i;
    for (i = 0; i < 12; i++)
    {
        TLBI_ITEM_INFO2 tii;
        tii.Mask = TLBI_MASK_TEXT | TLBI_MASK_TEXTLEN | TLBI_MASK_ID | TLBI_MASK_ENABLER |
                   TLBI_MASK_STATE | TLBI_MASK_CUSTOMDATA;
        tii.State = 0; // enable command - UpdateItemsState() will be called, which disables what is needed
        const int btIndex = empty ? TBBE_TERMINATOR : BottomTBData[state][i].Index;
        tii.CustomData = btIndex;
        tii.ID = 0;
        tii.Enabler = NULL;
        ActionIds[i].clear();
        HintTexts[i] = empty ? std::wstring{} : BottomTBData[state][i].Text;
        if (!empty && btIndex != TBBE_TERMINATOR)
        {
            tii.ID = ToolBarButtonData(btIndex).ID;
            tii.Enabler = ToolBarButtonData(btIndex).Enabler;
        }
        // Native menu navigation has priority. Ordinary rows use exactly the
        // keyboard resolver, including explicit suppression and plugin actions.
        if (!empty && state != btbsMenu && generation && generation->Bindings)
        {
            const auto resolved = generation->Bindings->Resolve(generation->Catalogue->Graph(), context,
                {static_cast<std::uint16_t>(VK_F1 + i), static_cast<std::uint16_t>(modifiers[state])});
            if (resolved.Kind == sally::commands::ResolutionKind::Suppressed)
            {
                tii.ID = 0;
                tii.Enabler = NULL;
                HintTexts[i].clear();
            }
            else if (resolved.Kind == sally::commands::ResolutionKind::Resolved)
            {
                ActionIds[i] = resolved.ActionId;
                const auto action = generation->Catalogue->Find(resolved.ActionId);
                // Prefer the existing short localized caption wherever this
                // action already has one, even after moving it to another F key.
                HintTexts[i].clear();
                for (int row = 0; row < btbsMenu && HintTexts[i].empty(); ++row)
                    for (int key = 0; key < 12 && HintTexts[i].empty(); ++key)
                    {
                        const auto& candidate = BottomTBData[row][key];
                        if (candidate.Index != TBBE_TERMINATOR &&
                            host->ActionForCommand(ToolBarButtonData(candidate.Index).ID) == resolved.ActionId)
                            HintTexts[i] = candidate.Text;
                    }
                if (HintTexts[i].empty() && action) HintTexts[i] = BottomHintDisplayText(host->Label(*action));
                tii.ID = i + 1; // private slot marker; PostItemCommand submits the owned identity
                tii.Enabler = &ActionEnablers[i];
                tii.CustomData = TBBE_TERMINATOR;
            }
        }
        tii.Text = HintTexts[i].data();
        tii.TextLen = static_cast<int>(HintTexts[i].size());
        if (!SetItemInfo2(i, TRUE, &tii))
            return FALSE;
    }
    State = state;
    HintGeneration = generation;
    HintContext = context;
    SetMaxItemWidths();

    POINT p;
    GetCursorPos(&p);
    if (WindowFromPoint(p) == HWindow)
    {
        // ensure refresh of any tooltip
        ScreenToClient(HWindow, &p);
        SetCurrentToolTip(NULL, 0);
        PostMessage(HWindow, WM_MOUSEMOVE, 0, MAKELPARAM(p.x, p.y));
    }

    return TRUE;
}

int CBottomToolBar::AccessibleItem(int index) const
{
    int found = -1;
    for (int i = 0; i < Items.Count; i++)
    {
        ItemFacts facts;
        // a key with an action of the bindings (SetState: marked TBBE_TERMINATOR) or with a button's command
        if (GetItemFacts(i, facts) && !facts.text.empty() &&
            (i < 12 && !ActionIds[i].empty() || (int)facts.customData < TBBE_TERMINATOR) && ++found == index)
            return i;
    }
    return -1;
}

SalAccessibleNode CBottomToolBar::AccessibleSelf() const
{
    return AccessibleSurface(SalAccessibleRole::ToolBar, LoadStrW(IDS_ACC_BOTTOMTOOLBAR),
                             SalAccessibleClientRect(HWindow));
}

int CBottomToolBar::AccessibleChildCount() const
{
    int count = 0;
    while (AccessibleItem(count) != -1)
        count++;
    return count;
}

SalAccessibleNode CBottomToolBar::AccessibleChild(int index) const
{
    ItemFacts facts;
    const int item = AccessibleItem(index);
    if (!GetItemFacts(item, facts))
        return SalAccessibleNode();
    if (item < 12 && !ActionIds[item].empty())
    {
        // as its tooltip (OnGetToolTip): the action's label, its keys
        SalAccessibleNode node = AccessibleToolBarButton(facts.text, std::wstring(), LoadStrW(IDS_ACC_PRESS), facts.grayed, facts.rect);
        if (MainWindow && MainWindow->HWindow == HNotifyWindow)
        {
            auto& host = sally::commands::MainActions(*MainWindow);
            const auto generation = host.Generation();
            if (const auto action = generation ? generation->Catalogue->Find(ActionIds[item]) : nullptr)
                node.description = BottomHintDisplayText(host.Label(*action));
            node.keyboardShortcut = host.ShortcutText(ActionIds[item], HintContext);
        }
        return node;
    }
    return AccessibleToolBarButton(facts.text, LoadStrW(MainToolBarButtons[facts.customData].ToolTipResID),
                                   LoadStrW(IDS_ACC_PRESS), facts.grayed, facts.rect);
}

bool CBottomToolBar::AccessibleDoDefaultAction(int index)
{
    // what a click does: the key's command, unless it is greyed
    ItemFacts facts;
    const int item = AccessibleItem(index);
    if (!GetItemFacts(item, facts) || facts.grayed || facts.id == 0)
        return false;
    PostItemCommand(item);
    return true;
}

LRESULT CBottomToolBar::WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    if (uMsg == WM_GETOBJECT)
    {
        LRESULT accessible = 0;
        if (SalAccessibleGetObject(HWindow, wParam, lParam, this, accessible))
            return accessible;
    }
    else if (uMsg == WM_NCDESTROY)
    {
        SalAccessibleWindowGone(HWindow);
    }
    return CToolBar::WindowProc(uMsg, wParam, lParam);
}

void CBottomToolBar::PostItemCommand(int index)
{
    if (index >= 0 && index < 12 && !ActionIds[index].empty())
    {
        if (MainWindow && MainWindow->HWindow == HNotifyWindow)
            sally::commands::MainActions(*MainWindow).PostToolbarAction(ActionIds[index], HWindow);
        return;
    }
    CToolBar::PostItemCommand(index);
}

void CBottomToolBar::UpdateItemsState()
{
    if (UpdatingAvailability) return;
    UpdatingAvailability = true;
    struct Reset { bool& Flag; ~Reset() { Flag = false; } } reset{UpdatingAvailability};
    if (MainWindow && MainWindow->HWindow == HNotifyWindow)
    {
        auto& host = sally::commands::MainActions(*MainWindow);
        const auto origin = host.Capture();
        // Query may pump provider code and rebuild bindings; retain the names
        // separately, and never enable a replacement row using an old response.
        const auto ids = ActionIds;
        const auto generation = HintGeneration;
        const auto availability = host.QueryMany(ids, origin);
        if (generation == HintGeneration && generation == host.Generation() && ids == ActionIds)
            for (int i = 0; i < 12; ++i) ActionEnablers[i] = availability[i].Enabled;
        else
            for (auto& enabled : ActionEnablers) enabled = FALSE;
    }
    CToolBar::UpdateItemsState();
}

void CBottomToolBar::OnGetToolTip(LPARAM lParam)
{
    CALL_STACK_MESSAGE2("CBottomToolBar::OnGetToolTip(0x%IX)", lParam);
    TOOLBAR_TOOLTIP* tt = (TOOLBAR_TOOLTIP*)lParam;
    if (tt->Index >= 0 && tt->Index < 12 && !ActionIds[tt->Index].empty() &&
        MainWindow && MainWindow->HWindow == HNotifyWindow)
    {
        auto& host = sally::commands::MainActions(*MainWindow);
        const auto generation = host.Generation();
        const auto action = generation->Catalogue->Find(ActionIds[tt->Index]);
        std::wstring text = action ? BottomHintDisplayText(host.Label(*action)) : std::wstring{};
        const auto keys = host.ShortcutText(ActionIds[tt->Index], HintContext);
        if (!keys.empty()) text += L" (" + keys + L")";
        lstrcpynW(tt->Buffer, text.c_str(), TOOLTIP_TEXT_MAX); // frozen tooltip ABI
        return;
    }
    int tbbeIndex = tt->CustomData;
    if (tbbeIndex >= 0 && tbbeIndex < TBBE_TERMINATOR)
    {
        SalStrCopy(tt->Buffer, LoadStrW(MainToolBarButtons[tbbeIndex].ToolTipResID));
        PrepareToolTipTextForAbiBuffer(tt->Buffer, TOOLTIP_TEXT_MAX, TRUE);
    }
}
