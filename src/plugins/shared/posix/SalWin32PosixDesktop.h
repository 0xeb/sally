// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <functional>
#include <string>

#include "../../../common/SalLocale.h"
#include "../../../common/SalSync.h"
#include <mutex>

#define WM_SIZING 0x0214
#define WM_PARENTNOTIFY 0x0210
#define WM_IME_STARTCOMPOSITION 0x010D
#define WM_IME_ENDCOMPOSITION 0x010E
#define WM_INPUTLANGCHANGE 0x0051
#define WM_UNINITMENUPOPUP 0x0125
#define WM_MBUTTONUP 0x0208
#define WM_MOUSEHWHEEL 0x020E
#define WM_HOTKEY 0x0312
#define WM_CLIPBOARDUPDATE 0x031D
#define WMSZ_LEFT 1
#define WMSZ_RIGHT 2
#define WMSZ_TOP 3
#define WMSZ_TOPLEFT 4
#define WMSZ_TOPRIGHT 5
#define WMSZ_BOTTOM 6
#define WMSZ_BOTTOMLEFT 7
#define WMSZ_BOTTOMRIGHT 8
#define DLGC_WANTALLKEYS 0x0004
#define GET_WHEEL_DELTA_WPARAM(w) ((short)HIWORD(w))
#define GET_KEYSTATE_WPARAM(w) (LOWORD(w))
#define VK_APPS 0x5D
#define VK_NUMPAD0 0x60
#define VK_MULTIPLY 0x6A
#define VK_DIVIDE 0x6F
#define VK_OEM_1 0xBA
#define VK_OEM_102 0xE2
#define VK_PROCESSKEY 0xE5
#define VK_PACKET 0xE7
#define IMAGE_CURSOR 2
#define IDC_CROSS MAKEINTRESOURCEW(32515)
#define IDC_SIZENWSE MAKEINTRESOURCEW(32642)
#define IDC_SIZENESW MAKEINTRESOURCEW(32643)
#define IDC_SIZEALL MAKEINTRESOURCEW(32646)
#define ERROR_CLASS_ALREADY_EXISTS 1410L

#define HWND_MESSAGE ((HWND)(LONG_PTR)-3)
#define GA_PARENT 1
#define GA_ROOT 2
void SalPosixRegisterControls();
HWND GetAncestor(HWND window, UINT relation);
HWND SetActiveWindow(HWND window);
DWORD GetMessagePos();
#define SM_CMONITORS 80
HMONITOR MonitorFromRect(const RECT* rect, DWORD flags);

BOOL SetViewportOrgEx(HDC dc, int x, int y, LPPOINT previous);
BOOL GetViewportOrgEx(HDC dc, LPPOINT origin);
BOOL SetBrushOrgEx(HDC dc, int x, int y, LPPOINT previous);
int StretchDIBits(HDC dc, int x, int y, int cx, int cy, int sx, int sy, int scx, int scy, const void* bits,
                  const BITMAPINFO* info, UINT usage, DWORD rop);
BOOL DrawFocusRect(HDC dc, const RECT* rect);
BOOL InflateRect(LPRECT rect, int dx, int dy);
BOOL EqualRect(const RECT* a, const RECT* b);
#define GDI_ERROR 0xFFFFFFFFu
#define CC_SOLIDCOLOR 0x00000080

#define SBS_HORZ 0x0000L
#define SBS_VERT 0x0001L

#define STATUSCLASSNAMEW L"msctls_statusbar32"
#define SBARS_SIZEGRIP 0x0100
#define SB_SETPARTS (WM_USER + 4)
#define SB_SETMINHEIGHT (WM_USER + 8)
#define SB_GETRECT (WM_USER + 10)
#define SB_SETTEXTW (WM_USER + 11)
#define SB_GETTEXTW (WM_USER + 13)
#define SB_SETICON (WM_USER + 15)
#define ICC_WIN95_CLASSES 0x000000FF

#define TOOLTIPS_CLASSW L"tooltips_class32"
#define TTS_ALWAYSTIP 0x01
#define TTS_NOPREFIX 0x02
#define TTF_IDISHWND 0x0001
#define TTF_SUBCLASS 0x0010
#define TTF_TRACK 0x0020
#define TTF_ABSOLUTE 0x0080
#define TTM_ADDTOOLW (WM_USER + 50)
#define TTM_TRACKACTIVATE (WM_USER + 17)
#define TTM_TRACKPOSITION (WM_USER + 18)
#define TTM_SETMAXTIPWIDTH (WM_USER + 24)
#define TTM_UPDATETIPTEXTW (WM_USER + 57)
typedef struct tagTOOLINFOW
{
    UINT cbSize, uFlags;
    HWND hwnd;
    UINT_PTR uId;
    RECT rect;
    HINSTANCE hinst;
    LPWSTR lpszText;
    LPARAM lParam;
    void* lpReserved;
} TOOLINFOW, TTTOOLINFOW, *LPTOOLINFOW;

#define RBBS_NOGRIPPER 0x00000100
#define RB_DELETEBAND (WM_USER + 2)
#define RBN_AUTOSIZE (0U - 834U)

int ImageList_Add(HIMAGELIST list, HBITMAP bitmap, HBITMAP mask);
BOOL SalPosixGrayscaleAndMaskBitmaps(HBITMAP source, COLORREF transparent, HBITMAP& gray, HBITMAP& mask);

#define NM_DBLCLK (0U - 3U)
#define NM_RCLICK (0U - 5U)
#define NM_CUSTOMDRAW (0U - 12U)
#define CDRF_NEWFONT 0x00000002
#define CDRF_NOTIFYITEMDRAW 0x00000020
#define CDDS_PREPAINT 0x00000001
#define CDDS_ITEMPREPAINT 0x00010001
#define LVIS_FOCUSED 0x0001
#define LVIS_SELECTED 0x0002
#define LVNI_FOCUSED 0x0001
#define LVNI_SELECTED 0x0002
#define LVIR_BOUNDS 0
#define LVIR_LABEL 2
#define LVSCW_AUTOSIZE (-1)
#define LVSCW_AUTOSIZE_USEHEADER (-2)
#define LVN_ITEMCHANGED (LVN_FIRST - 1)
#define LVM_GETNEXTITEM (LVM_FIRST + 12)
#define LVM_GETITEMRECT (LVM_FIRST + 14)
#define LVM_SETITEMSTATE (LVM_FIRST + 43)
#define LVM_GETITEMSTATE (LVM_FIRST + 44)
#define LVM_GETEXTENDEDLISTVIEWSTYLE (LVM_FIRST + 55)
#define LVM_GETITEMW (LVM_FIRST + 75)
#define LVM_INSERTITEMW (LVM_FIRST + 77)
#define LVM_SETITEMTEXTW (LVM_FIRST + 116)
typedef struct tagNMLISTVIEW
{
    NMHDR hdr;
    int iItem, iSubItem;
    UINT uNewState, uOldState, uChanged;
    POINT ptAction;
    LPARAM lParam;
} NMLISTVIEW, *LPNMLISTVIEW;
typedef struct tagNMCUSTOMDRAWINFO
{
    NMHDR hdr;
    DWORD dwDrawStage;
    HDC hdc;
    RECT rc;
    DWORD_PTR dwItemSpec;
    UINT uItemState;
    LPARAM lItemlParam;
} NMCUSTOMDRAW, *LPNMCUSTOMDRAW;
typedef struct tagNMLVCUSTOMDRAW
{
    NMCUSTOMDRAW nmcd;
    COLORREF clrText, clrTextBk;
    int iSubItem;
} NMLVCUSTOMDRAW, *LPNMLVCUSTOMDRAW;
#define ListView_GetExtendedListViewStyle(list) ((DWORD)SendMessageW((list), LVM_GETEXTENDEDLISTVIEWSTYLE, 0, 0))
#define ListView_InsertItem(list, item) ((int)SendMessageW((list), LVM_INSERTITEMW, 0, (LPARAM)(item)))
#define ListView_InsertColumn(list, column, info) ((int)SendMessageW((list), LVM_INSERTCOLUMNW, (WPARAM)(column), (LPARAM)(info)))
#ifndef ListView_SetColumnWidth
#define ListView_SetColumnWidth(list, column, cx) ((BOOL)SendMessageW((list), LVM_SETCOLUMNWIDTH, (WPARAM)(column), (LPARAM)(cx)))
#endif
#define ListView_GetItem(list, item) ((BOOL)SendMessageW((list), LVM_GETITEMW, 0, (LPARAM)(item)))
#define ListView_DeleteAllItems(list) ((BOOL)SendMessageW((list), LVM_DELETEALLITEMS, 0, 0))
#ifndef ListView_GetNextItem
#define ListView_GetNextItem(list, item, flags) ((int)SendMessageW((list), LVM_GETNEXTITEM, (WPARAM)(item), (LPARAM)(flags)))
#endif
inline void SalListViewSetItemText(HWND list, int item, int column, LPWSTR text)
{
    LVITEMW value{};
    value.iSubItem = column;
    value.pszText = text;
    SendMessageW(list, LVM_SETITEMTEXTW, static_cast<WPARAM>(item), reinterpret_cast<LPARAM>(&value));
}
#define ListView_SetItemText(list, item, column, text) SalListViewSetItemText((list), (item), (column), (text))
#ifndef ListView_SetItemState
inline void SalListViewSetItemState(HWND list, int item, UINT state, UINT mask)
{
    LVITEMW value{};
    value.state = state;
    value.stateMask = mask;
    SendMessageW(list, LVM_SETITEMSTATE, static_cast<WPARAM>(item), reinterpret_cast<LPARAM>(&value));
}
#define ListView_SetItemState(list, item, bits, mask) SalListViewSetItemState((list), (item), (bits), (mask))
#endif
#ifndef ListView_GetItemRect
inline BOOL SalListViewGetItemRect(HWND list, int item, LPRECT rect, int part)
{
    rect->left = part;
    return static_cast<BOOL>(SendMessageW(list, LVM_GETITEMRECT, static_cast<WPARAM>(item), reinterpret_cast<LPARAM>(rect)));
}
#define ListView_GetItemRect(list, item, rect, part) SalListViewGetItemRect((list), (item), (rect), (part))
#endif

#define HKM_SETHOTKEY (WM_USER + 1)
#define HKM_GETHOTKEY (WM_USER + 2)
#define MOD_ALT 0x0001
#define MOD_CONTROL 0x0002
#define MOD_SHIFT 0x0004
BOOL RegisterHotKey(HWND window, int id, UINT modifiers, UINT key);
BOOL UnregisterHotKey(HWND window, int id);

BOOL IsClipboardFormatAvailable(UINT format);
#define CF_BITMAP 2
#define CF_DIB 8
#define CF_DIBV5 17
DWORD GetClipboardSequenceNumber();
bool SalPosixClipboardPictureSize(int& cx, int& cy);
bool SalPosixReadClipboardPicture(void* pixels, int stride, int cx, int cy);
bool SalPosixWriteClipboardPicture(const void* pixels, int stride, int cx, int cy);
BOOL AddClipboardFormatListener(HWND window);
BOOL RemoveClipboardFormatListener(HWND window);

#define OFN_OVERWRITEPROMPT 0x00000002
#define OFN_ENABLEHOOK 0x00000020
#define OFN_ENABLETEMPLATEHANDLE 0x00000080
#define OFN_PATHMUSTEXIST 0x00000800
#define OFN_NOTESTFILECREATE 0x00010000
#define OFN_LONGNAMES 0x00200000
#define CDM_GETSPEC (WM_USER + 100)
#define CDN_INITDONE (0U - 601U)
#define CDN_SELCHANGE (0U - 602U)
#define CDN_FILEOK (0U - 606U)
#define CDN_TYPECHANGE (0U - 607U)
typedef struct _OFNOTIFYW
{
    NMHDR hdr;
    LPOPENFILENAMEW lpOFN;
    LPWSTR pszFile;
} OFNOTIFYW, *LPOFNOTIFYW;
BOOL GetOpenFileNameW(LPOPENFILENAMEW dialog);
BOOL GetSaveFileNameW(LPOPENFILENAMEW dialog);

#define FO_MOVE 0x0001
#define FO_COPY 0x0002
#define FO_DELETE 0x0003
#define FOF_NOCONFIRMATION 0x0010
#define FOF_ALLOWUNDO 0x0040
typedef struct _SHFILEOPSTRUCTW
{
    HWND hwnd;
    UINT wFunc;
    LPCWSTR pFrom, pTo;
    WORD fFlags;
    BOOL fAnyOperationsAborted;
    LPVOID hNameMappings;
    LPCWSTR lpszProgressTitle;
} SHFILEOPSTRUCTW, *LPSHFILEOPSTRUCTW;
int SHFileOperationW(LPSHFILEOPSTRUCTW operation);
HINSTANCE ShellExecuteW(HWND owner, LPCWSTR verb, LPCWSTR file, LPCWSTR parameters, LPCWSTR directory, int show);

#define HORZRES 8
#define VERTRES 10
#define PHYSICALWIDTH 110
#define PHYSICALHEIGHT 111
#define PHYSICALOFFSETX 112
#define PHYSICALOFFSETY 113
#define PD_NOWARNING 0x00000080
#define PD_PRINTSETUP 0x00000040
#define PD_RETURNDC 0x00000100
#define PD_RETURNDEFAULT 0x00000400
#define PD_USEDEVMODECOPIESANDCOLLATE 0x00040000
#define PDERR_NODEVICES 0x1007
#define PDERR_NODEFAULTPRN 0x1008
typedef struct tagDEVNAMES
{
    WORD wDriverOffset, wDeviceOffset, wOutputOffset, wDefault;
} DEVNAMES, *LPDEVNAMES;
typedef struct _devicemodeW
{
    WORD dmSize, dmDriverExtra;
    short dmOrientation, dmPaperSize, dmCopies;
    LONG dmReserved;
} DEVMODEW, *LPDEVMODEW;
typedef struct tagPDW
{
    DWORD lStructSize;
    HWND hwndOwner;
    HGLOBAL hDevMode, hDevNames;
    HDC hDC;
    DWORD Flags;
    WORD nFromPage, nToPage, nMinPage, nMaxPage, nCopies;
    HINSTANCE hInstance;
} PRINTDLGW, *LPPRINTDLGW;
typedef struct _DOCINFOW
{
    int cbSize;
    LPCWSTR lpszDocName, lpszOutput, lpszDatatype;
    DWORD fwType;
} DOCINFOW, *LPDOCINFOW;
BOOL PrintDlgW(LPPRINTDLGW dialog);
HDC CreateDCW(LPCWSTR driver, LPCWSTR device, LPCWSTR port, const DEVMODEW* mode);
int StartDocW(HDC dc, const DOCINFOW* info);
int StartPage(HDC dc);
int EndPage(HDC dc);
int EndDoc(HDC dc);
int AbortDoc(HDC dc);

bool SalPosixCaptureScreen(HWND owner, int area, bool cursor, const std::function<void(const void* pixels, int stride, int cx, int cy)>& taken);
bool SalPosixWallpaper(int operation, LPCWSTR file);
std::wstring SalPosixWallpaperFolder();

HANDLE CreateEventW(LPSECURITY_ATTRIBUTES security, BOOL manualReset, BOOL initialState, LPCWSTR name);
BOOL SetEvent(HANDLE event);
BOOL ResetEvent(HANDLE event);
DWORD WaitForSingleObject(HANDLE object, DWORD milliseconds);
struct _CRITICAL_SECTION_POSIX
{
    std::recursive_mutex mutex;
};
typedef struct _CRITICAL_SECTION_POSIX CRITICAL_SECTION;
inline void InitializeCriticalSection(LPCRITICAL_SECTION) {}
inline void DeleteCriticalSection(LPCRITICAL_SECTION) {}
inline void EnterCriticalSection(LPCRITICAL_SECTION section) { section->mutex.lock(); }
inline void LeaveCriticalSection(LPCRITICAL_SECTION section) { section->mutex.unlock(); }

#define REPLACEFILE_IGNORE_MERGE_ERRORS 0x00000002
#define REPLACEFILE_IGNORE_ACL_ERRORS 0x00000004
#ifndef MOVEFILE_REPLACE_EXISTING
#define MOVEFILE_REPLACE_EXISTING 0x00000001
#endif
#ifndef MOVEFILE_COPY_ALLOWED
#define MOVEFILE_COPY_ALLOWED 0x00000002
#endif
#ifndef MOVEFILE_WRITE_THROUGH
#define MOVEFILE_WRITE_THROUGH 0x00000008
#endif
BOOL MoveFileExW(LPCWSTR source, LPCWSTR target, DWORD flags);
BOOL FlushFileBuffers(HANDLE file);
BOOL ReplaceFileW(LPCWSTR replaced, LPCWSTR replacement, LPCWSTR backup, DWORD flags, LPVOID exclude, LPVOID reserved);
typedef struct _WIN32_FILE_ATTRIBUTE_DATA
{
    DWORD dwFileAttributes;
    FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime;
    DWORD nFileSizeHigh, nFileSizeLow;
} WIN32_FILE_ATTRIBUTE_DATA, *LPWIN32_FILE_ATTRIBUTE_DATA;
typedef enum _GET_FILEEX_INFO_LEVELS
{
    GetFileExInfoStandard
} GET_FILEEX_INFO_LEVELS;
BOOL GetFileAttributesExW(LPCWSTR path, GET_FILEEX_INFO_LEVELS level, LPVOID data);

SIZE_T GlobalSize(HGLOBAL memory);
int GetDateFormatW(LCID locale, DWORD flags, const SYSTEMTIME* date, LPCWSTR format, LPWSTR text, int size);
int GetTimeFormatW(LCID locale, DWORD flags, const SYSTEMTIME* time, LPCWSTR format, LPWSTR text, int size);
