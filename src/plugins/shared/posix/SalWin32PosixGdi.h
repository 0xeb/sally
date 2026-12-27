// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <atomic>

#define WM_MOVE 0x0003
#define WM_NCCREATE 0x0081
#define ERROR_CANNOT_FIND_WND_CLASS 1407L
#define DEFAULT_PITCH 0
#define FIXED_PITCH 1
#define VARIABLE_PITCH 2
#define WM_CANCELMODE 0x001F
#define WM_GETMINMAXINFO 0x0024
#define WM_WINDOWPOSCHANGED 0x0047
#define WM_NCLBUTTONDOWN 0x00A1
#define WM_NCRBUTTONDOWN 0x00A4
#define WM_KEYFIRST 0x0100
#define WM_SYSKEYUP 0x0105
#define WM_SYSCHAR 0x0106
#define WM_KEYLAST 0x0109
#define WM_HSCROLL 0x0114
#define WM_VSCROLL 0x0115
#define WM_INITMENUPOPUP 0x0117
#define WM_MOUSEFIRST 0x0200
#define WM_LBUTTONDBLCLK 0x0203
#define WM_RBUTTONDOWN 0x0204
#define WM_RBUTTONUP 0x0205
#define WM_RBUTTONDBLCLK 0x0206
#define WM_MBUTTONDOWN 0x0207
#define WM_MOUSEWHEEL 0x020A
#define WM_MOUSELAST 0x020E
#define WM_DROPFILES 0x0233
#define WM_CAPTURECHANGED 0x0215
#define WM_QUERYNEWPALETTE 0x030F
#define WM_PALETTECHANGED 0x0311
#define WHEEL_DELTA 120
#define WA_INACTIVE 0
#define MK_LBUTTON 0x0001
#define MK_RBUTTON 0x0002
#define MK_SHIFT 0x0004
#define MK_CONTROL 0x0008
#define SC_MAXIMIZE 0xF030
#define SC_RESTORE 0xF120

#define WS_OVERLAPPED 0x00000000L
#define WS_MAXIMIZE 0x01000000L
#define WS_CAPTION 0x00C00000L
#define WS_BORDER 0x00800000L
#define WS_SYSMENU 0x00080000L
#define WS_CLIPSIBLINGS 0x04000000L
#define WS_CLIPCHILDREN 0x02000000L
#define WS_OVERLAPPEDWINDOW (WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX)
#define WS_EX_TOPMOST 0x00000008L
#define WS_EX_TOOLWINDOW 0x00000080L
#define WS_EX_NOACTIVATE 0x08000000L
#define WS_EX_ACCEPTFILES 0x00000010L
#define CW_USEDEFAULT ((int)0x80000000)
#define SWP_NOOWNERZORDER 0x0200
#define HWND_TOP ((HWND)0)
#define HWND_TOPMOST ((HWND)(LONG_PTR)-1)
#define HWND_NOTOPMOST ((HWND)(LONG_PTR)-2)
#define GW_HWNDNEXT 2
#define GW_OWNER 4
#define GW_CHILD 5
#define SW_HIDE 0
#define SW_SHOWNORMAL 1
#define SW_SHOW 5
#define SW_SHOWMAXIMIZED 3
#define SW_INVALIDATE 0x0002
#define SW_ERASE 0x0004
#define SW_SCROLLCHILDREN 0x0001
typedef struct tagWINDOWPLACEMENT
{
    UINT length, flags, showCmd;
    POINT ptMinPosition, ptMaxPosition;
    RECT rcNormalPosition;
} WINDOWPLACEMENT;
typedef struct tagMINMAXINFO
{
    POINT ptReserved, ptMaxSize, ptMaxPosition, ptMinTrackSize, ptMaxTrackSize;
} MINMAXINFO, *LPMINMAXINFO;

#define SB_HORZ 0
#define SB_VERT 1
#define SB_CTL 2
#define SB_BOTH 3
#define SB_LINEUP 0
#define SB_LINELEFT 0
#define SB_LINEDOWN 1
#define SB_LINERIGHT 1
#define SB_PAGEUP 2
#define SB_PAGELEFT 2
#define SB_PAGEDOWN 3
#define SB_PAGERIGHT 3
#define SB_THUMBPOSITION 4
#define SB_THUMBTRACK 5
#define SB_TOP 6
#define SB_LEFT 6
#define SB_BOTTOM 7
#define SB_RIGHT 7
#define SB_ENDSCROLL 8
#define SIF_RANGE 0x0001
#define SIF_PAGE 0x0002
#define SIF_POS 0x0004
#define SIF_DISABLENOSCROLL 0x0008
#define SIF_TRACKPOS 0x0010
#define SIF_ALL (SIF_RANGE | SIF_PAGE | SIF_POS | SIF_TRACKPOS)
#define ESB_ENABLE_BOTH 0x0000
#define ESB_DISABLE_BOTH 0x0003
typedef struct tagSCROLLINFO
{
    UINT cbSize, fMask;
    int nMin, nMax;
    UINT nPage;
    int nPos, nTrackPos;
} SCROLLINFO, *LPSCROLLINFO;
typedef const SCROLLINFO* LPCSCROLLINFO;

#define SM_CXSCREEN 0
#define SM_CYSCREEN 1
#define SM_CXVSCROLL 2
#define SM_CYHSCROLL 3
#define SM_CYCAPTION 4
#define SM_CXBORDER 5
#define SM_CYBORDER 6
#define SM_CXEDGE 45
#define SM_CYEDGE 46
#define SM_CXSIZE 30
#define SM_CYSIZE 31
#define SM_CXFRAME 32
#define SM_CYFRAME 33
#define SM_CXSMICON 49
#ifndef SM_CXICON
#define SM_CXICON 11
#define SM_CYICON 12
#endif
#define SM_CYSMICON 50
#define SM_CXDOUBLECLK 36
#define SM_CYDOUBLECLK 37
#define SPI_GETNONCLIENTMETRICS 0x0029
#define SPI_SETHIGHCONTRAST 0x0043
#define HGDI_ERROR ((HGDIOBJ)(LONG_PTR)-1)
#define SPI_GETWORKAREA 0x0030
#define COLOR_SCROLLBAR 0
#define COLOR_ACTIVEBORDER 10
#ifndef COLOR_APPWORKSPACE
#define COLOR_APPWORKSPACE 12
#endif
#ifndef COLOR_WINDOWFRAME
#define COLOR_WINDOWFRAME 6
#endif
#define COLOR_HIGHLIGHT 13
#define COLOR_HIGHLIGHTTEXT 14
#define COLOR_BTNSHADOW 16
#define COLOR_3DHILIGHT 20
#define COLOR_BTNHIGHLIGHT 20
#define COLOR_3DDKSHADOW 21
#define COLOR_3DLIGHT 22
#define COLOR_3DFACE COLOR_BTNFACE
#define COLOR_3DSHADOW COLOR_BTNSHADOW
#define COLOR_INFOTEXT 23
#define COLOR_INFOBK 24
#define COLOR_ACTIVECAPTION 2
#define COLOR_INACTIVECAPTION 3
#define COLOR_CAPTIONTEXT 9
#define COLOR_INACTIVECAPTIONTEXT 19
typedef struct tagLOGFONTA
{
    LONG lfHeight, lfWidth, lfEscapement, lfOrientation, lfWeight;
    BYTE lfItalic, lfUnderline, lfStrikeOut, lfCharSet, lfOutPrecision, lfClipPrecision, lfQuality, lfPitchAndFamily;
    CHAR lfFaceName[32];
} LOGFONTA, *LPLOGFONTA;
typedef struct tagNONCLIENTMETRICSW
{
    UINT cbSize;
    int iBorderWidth, iScrollWidth, iScrollHeight, iCaptionWidth, iCaptionHeight;
    LOGFONTW lfCaptionFont;
    int iSmCaptionWidth, iSmCaptionHeight;
    LOGFONTW lfSmCaptionFont;
    int iMenuWidth, iMenuHeight;
    LOGFONTW lfMenuFont, lfStatusFont, lfMessageFont;
    int iPaddedBorderWidth;
} NONCLIENTMETRICSW, NONCLIENTMETRICS;
int GetSystemMetrics(int index);
#define MONITOR_DEFAULTTONULL 0x00000000
#define MONITOR_DEFAULTTOPRIMARY 0x00000001
#define MONITOR_DEFAULTTONEAREST 0x00000002
#define MONITORINFOF_PRIMARY 0x00000001
typedef struct tagMONITORINFO
{
    DWORD cbSize;
    RECT rcMonitor;
    RECT rcWork;
    DWORD dwFlags;
} MONITORINFO, *LPMONITORINFO;
HMONITOR MonitorFromPoint(POINT point, DWORD flags);
HMONITOR MonitorFromWindow(HWND window, DWORD flags);
BOOL GetMonitorInfoW(HMONITOR monitor, LPMONITORINFO info);
#define GetMonitorInfo GetMonitorInfoW
#define WM_NCHITTEST 0x0084
#define HTTRANSPARENT (-1)
#define HTNOWHERE 0
#define HTCLIENT 1
#define HTCAPTION 2
#define FW_DONTCARE 0
#define FW_THIN 100
#define FW_LIGHT 300
#define FW_NORMAL 400
#define FW_MEDIUM 500
#define FW_SEMIBOLD 600
#define FW_BOLD 700
#define FW_HEAVY 900
BOOL SystemParametersInfoW(UINT action, UINT param, PVOID value, UINT winIni);
#define SystemParametersInfo SystemParametersInfoW
LONG GetDialogBaseUnits();

#define LOGPIXELSX 88
#define LOGPIXELSY 90
#define BITSPIXEL 12
#define PLANES 14
#define RASTERCAPS 38
#define RC_PALETTE 0x0100
#define SRCCOPY 0x00CC0020
#define PATCOPY 0x00F00021
#define PATINVERT 0x005A0049
#define DSTINVERT 0x00550009
#define BLACKNESS 0x00000042
#define WHITENESS 0x00FF0062
#define COLORONCOLOR 3
#define BLACKONWHITE 1
#define WHITEONBLACK 2
#define HALFTONE 4
#define STRETCH_ANDSCANS BLACKONWHITE
#define STRETCH_ORSCANS WHITEONBLACK
#define STRETCH_DELETESCANS COLORONCOLOR
#define STRETCH_HALFTONE HALFTONE
#define BI_RGB 0L
#define DIB_RGB_COLORS 0
HBITMAP CreateDIBSection(HDC dc, const BITMAPINFO* info, UINT usage, void** bits, HANDLE section, DWORD offset);
#define WM_MOUSELEAVE 0x02A3
#define TME_HOVER 0x00000001
#define TME_LEAVE 0x00000002
#define TME_CANCEL 0x80000000
typedef struct tagTRACKMOUSEEVENT
{
    DWORD cbSize, dwFlags;
    HWND hwndTrack;
    DWORD dwHoverTime;
} TRACKMOUSEEVENT, *LPTRACKMOUSEEVENT;
BOOL TrackMouseEvent(LPTRACKMOUSEEVENT track);
LONG GetMessageTime();
#define BS_SOLID 0
#define BS_NULL 1
#define BS_HOLLOW BS_NULL
typedef struct tagLOGBRUSH
{
    UINT lbStyle;
    COLORREF lbColor;
    ULONG_PTR lbHatch;
} LOGBRUSH, *LPLOGBRUSH;
HBRUSH CreateBrushIndirect(const LOGBRUSH* brush);
BOOL CheckMenuRadioItem(HMENU menu, UINT first, UINT last, UINT check, UINT flags);
BOOL DestroyAcceleratorTable(HACCEL table);
#define BDR_RAISEDOUTER 0x0001
#define BDR_SUNKENOUTER 0x0002
#define BDR_RAISEDINNER 0x0004
#define BDR_SUNKENINNER 0x0008
#define EDGE_RAISED (BDR_RAISEDOUTER | BDR_RAISEDINNER)
#define EDGE_SUNKEN (BDR_SUNKENOUTER | BDR_SUNKENINNER)
#define EDGE_ETCHED (BDR_SUNKENOUTER | BDR_RAISEDINNER)
#define EDGE_BUMP (BDR_RAISEDOUTER | BDR_SUNKENINNER)
#define BF_LEFT 0x0001
#define BF_TOP 0x0002
#define BF_RIGHT 0x0004
#define BF_BOTTOM 0x0008
#define BF_RECT (BF_LEFT | BF_TOP | BF_RIGHT | BF_BOTTOM)
#define BF_MIDDLE 0x0800
#define BF_SOFT 0x1000
#define BF_ADJUST 0x2000
#define BF_FLAT 0x4000
#define BF_MONO 0x8000
BOOL DrawEdge(HDC dc, LPRECT rect, UINT edge, UINT flags);
#define SPI_GETICONTITLELOGFONT 0x001F
#define HALFTONE 4
#define PS_SOLID 0
#define PS_DASH 1
#define PS_DOT 2
#define PS_NULL 5
#define WHITE_BRUSH 0
#define LTGRAY_BRUSH 1
#define GRAY_BRUSH 2
#define BLACK_BRUSH 4
#define NULL_BRUSH 5
#define HOLLOW_BRUSH NULL_BRUSH
#define WHITE_PEN 6
#define BLACK_PEN 7
#define NULL_PEN 8
#define ANSI_FIXED_FONT 11
#define ANSI_VAR_FONT 12
#define SYSTEM_FONT 13
#define DEFAULT_GUI_FONT 17
#define DEFAULT_PALETTE 15
#define ETO_OPAQUE 0x0002
#define ETO_CLIPPED 0x0004
#define DT_TOP 0x00000000
#define DT_WORDBREAK 0x00000010
#define DT_EXPANDTABS 0x00000040
#define DT_NOCLIP 0x00000100
#define DT_CALCRECT 0x00000400
#define DT_MODIFYSTRING 0x00010000
#define NULLREGION 1
#define SIMPLEREGION 2
#define COMPLEXREGION 3
#define ERROR 0
#define RGN_AND 1
#define RGN_OR 2
#define RGN_DIFF 4
#define RGN_COPY 5
#define PC_NOCOLLAPSE 0x04
typedef struct tagBITMAP
{
    LONG bmType, bmWidth, bmHeight, bmWidthBytes;
    WORD bmPlanes, bmBitsPixel;
    LPVOID bmBits;
} BITMAP, *LPBITMAP;
typedef struct tagPALETTEENTRY
{
    BYTE peRed, peGreen, peBlue, peFlags;
} PALETTEENTRY, *LPPALETTEENTRY;
typedef struct tagLOGPALETTE
{
    WORD palVersion, palNumEntries;
    PALETTEENTRY palPalEntry[1];
} LOGPALETTE, *LPLOGPALETTE;
typedef struct tagDRAWTEXTPARAMS
{
    UINT cbSize;
    int iTabLength, iLeftMargin, iRightMargin;
    UINT uiLengthDrawn;
} DRAWTEXTPARAMS, *LPDRAWTEXTPARAMS;
typedef struct tagPOLYTEXTW
{
    int x, y;
    UINT n;
    LPCWSTR lpstr;
    UINT uiFlags;
    RECT rcl;
    int* pdx;
} POLYTEXTW, *PPOLYTEXTW, *LPPOLYTEXTW;
typedef POLYTEXTW POLYTEXT;

HDC GetDC(HWND window);
HDC GetWindowDC(HWND window);
int ReleaseDC(HWND window, HDC dc);
HDC CreateCompatibleDC(HDC dc);
BOOL DeleteDC(HDC dc);
int SaveDC(HDC dc);
BOOL RestoreDC(HDC dc, int saved);
int GetDeviceCaps(HDC dc, int index);
HDC SalPosixPrinterDc(int printer);
int SalPosixPrinterOf(HDC dc);
HBITMAP CreateCompatibleBitmap(HDC dc, int cx, int cy);
HBITMAP CreateBitmap(int cx, int cy, UINT planes, UINT bitsPerPixel, const void* bits);
HBRUSH CreatePatternBrush(HBITMAP bitmap);
HPEN CreatePen(int style, int width, COLORREF color);
HGDIOBJ GetStockObject(int index);
BOOL DeleteObject(HGDIOBJ object);
HGDIOBJ GetCurrentObject(HDC dc, UINT type);
COLORREF SetBkColor(HDC dc, COLORREF color);
COLORREF GetBkColor(HDC dc);
COLORREF GetTextColor(HDC dc);
int GetBkMode(HDC dc);
UINT SetTextAlign(HDC dc, UINT align);
int SetStretchBltMode(HDC dc, int mode);
BOOL MoveToEx(HDC dc, int x, int y, LPPOINT previous);
BOOL LineTo(HDC dc, int x, int y);
BOOL Rectangle(HDC dc, int left, int top, int right, int bottom);
BOOL PatBlt(HDC dc, int x, int y, int cx, int cy, DWORD rop);
BOOL BitBlt(HDC dc, int x, int y, int cx, int cy, HDC source, int sx, int sy, DWORD rop);
BOOL StretchBlt(HDC dc, int x, int y, int cx, int cy, HDC source, int sx, int sy, int scx, int scy, DWORD rop);
int FrameRect(HDC dc, const RECT* rect, HBRUSH brush);
BOOL InvertRect(HDC dc, const RECT* rect);
BOOL ExtTextOutW(HDC dc, int x, int y, UINT options, const RECT* rect, LPCWSTR text, UINT length, const INT* dx);
BOOL TextOutW(HDC dc, int x, int y, LPCWSTR text, int length);
BOOL PolyTextOutW(HDC dc, const POLYTEXTW* texts, int count);
int DrawTextExW(HDC dc, LPWSTR text, int length, LPRECT rect, UINT format, LPDRAWTEXTPARAMS params);
BOOL GetTextExtentPoint32W(HDC dc, LPCWSTR text, int length, LPSIZE size);
BOOL GetTextExtentExPointW(HDC dc, LPCWSTR text, int length, int maxExtent, LPINT fit, LPINT dx, LPSIZE size);
BOOL GetCharWidth32W(HDC dc, UINT first, UINT last, LPINT widths);
int ExcludeClipRect(HDC dc, int left, int top, int right, int bottom);
int IntersectClipRect(HDC dc, int left, int top, int right, int bottom);
int GetClipBox(HDC dc, LPRECT rect);
int CombineRgn(HRGN target, HRGN a, HRGN b, int mode);
HPALETTE CreatePalette(const LOGPALETTE* palette);
UINT SetPaletteEntries(HPALETTE palette, UINT start, UINT count, const PALETTEENTRY* entries);
HPALETTE SelectPalette(HDC dc, HPALETTE palette, BOOL background);
UINT RealizePalette(HDC dc);
int MulDiv(int number, int numerator, int denominator);
#define ExtTextOut ExtTextOutW
#define TextOut TextOutW
#define PolyTextOut PolyTextOutW
#define DrawTextEx DrawTextExW
#define GetTextExtentPoint32 GetTextExtentPoint32W
#define GetTextExtentExPoint GetTextExtentExPointW
#define GetCharWidth32 GetCharWidth32W

BOOL OffsetRect(LPRECT rect, int dx, int dy);
BOOL IntersectRect(LPRECT out, const RECT* a, const RECT* b);
BOOL UnionRect(LPRECT out, const RECT* a, const RECT* b);
BOOL IsRectEmpty(const RECT* rect);

HWND GetWindow(HWND window, UINT relation);
HWND ChildWindowFromPoint(HWND parent, POINT point);
BOOL IsZoomed(HWND window);
BOOL IsIconic(HWND window);
BOOL GetWindowPlacement(HWND window, WINDOWPLACEMENT* placement);
BOOL SetWindowPlacement(HWND window, const WINDOWPLACEMENT* placement);
HDWP BeginDeferWindowPos(int count);
HDWP DeferWindowPos(HDWP info, HWND window, HWND after, int x, int y, int cx, int cy, UINT flags);
BOOL EndDeferWindowPos(HDWP info);
HWND SetCapture(HWND window);
BOOL ReleaseCapture();
HWND GetCapture();
BOOL GetCursorPos(LPPOINT point);
BOOL SetCursorPos(int x, int y);
SHORT GetAsyncKeyState(int key);
BOOL SetForegroundWindow(HWND window);
HWND GetForegroundWindow();
UINT_PTR SetTimer(HWND window, UINT_PTR id, UINT milliseconds, TIMERPROC proc);
BOOL KillTimer(HWND window, UINT_PTR id);
BOOL ScrollWindowEx(HWND window, int dx, int dy, const RECT* scroll, const RECT* clip, HRGN update, LPRECT updated, UINT flags);
BOOL ValidateRect(HWND window, const RECT* rect);
BOOL RedrawWindow(HWND window, const RECT* rect, HRGN region, UINT flags);
#define RDW_INVALIDATE 0x0001
#define RDW_ERASE 0x0004
#define RDW_ALLCHILDREN 0x0080
#define RDW_UPDATENOW 0x0100

int SetScrollInfo(HWND window, int bar, LPCSCROLLINFO info, BOOL redraw);
BOOL GetScrollInfo(HWND window, int bar, LPSCROLLINFO info);
int SetScrollPos(HWND window, int bar, int pos, BOOL redraw);
int GetScrollPos(HWND window, int bar);
BOOL ShowScrollBar(HWND window, int bar, BOOL show);
BOOL EnableScrollBar(HWND window, UINT bar, UINT arrows);

BOOL CreateCaret(HWND window, HBITMAP bitmap, int cx, int cy);
BOOL DestroyCaret();
BOOL SetCaretPos(int x, int y);
BOOL ShowCaret(HWND window);
BOOL HideCaret(HWND window);

#define IDC_IBEAM MAKEINTRESOURCEW(32513)
#define IDC_SIZEWE MAKEINTRESOURCEW(32644)
#define IDC_SIZENS MAKEINTRESOURCEW(32645)

#define MF_STRING 0x00000000L
#define MF_SEPARATOR 0x00000800L
#define MF_POPUP 0x00000010L
#define MF_UNCHECKED 0x00000000L
#define MF_CHECKED 0x00000008L
#define MFS_CHECKED 0x00000008L
#define TPM_RIGHTBUTTON 0x0002L
#define TPM_NONOTIFY 0x0080L
#define TPM_VERTICAL 0x0040L
typedef struct tagTPMPARAMS
{
    UINT cbSize;
    RECT rcExclude;
} TPMPARAMS, *LPTPMPARAMS;
DWORD CheckMenuItem(HMENU menu, UINT item, UINT flags);
UINT GetMenuState(HMENU menu, UINT item, UINT flags);
int GetMenuStringW(HMENU menu, UINT item, LPWSTR text, int size, UINT flags);
BOOL ModifyMenuW(HMENU menu, UINT position, UINT flags, UINT_PTR id, LPCWSTR text);
BOOL TrackPopupMenu(HMENU menu, UINT flags, int x, int y, int reserved, HWND window, const RECT* rect);
#define GetMenuString GetMenuStringW
#define ModifyMenu ModifyMenuW

#define WM_DROPFILES_DEFINED 1
void DragAcceptFiles(HWND window, BOOL accept);
UINT DragQueryFileW(HDROP drop, UINT index, LPWSTR file, UINT size);
BOOL DragQueryPoint(HDROP drop, LPPOINT point);
void DragFinish(HDROP drop);
#define DragQueryFile DragQueryFileW

struct _IMAGELIST;
typedef struct _IMAGELIST* HIMAGELIST;
#define ILC_COLORDDB 0x00FE
#define LR_CREATEDIBSECTION 0x00002000
HIMAGELIST ImageList_Create(int cx, int cy, UINT flags, int initial, int grow);
BOOL ImageList_Destroy(HIMAGELIST list);
int ImageList_AddMasked(HIMAGELIST list, HBITMAP bitmap, COLORREF mask);
int ImageList_ReplaceIcon(HIMAGELIST list, int index, HICON icon);
#define ImageList_AddIcon(list, icon) ImageList_ReplaceIcon((list), -1, (icon))
BOOL DrawIcon(HDC dc, int x, int y, HICON icon);
HICON SalPosixFileIcon(LPCWSTR path, int directory, int size);

#define TOOLBARCLASSNAMEW L"ToolbarWindow32"
#define TOOLBARCLASSNAME TOOLBARCLASSNAMEW
#define REBARCLASSNAMEW L"ReBarWindow32"
#define REBARCLASSNAME REBARCLASSNAMEW
#define CCS_NORESIZE 0x00000004L
#define CCS_NOPARENTALIGN 0x00000008L
#define CCS_NODIVIDER 0x00000040L
#define TBSTYLE_BUTTON 0x0000
#define TBSTYLE_SEP 0x0001
#define TBSTYLE_CHECK 0x0002
#define TBSTYLE_TOOLTIPS 0x0100
#define TBSTYLE_FLAT 0x0800
#define TBSTATE_CHECKED 0x01
#define TBSTATE_ENABLED 0x04
#define TB_ENABLEBUTTON (WM_USER + 1)
#define TB_CHECKBUTTON (WM_USER + 2)
#define TB_ISBUTTONENABLED (WM_USER + 9)
#define TB_ADDBUTTONS (WM_USER + 68)
#define TB_BUTTONSTRUCTSIZE (WM_USER + 30)
#define TB_SETBITMAPSIZE (WM_USER + 32)
#define TB_AUTOSIZE (WM_USER + 33)
#define TB_GETBUTTONSIZE (WM_USER + 58)
#define TB_SETIMAGELIST (WM_USER + 48)
#define TB_GETMAXSIZE (WM_USER + 83)
typedef struct _TBBUTTON
{
    int iBitmap, idCommand;
    BYTE fsState, fsStyle;
    BYTE bReserved[6];
    DWORD_PTR dwData;
    INT_PTR iString;
} TBBUTTON, *PTBBUTTON, *LPTBBUTTON;
typedef const TBBUTTON* LPCTBBUTTON;
#define TTN_GETDISPINFOW (0U - 530U)
#define TTN_GETDISPINFO TTN_GETDISPINFOW
typedef struct tagNMTTDISPINFOW
{
    NMHDR hdr;
    LPWSTR lpszText;
    WCHAR szText[80];
    HINSTANCE hinst;
    UINT uFlags;
    LPARAM lParam;
} NMTTDISPINFOW, *LPNMTTDISPINFOW, NMTTDISPINFO, *LPNMTTDISPINFO;

#define WC_LISTVIEWW L"SysListView32"
#define WC_LISTVIEW WC_LISTVIEWW
#define LVS_REPORT 0x0001
#define LVS_SINGLESEL 0x0004
#define LVS_SHOWSELALWAYS 0x0008
#define LVS_OWNERDATA 0x1000
#define LVS_NOCOLUMNHEADER 0x4000
#define LVS_NOSORTHEADER 0x8000
#define LVS_EX_FULLROWSELECT 0x00000020
#define LVS_EX_LABELTIP 0x00004000
#define LVM_FIRST 0x1000
#define LVM_SETIMAGELIST (LVM_FIRST + 3)
#define LVM_GETITEMCOUNT (LVM_FIRST + 4)
#define LVM_DELETEALLITEMS (LVM_FIRST + 9)
#define LVM_ENSUREVISIBLE (LVM_FIRST + 19)
#define LVM_SETCOLUMNWIDTH (LVM_FIRST + 30)
#define LVM_SETITEMCOUNT (LVM_FIRST + 47)
#define LVM_SETEXTENDEDLISTVIEWSTYLE (LVM_FIRST + 54)
#define LVM_INSERTCOLUMNW (LVM_FIRST + 97)
#define LVSIL_NORMAL 0
#define LVSIL_SMALL 1
#define LVSICF_NOINVALIDATEALL 0x00000001
#define LVSICF_NOSCROLL 0x00000002
#define LVCF_FMT 0x0001
#define LVCF_WIDTH 0x0002
#define LVCF_TEXT 0x0004
#define LVCF_SUBITEM 0x0008
#define LVCFMT_LEFT 0x0000
#define LVCFMT_RIGHT 0x0001
#define LVCFMT_CENTER 0x0002
#define LVIF_TEXT 0x00000001
#define LVIF_IMAGE 0x00000002
#define LVIF_PARAM 0x00000004
#define LVIF_STATE 0x00000008
#define LVIF_INDENT 0x00000010
#define LVN_FIRST (0U - 100U)
#define LVN_KEYDOWN (LVN_FIRST - 55)
#define LVN_GETDISPINFOW (LVN_FIRST - 77)
#define LVN_GETDISPINFO LVN_GETDISPINFOW
typedef struct tagLVCOLUMNW
{
    UINT mask;
    int fmt, cx;
    LPWSTR pszText;
    int cchTextMax, iSubItem, iImage, iOrder;
} LVCOLUMNW, *LPLVCOLUMNW;
typedef struct tagLVITEMW
{
    UINT mask;
    int iItem, iSubItem;
    UINT state, stateMask;
    LPWSTR pszText;
    int cchTextMax, iImage;
    LPARAM lParam;
    int iIndent;
} LVITEMW, *LPLVITEMW;
typedef struct tagNMLVDISPINFOW
{
    NMHDR hdr;
    LVITEMW item;
} NMLVDISPINFOW, *LPNMLVDISPINFOW;
typedef struct tagLVKEYDOWN
{
    NMHDR hdr;
    WORD wVKey;
    UINT flags;
} NMLVKEYDOWN, *LPNMLVKEYDOWN;
#define ListView_SetExtendedListViewStyle(list, style) ((DWORD)SendMessageW((list), LVM_SETEXTENDEDLISTVIEWSTYLE, 0, (LPARAM)(style)))
#define ListView_SetImageList(list, images, which) ((HIMAGELIST)SendMessageW((list), LVM_SETIMAGELIST, (WPARAM)(which), (LPARAM)(images)))
#define ListView_SetItemCountEx(list, count, flags) SendMessageW((list), LVM_SETITEMCOUNT, (WPARAM)(count), (LPARAM)(flags))
#define ListView_SetItemCount(list, count) SendMessageW((list), LVM_SETITEMCOUNT, (WPARAM)(count), 0)
#define ListView_EnsureVisible(list, item, partial) ((BOOL)SendMessageW((list), LVM_ENSUREVISIBLE, (WPARAM)(item), (LPARAM)(partial)))

#define RBS_VARHEIGHT 0x00000200
#define RBS_BANDBORDERS 0x00000400
#define RBS_AUTOSIZE 0x00002000
#define RBS_DBLCLKTOGGLE 0x00008000
#define RBBS_CHILDEDGE 0x00000004
#define RBBS_GRIPPERALWAYS 0x00000080
#define RBBIM_STYLE 0x00000001
#define RBBIM_TEXT 0x00000004
#define RBBIM_CHILD 0x00000010
#define RBBIM_CHILDSIZE 0x00000020
#define RBBIM_SIZE 0x00000040
#define RBBIM_ID 0x00000100
#define RB_SETBARINFO (WM_USER + 4)
#define RB_INSERTBANDW (WM_USER + 10)
#define RB_INSERTBAND RB_INSERTBANDW
#define RB_SETBANDINFOW (WM_USER + 11)
#define RB_SETBANDINFO RB_SETBANDINFOW
#define RB_GETBANDINFOW (WM_USER + 28)
#define RB_GETBANDINFO RB_GETBANDINFOW
#define RB_IDTOINDEX (WM_USER + 16)
#define RB_GETBARHEIGHT (WM_USER + 27)
#define RB_GETBANDBORDERS (WM_USER + 34)
#define RBN_HEIGHTCHANGE (0U - 831U)
typedef struct tagREBARINFO
{
    UINT cbSize, fMask;
    HIMAGELIST himl;
} REBARINFO, *LPREBARINFO;
typedef struct tagREBARBANDINFOW
{
    UINT cbSize, fMask, fStyle;
    COLORREF clrFore, clrBack;
    LPWSTR lpText;
    UINT cch;
    int iImage;
    HWND hwndChild;
    UINT cxMinChild, cyMinChild, cx;
    HBITMAP hbmBack;
    UINT wID, cyChild, cyMaxChild, cyIntegral, cxIdeal;
    LPARAM lParam;
    UINT cxHeader;
    RECT rcChevronLocation;
    UINT uChevronState;
} REBARBANDINFOW, *LPREBARBANDINFOW, REBARBANDINFO, *LPREBARBANDINFO;

#define CBS_DROPDOWN 0x0002L
#define CBS_AUTOHSCROLL 0x0040L

#define CC_RGBINIT 0x00000001
#define CC_FULLOPEN 0x00000002
#define CC_ENABLEHOOK 0x00000010
#define CC_ANYCOLOR 0x00000100
typedef UINT_PTR(CALLBACK* LPCCHOOKPROC)(HWND, UINT, WPARAM, LPARAM);
typedef struct tagCHOOSECOLORW
{
    DWORD lStructSize;
    HWND hwndOwner;
    HWND hInstance;
    COLORREF rgbResult;
    COLORREF* lpCustColors;
    DWORD Flags;
    LPARAM lCustData;
    LPCCHOOKPROC lpfnHook;
    LPCWSTR lpTemplateName;
} CHOOSECOLORW, *LPCHOOSECOLORW, CHOOSECOLOR, *LPCHOOSECOLOR;
BOOL ChooseColorW(LPCHOOSECOLORW choose);
#define ChooseColor ChooseColorW

#define PSP_DLGINDIRECT 0x00000001
#define PSP_USETITLE 0x00000008
#define PSP_HASHELP 0x00000020
#define PSH_PROPSHEETPAGE 0x00000008
#define PSH_NOAPPLYNOW 0x00000080
#define PSH_USECALLBACK 0x00000100
#define PSH_HASHELP 0x00000200
#define PSH_NOCONTEXTHELP 0x02000000
#define PSN_FIRST (0U - 200U)
#define PSN_SETACTIVE (PSN_FIRST - 0)
#define PSN_KILLACTIVE (PSN_FIRST - 1)
#define PSN_APPLY (PSN_FIRST - 2)
#define PSN_RESET (PSN_FIRST - 3)
#define PSN_HELP (PSN_FIRST - 5)
#define PSN_WIZFINISH (PSN_FIRST - 8)
#define PSNRET_NOERROR 0
#define PSNRET_INVALID 1
#define PSNRET_INVALID_NOCHANGEPAGE 2
#define PSM_SETCURSEL (WM_USER + 101)
#define PSM_GETTABCONTROL (WM_USER + 116)
#define PSM_GETCURRENTPAGEHWND (WM_USER + 118)
#define PropSheet_SetCurSel(d, h, i) SendMessage(d, PSM_SETCURSEL, (WPARAM)(i), (LPARAM)(h))
#define PropSheet_GetTabControl(d) ((HWND)SendMessage(d, PSM_GETTABCONTROL, 0, 0))
#define PropSheet_GetCurrentPageHwnd(d) ((HWND)SendMessage(d, PSM_GETCURRENTPAGEHWND, 0, 0))
#define TCM_GETCURSEL 0x130B
#define TabCtrl_GetCurSel(t) ((int)SendMessage(t, TCM_GETCURSEL, 0, 0))
struct _PROPSHEETPAGEW
{
    DWORD dwSize, dwFlags;
    HINSTANCE hInstance;
    union
    {
        LPCWSTR pszTemplate;
        LPCDLGTEMPLATE pResource;
    };
    union
    {
        HICON hIcon;
        LPCWSTR pszIcon;
    };
    LPCWSTR pszTitle;
    DLGPROC pfnDlgProc;
    LPARAM lParam;
    void* pfnCallback;
    UINT* pcRefParent;
};
typedef struct _PROPSHEETPAGEW PROPSHEETPAGEW;
typedef const PROPSHEETPAGEW* LPCPROPSHEETPAGEW;
typedef struct _PROPSHEETHEADERW
{
    DWORD dwSize, dwFlags;
    HWND hwndParent;
    HINSTANCE hInstance;
    union
    {
        HICON hIcon;
        LPCWSTR pszIcon;
    };
    LPCWSTR pszCaption;
    UINT nPages;
    union
    {
        UINT nStartPage;
        LPCWSTR pStartPage;
    };
    union
    {
        LPCPROPSHEETPAGEW ppsp;
        HPROPSHEETPAGE* phpage;
    };
    PFNPROPSHEETCALLBACK pfnCallback;
} PROPSHEETHEADERW, *LPPROPSHEETHEADERW, PROPSHEETHEADER;
typedef const PROPSHEETHEADERW* LPCPROPSHEETHEADERW;
INT_PTR PropertySheetW(LPCPROPSHEETHEADERW header);
HPROPSHEETPAGE CreatePropertySheetPageW(LPCPROPSHEETPAGEW page);
#define PropertySheet PropertySheetW
#define CreatePropertySheetPage CreatePropertySheetPageW

#define C3_NONSPACING 0x0001
#define C3_DIACRITIC 0x0002
#define C3_VOWELMARK 0x0004
#define C3_SYMBOL 0x0008
BOOL GetStringTypeW(DWORD infoType, LPCWSTR text, int length, LPWORD types);

#ifndef __min
#define __min(a, b) (((a) < (b)) ? (a) : (b))
#endif
#ifndef __max
#define __max(a, b) (((a) > (b)) ? (a) : (b))
#endif

#define LF_FACESIZE 32
#define SWP_NOREPOSITION SWP_NOOWNERZORDER
#define WM_WINDOWPOSCHANGING 0x0046
typedef struct tagWINDOWPOS
{
    HWND hwnd, hwndInsertAfter;
    int x, y, cx, cy;
    UINT flags;
} WINDOWPOS, *LPWINDOWPOS, *PWINDOWPOS;
#define RBBS_BREAK 0x00000001
#define RBBIM_HEADERSIZE 0x00000800
#define RB_GETRECT (WM_USER + 9)
#define RB_GETBANDCOUNT (WM_USER + 12)
#define RB_MOVEBAND (WM_USER + 39)
#define DS_CONTEXTHELP 0x2000L
#define PSCB_INITIALIZED 1
#define PSCB_PRECREATE 2
HBRUSH GetSysColorBrush(int index);
int MapWindowPoints(HWND from, HWND to, LPPOINT points, UINT count);
#define CF_SCREENFONTS 0x00000001
#define CF_ENABLEHOOK 0x00000008
#define CF_INITTOLOGFONTSTRUCT 0x00000040
#define CF_FIXEDPITCHONLY 0x00004000
#define CF_NOVERTFONTS 0x01000000
typedef UINT_PTR(CALLBACK* LPCFHOOKPROC)(HWND, UINT, WPARAM, LPARAM);
typedef struct tagCHOOSEFONTW
{
    DWORD lStructSize;
    HWND hwndOwner;
    HDC hDC;
    LPLOGFONTW lpLogFont;
    INT iPointSize;
    DWORD Flags;
    COLORREF rgbColors;
    LPARAM lCustData;
    LPCFHOOKPROC lpfnHook;
    LPCWSTR lpTemplateName;
    HINSTANCE hInstance;
    LPWSTR lpszStyle;
    WORD nFontType, ___MISSING_ALIGNMENT__;
    INT nSizeMin, nSizeMax;
} CHOOSEFONTW, *LPCHOOSEFONTW, CHOOSEFONT, *LPCHOOSEFONT;
BOOL ChooseFontW(LPCHOOSEFONTW choose);
#define ChooseFont ChooseFontW
#define EVENT_MODIFY_STATE 0x0002
#define EVENT_ALL_ACCESS 0x1F0003
HANDLE OpenEventA(DWORD access, BOOL inherit, LPCSTR name);
#define ERROR_RESOURCE_NAME_NOT_FOUND 1814L
HBITMAP LoadBitmapW(HINSTANCE module, LPCWSTR name);
#define LoadBitmap LoadBitmapW
void SalPluginSleep(DWORD milliseconds);
bool SalPosixIsPluginWindow(HWND window);
struct SalFontSpec;
bool SalPosixFontSpecOf(HFONT font, SalFontSpec& spec);
bool SalPosixTemplateOf(const void* templ, HINSTANCE& module, int& id);
void* SalPosixBitmapSurface(HBITMAP bitmap);
void* SalPosixIconSurface(HICON icon);
#include "SalWin32PosixDesktop.h"

inline std::atomic<bool> SalPosixModulePinned{false};
