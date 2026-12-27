// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#ifdef _WIN32
#error "the POSIX plugin SDK vocabulary is for non-Windows builds"
#endif

#include "common/SalWinTypes.h"
#ifndef __fastcall
#define __fastcall
#endif

#define SAL_POSIX_WIN32_VOCABULARY 1
#include "common/SalCrt.h"

#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <cwctype>
#include <climits>
#include <string>

#ifndef __int8
#define __int8 char
#endif
#ifndef __int16
#define __int16 short
#endif
#ifndef __int32
#define __int32 int
#endif
#define near
#define far
#undef unix
#ifndef __forceinline
#define __forceinline inline
#endif
typedef char CHAR;
typedef short SHORT;
typedef unsigned short USHORT;
typedef uint32_t ULONG;
typedef int INT;
typedef unsigned char UCHAR;
typedef int64_t INT64;
typedef uint64_t UINT64;
typedef uint64_t DWORDLONG;
typedef uint64_t DWORD64;
typedef int32_t INT32;
typedef uint32_t UINT32;
typedef float FLOAT;
typedef BYTE BOOLEAN;
typedef char* LPSTR;
typedef const char* LPCSTR;
typedef char* PSTR;
typedef const char* PCSTR;
typedef wchar_t* PWSTR;
typedef const wchar_t* PCWSTR;
typedef BYTE* LPBYTE;
typedef BYTE* PBYTE;
typedef WORD* LPWORD;
typedef LONG* PLONG;
typedef unsigned char byte;
typedef LONG* LPLONG;
typedef DWORD* PDWORD;
typedef BOOL* LPBOOL;
typedef BOOL* PBOOL;
typedef int* LPINT;
typedef UINT* PUINT;
typedef void* PVOID;
typedef intptr_t INT_PTR;
typedef intptr_t SSIZE_T;
typedef size_t SIZE_T;
typedef intptr_t LRESULT;
typedef LONG HRESULT;
typedef LONG SCODE;
typedef DWORD COLORREF;
typedef DWORD LCID;
typedef WORD LANGID;
typedef WORD ATOM;
typedef DWORD ACCESS_MASK;
typedef wchar_t TCHAR;
typedef wchar_t* LPTSTR;
typedef const wchar_t* LPCTSTR;
typedef uint64_t QWORD;
#ifndef CONST
#define CONST const
#endif
#ifndef VOID
#define VOID void
#endif
#ifndef APIENTRY
#define APIENTRY
#endif
#ifndef PASCAL
#define PASCAL
#endif
#ifndef STDMETHODCALLTYPE
#define STDMETHODCALLTYPE
#endif
#ifndef __declspec
#define __declspec(x)
#endif
#ifndef _In_
#define _In_
#define _In_opt_
#define _Out_
#define _Out_opt_
#define _Inout_
#endif
#ifndef TEXT
#define TEXT(x) L##x
#define _T(x) L##x
#define _CRT_WIDE_(s) L##s
#define _CRT_WIDE(s) _CRT_WIDE_(s)
#define _ASSERT(e) ((void)0)
#define _ASSERTE(e) ((void)0)
#endif

#define SAL_POSIX_HANDLE(name) \
    struct name##__;           \
    typedef name##__* name
SAL_POSIX_HANDLE(HDC);
SAL_POSIX_HANDLE(HBITMAP);
SAL_POSIX_HANDLE(HMENU);
SAL_POSIX_HANDLE(HFONT);
SAL_POSIX_HANDLE(HBRUSH);
SAL_POSIX_HANDLE(HPEN);
SAL_POSIX_HANDLE(HRGN);
SAL_POSIX_HANDLE(HPALETTE);
SAL_POSIX_HANDLE(HCURSOR_DISTINCT);
SAL_POSIX_HANDLE(HACCEL);
SAL_POSIX_HANDLE(HMONITOR);
SAL_POSIX_HANDLE(HDROP);
SAL_POSIX_HANDLE(HGLOBAL_DISTINCT);
SAL_POSIX_HANDLE(HRSRC);
SAL_POSIX_HANDLE(HTREEITEM_DISTINCT);
SAL_POSIX_HANDLE(HDWP);
SAL_POSIX_HANDLE(HHOOK);
SAL_POSIX_HANDLE(HKL);
SAL_POSIX_HANDLE(HGDIOBJ_DISTINCT);
SAL_POSIX_HANDLE(HDESK);
SAL_POSIX_HANDLE(HWINSTA);
#undef SAL_POSIX_HANDLE
typedef HICON HCURSOR;
typedef void* HGDIOBJ;
typedef HANDLE HGLOBAL;
typedef HANDLE HLOCAL;
typedef HANDLE HTHEME;
typedef HANDLE* LPHANDLE;
typedef HANDLE* PHANDLE;
struct _TREEITEM;
typedef _TREEITEM* HTREEITEM;
struct _PSP;
typedef _PSP* HPROPSHEETPAGE;

typedef LRESULT(CALLBACK* WNDPROC)(HWND, UINT, WPARAM, LPARAM);
typedef INT_PTR(CALLBACK* DLGPROC)(HWND, UINT, WPARAM, LPARAM);
typedef void(CALLBACK* TIMERPROC)(HWND, UINT, UINT_PTR, DWORD);
typedef BOOL(CALLBACK* WNDENUMPROC)(HWND, LPARAM);
typedef DWORD(WINAPI* LPTHREAD_START_ROUTINE)(LPVOID);
HANDLE CreateThread(LPSECURITY_ATTRIBUTES security, size_t stackSize, LPTHREAD_START_ROUTINE entry,
                    LPVOID parameter, DWORD flags, LPDWORD threadId);

typedef struct tagPOINT
{
    LONG x, y;
} POINT, *PPOINT, *LPPOINT;
typedef struct tagSIZE
{
    LONG cx, cy;
} SIZE, *PSIZE, *LPSIZE;
typedef struct tagRECT
{
    LONG left, top, right, bottom;
} RECT, *PRECT, *LPRECT;
typedef const RECT* LPCRECT;
typedef struct tagMSG
{
    HWND hwnd;
    UINT message;
    WPARAM wParam;
    LPARAM lParam;
    DWORD time;
    POINT pt;
} MSG, *LPMSG;
typedef struct tagLOGFONTW
{
    LONG lfHeight, lfWidth, lfEscapement, lfOrientation, lfWeight;
    BYTE lfItalic, lfUnderline, lfStrikeOut, lfCharSet, lfOutPrecision, lfClipPrecision, lfQuality, lfPitchAndFamily;
    WCHAR lfFaceName[32];
} LOGFONTW, *LPLOGFONTW, LOGFONT, *LPLOGFONT;
typedef struct _SYSTEMTIME* LPSYSTEMTIME;
typedef struct _FILETIME* LPFILETIME;
typedef struct _OSVERSIONINFOEXW
{
    DWORD dwOSVersionInfoSize, dwMajorVersion, dwMinorVersion, dwBuildNumber, dwPlatformId;
    WCHAR szCSDVersion[128];
    WORD wServicePackMajor, wServicePackMinor, wSuiteMask;
    BYTE wProductType, wReserved;
} OSVERSIONINFOEXW, *LPOSVERSIONINFOEXW, OSVERSIONINFOEX, *LPOSVERSIONINFOEX;
typedef struct tagHELPINFO
{
    UINT cbSize;
    int iContextType, iCtrlId;
    HANDLE hItemHandle;
    DWORD_PTR dwContextId;
    POINT MousePos;
} HELPINFO, *LPHELPINFO;
typedef struct _NETRESOURCEW
{
    DWORD dwScope, dwType, dwDisplayType, dwUsage;
    LPWSTR lpLocalName, lpRemoteName, lpComment, lpProvider;
} NETRESOURCEW, *LPNETRESOURCEW, NETRESOURCE, *LPNETRESOURCE;
typedef UINT_PTR(CALLBACK* LPOFNHOOKPROC)(HWND, UINT, WPARAM, LPARAM);
typedef struct tagOFNW
{
    DWORD lStructSize;
    HWND hwndOwner;
    HINSTANCE hInstance;
    LPCWSTR lpstrFilter;
    LPWSTR lpstrCustomFilter;
    DWORD nMaxCustFilter, nFilterIndex;
    LPWSTR lpstrFile;
    DWORD nMaxFile;
    LPWSTR lpstrFileTitle;
    DWORD nMaxFileTitle;
    LPCWSTR lpstrInitialDir, lpstrTitle;
    DWORD Flags;
    WORD nFileOffset, nFileExtension;
    LPCWSTR lpstrDefExt;
    LPARAM lCustData;
    LPOFNHOOKPROC lpfnHook;
    LPCWSTR lpTemplateName;
    void* pvReserved;
    DWORD dwReserved, FlagsEx;
} OPENFILENAMEW, *LPOPENFILENAMEW, OPENFILENAME, *LPOPENFILENAME;
typedef struct _SHITEMID
{
    USHORT cb;
    BYTE abID[1];
} SHITEMID;
typedef struct _ITEMIDLIST
{
    SHITEMID mkid;
} ITEMIDLIST, *LPITEMIDLIST, *PIDLIST_ABSOLUTE;
typedef const ITEMIDLIST* LPCITEMIDLIST;
typedef const ITEMIDLIST* PCIDLIST_ABSOLUTE;
typedef struct _CRITICAL_SECTION_POSIX* LPCRITICAL_SECTION;
#define EXCEPTION_MAXIMUM_PARAMETERS 15
#define EXCEPTION_ACCESS_VIOLATION 0xC0000005u
#define EXCEPTION_IN_PAGE_ERROR 0xC0000006u
typedef struct _EXCEPTION_RECORD
{
    DWORD ExceptionCode, ExceptionFlags;
    struct _EXCEPTION_RECORD* ExceptionRecord;
    void* ExceptionAddress;
    DWORD NumberParameters;
    ULONG_PTR ExceptionInformation[EXCEPTION_MAXIMUM_PARAMETERS];
} EXCEPTION_RECORD, *PEXCEPTION_RECORD;
typedef struct _EXCEPTION_POINTERS
{
    PEXCEPTION_RECORD ExceptionRecord;
    void* ContextRecord;
} EXCEPTION_POINTERS, *PEXCEPTION_POINTERS, *LPEXCEPTION_POINTERS;
typedef struct _SECURITY_DESCRIPTOR
{
    BYTE Revision;
} SECURITY_DESCRIPTOR, *PSECURITY_DESCRIPTOR;
typedef struct tagBITMAPINFOHEADER
{
    DWORD biSize;
    LONG biWidth, biHeight;
    WORD biPlanes, biBitCount;
    DWORD biCompression, biSizeImage;
    LONG biXPelsPerMeter, biYPelsPerMeter;
    DWORD biClrUsed, biClrImportant;
} BITMAPINFOHEADER, *LPBITMAPINFOHEADER;
typedef struct tagRGBQUAD
{
    BYTE rgbBlue, rgbGreen, rgbRed, rgbReserved;
} RGBQUAD;
typedef struct tagBITMAPINFO
{
    BITMAPINFOHEADER bmiHeader;
    RGBQUAD bmiColors[1];
} BITMAPINFO, *LPBITMAPINFO;
typedef struct tagDRAWITEMSTRUCT* LPDRAWITEMSTRUCT;
typedef struct tagMEASUREITEMSTRUCT* LPMEASUREITEMSTRUCT;
typedef struct tagNMHDR
{
    HWND hwndFrom;
    UINT_PTR idFrom;
    UINT code;
} NMHDR, *LPNMHDR;
#pragma pack(push, 2)
struct DLGTEMPLATE
{
    DWORD style, dwExtendedStyle;
    WORD cdit;
    short x, y, cx, cy;
};
#pragma pack(pop)
typedef struct DLGTEMPLATE* LPDLGTEMPLATE;
typedef const struct DLGTEMPLATE* LPCDLGTEMPLATE;
typedef struct _PROPSHEETPAGEW* LPPROPSHEETPAGEW;
typedef struct _PROPSHEETPAGEW PROPSHEETPAGE;
typedef int(CALLBACK* PFNPROPSHEETCALLBACK)(HWND, UINT, LPARAM);
typedef struct tagCMINVOKECOMMANDINFO* LPCMINVOKECOMMANDINFO;
typedef struct tagTCITEMW* LPTCITEMW;
typedef struct _STARTUPINFOW* LPSTARTUPINFOW;
typedef struct _PROCESS_INFORMATION* LPPROCESS_INFORMATION;
typedef struct tagWINDOWPLACEMENT* LPWINDOWPLACEMENT;
typedef struct _BY_HANDLE_FILE_INFORMATION* LPBY_HANDLE_FILE_INFORMATION;
typedef struct _WIN32_FIND_DATAW* LPWIN32_FIND_DATAW;
typedef struct _WIN32_FIND_DATAW WIN32_FIND_DATA;
typedef struct _WIN32_FIND_DATAW* LPWIN32_FIND_DATA;
typedef struct _SECURITY_ATTRIBUTES* LPSECURITY_ATTRIBUTES;
typedef struct _OVERLAPPED* LPOVERLAPPED;

struct IUnknown;
struct IDataObject;
struct IDropSource;
struct IDropTarget;
struct IContextMenu;
struct IContextMenu2;
struct IContextMenu3;
struct IShellFolder;
struct IStream;
struct IStorage;
struct ITaskbarList3;
struct IWebBrowser2;
struct IEnumSTATPROPSTG;
typedef GUID IID;
typedef GUID CLSID;
typedef const GUID& REFIID;
typedef const GUID& REFCLSID;
typedef const GUID& REFGUID;
HRESULT CoCreateGuid(GUID* guid);

#ifndef MAKEWORD
#define MAKEWORD(a, b) ((WORD)(((BYTE)((DWORD_PTR)(a) & 0xff)) | ((WORD)((BYTE)((DWORD_PTR)(b) & 0xff))) << 8))
#define MAKELONG(a, b) ((LONG)(((WORD)((DWORD_PTR)(a) & 0xffff)) | ((DWORD)((WORD)((DWORD_PTR)(b) & 0xffff))) << 16))
#define LOWORD(l) ((WORD)((DWORD_PTR)(l) & 0xffff))
#define HIWORD(l) ((WORD)((((DWORD_PTR)(l)) >> 16) & 0xffff))
#define LOBYTE(w) ((BYTE)((DWORD_PTR)(w) & 0xff))
#define HIBYTE(w) ((BYTE)((((DWORD_PTR)(w)) >> 8) & 0xff))
#endif
#ifndef MAKEINTRESOURCEW
#define MAKEINTRESOURCEW(i) ((LPWSTR)((ULONG_PTR)((WORD)(i))))
#define MAKEINTRESOURCE MAKEINTRESOURCEW
#define IS_INTRESOURCE(r) ((((ULONG_PTR)(r)) >> 16) == 0)
#endif
#define RGB(r, g, b) ((COLORREF)(((BYTE)(r) | ((WORD)((BYTE)(g)) << 8)) | (((DWORD)(BYTE)(b)) << 16)))
#define GetRValue(rgb) (LOBYTE(rgb))
#define GetGValue(rgb) (LOBYTE(((WORD)(rgb)) >> 8))
#define GetBValue(rgb) (LOBYTE((rgb) >> 16))
#define FACILITY_WIN32 7
#define S_OK ((HRESULT)0)
#define S_FALSE ((HRESULT)1)
#define E_FAIL ((HRESULT)0x80004005L)
#define E_UNEXPECTED ((HRESULT)0x8000ffffL)
#define E_NOTIMPL ((HRESULT)0x80004001L)
#define E_OUTOFMEMORY ((HRESULT)0x8007000EL)
#define E_INVALIDARG ((HRESULT)0x80070057L)
#define SUCCEEDED(hr) (((HRESULT)(hr)) >= 0)
#define FAILED(hr) (((HRESULT)(hr)) < 0)
#define HRESULT_CODE(hr) ((hr) & 0xFFFF)
#define HRESULT_FACILITY(hr) (((hr) >> 16) & 0x1FFF)
#ifndef HRESULT_FROM_WIN32
constexpr HRESULT HRESULT_FROM_WIN32(HRESULT code)
{
    return code <= 0 ? code : static_cast<HRESULT>((code & 0xFFFF) | (FACILITY_WIN32 << 16) | 0x80000000u);
}
#endif
#define CLSCTX_INPROC_SERVER 0x1
#define _TRUNCATE ((size_t)-1)
#define DLL_PROCESS_DETACH 0
#define DLL_PROCESS_ATTACH 1
#define DLL_THREAD_ATTACH 2
#define DLL_THREAD_DETACH 3
#define VER_MAJORVERSION 0x0000002
#define VER_MINORVERSION 0x0000001
#define VER_SERVICEPACKMAJOR 0x0000020
#define VER_GREATER_EQUAL 3
#define VER_EQUAL 1
#define VER_GREATER 2
#define VER_BUILDNUMBER 0x0000004
#define VER_PLATFORMID 0x0000008
#define VER_SERVICEPACKMINOR 0x0000010
#define VER_SUITENAME 0x0000040
#define VER_PRODUCT_TYPE 0x0000080
#define MAXWORD 0xffff
#define MAXBYTE 0xff
#define FNERR_BUFFERTOOSMALL 0x3003
#define FNERR_INVALIDFILENAME 0x3002
#define ERROR_BUFFER_OVERFLOW 111
#define ERROR_OPERATION_ABORTED 995
#define ERROR_INVALID_ADDRESS 487
#define ERROR_BAD_FORMAT 11
#define ERROR_READ_FAULT 30
#define ERROR_NEGATIVE_SEEK 131
#define ERROR_LOCK_VIOLATION 33
#define ERROR_DEV_NOT_EXIST 55
#define ERROR_UNRECOGNIZED_VOLUME 1005
#define ERROR_FILE_CORRUPT 1392
#define ERROR_DISK_CORRUPT 1393
#define ERROR_NO_DATA 232
#define ERROR_TIMEOUT 1460
#define ERROR_BAD_ARGUMENTS 160
#define ERROR_UNEXP_NET_ERR 59
#define ERROR_INTERNAL_ERROR 1359
#define INVALID_SET_FILE_POINTER ((DWORD)-1)
#define INVALID_FILE_SIZE ((DWORD)0xFFFFFFFF)
#define FILE_FLAG_WRITE_THROUGH 0x80000000
#define FILE_FLAG_OVERLAPPED 0x40000000
#define FILE_FLAG_NO_BUFFERING 0x20000000
#define FILE_FLAG_RANDOM_ACCESS 0x10000000
#define FILE_FLAG_DELETE_ON_CLOSE 0x04000000
#define FILE_FLAG_OPEN_REPARSE_POINT 0x00200000
#define FILE_ATTRIBUTE_DEVICE 0x00000040
#define FILE_ATTRIBUTE_INTEGRITY_STREAM 0x00008000
#define FILE_ATTRIBUTE_VIRTUAL 0x00010000
#define FILE_ATTRIBUTE_NO_SCRUB_DATA 0x00020000
#define FILE_ATTRIBUTE_PINNED 0x00080000
#define FILE_ATTRIBUTE_UNPINNED 0x00100000
#define DELETE 0x00010000L
#define SYNCHRONIZE 0x00100000L
#define GENERIC_EXECUTE 0x20000000L
#define GENERIC_ALL 0x10000000L
#define FILE_READ_ATTRIBUTES 0x0080
#define FILE_WRITE_ATTRIBUTES 0x0100
#define FILE_READ_DATA 0x0001
#define FILE_WRITE_DATA 0x0002
#define FILE_APPEND_DATA 0x0004
#define STATUS_ACCESS_VIOLATION ((DWORD)0xC0000005L)
#define EXCEPTION_EXECUTE_HANDLER 1
#define EXCEPTION_CONTINUE_SEARCH 0
#define IDOK 1
#define IDCANCEL 2
#define IDABORT 3
#define IDRETRY 4
#define IDIGNORE 5
#define IDYES 6
#define IDNO 7
#define IDCLOSE 8
#define IDHELP 9
#define IDTRYAGAIN 10
#define IDCONTINUE 11
#define MB_OK 0x00000000L
#define MB_OKCANCEL 0x00000001L
#define MB_ABORTRETRYIGNORE 0x00000002L
#define MB_YESNOCANCEL 0x00000003L
#define MB_YESNO 0x00000004L
#define MB_RETRYCANCEL 0x00000005L
#define MB_CANCELTRYCONTINUE 0x00000006L
#define MB_ICONHAND 0x00000010L
#define MB_ICONQUESTION 0x00000020L
#define MB_ICONEXCLAMATION 0x00000030L
#define MB_ICONASTERISK 0x00000040L
#define MB_ICONERROR MB_ICONHAND
#define MB_ICONSTOP MB_ICONHAND
#define MB_ICONWARNING MB_ICONEXCLAMATION
#define MB_ICONINFORMATION MB_ICONASTERISK
#define MB_DEFBUTTON1 0x00000000L
#define MB_DEFBUTTON2 0x00000100L
#define MB_DEFBUTTON3 0x00000200L
#define MB_DEFBUTTON4 0x00000300L
#define MB_APPLMODAL 0x00000000L
#define MB_SYSTEMMODAL 0x00001000L
#define MB_TASKMODAL 0x00002000L
#define MB_HELP 0x00004000L
#define MB_SETFOREGROUND 0x00010000L
#define MB_TOPMOST 0x00040000L
#define MB_TYPEMASK 0x0000000FL
#define MB_ICONMASK 0x000000F0L
#define MB_DEFMASK 0x00000F00L
#define WM_USER 0x0400
#define WM_APP 0x8000
#define WM_NULL 0x0000
#define WM_CLOSE 0x0010
#define WM_COMMAND 0x0111
#define WM_INITMENU 0x0116
inline HRESULT CoInitialize(void*) { return 0; }
inline HRESULT CoInitializeEx(void*, DWORD) { return 0; }
inline void CoUninitialize() {}
#define WM_MENUSELECT 0x011F
#define WM_ENTERSIZEMOVE 0x0231
#define WM_EXITSIZEMOVE 0x0232
#define WM_INITDIALOG 0x0110
#define WM_TIMER 0x0113
#define WM_DESTROY 0x0002
#define WM_SETTEXT 0x000C
#define WM_NOTIFY 0x004E
#define WM_HELP 0x0053
#define WM_KEYDOWN 0x0100
#define WM_SYSKEYDOWN 0x0104
#define WM_CHAR 0x0102
#define WM_QUIT 0x0012
#define WM_DRAWITEM 0x002B
#define WM_MEASUREITEM 0x002C
#define WM_SIZE 0x0005
#define WM_SETFONT 0x0030
#define WM_GETFONT 0x0031
#define WM_PAINT 0x000F
#define WM_ERASEBKGND 0x0014
#define WM_CONTEXTMENU 0x007B
#define WM_SYSCOLORCHANGE 0x0015
#define WM_USER_CFGCHANGED (WM_APP + 1)
#define SW_SHOWNOACTIVATE 4
#define SW_SHOWMINNOACTIVE 7
#define SW_SHOWNA 8
#define SW_RESTORE 9
#define SW_MINIMIZE 6
#define SW_MAXIMIZE 3
#define VK_BACK 0x08
#define VK_TAB 0x09
#define VK_RETURN 0x0D
#define VK_SHIFT 0x10
#define VK_CONTROL 0x11
#define VK_MENU 0x12
#define VK_RMENU 0xA5
#define VK_OEM_COMMA 0xBC
#define VK_OEM_PERIOD 0xBE
#define VK_ESCAPE 0x1B
#define VK_SPACE 0x20
#define VK_PRIOR 0x21
#define VK_NEXT 0x22
#define VK_END 0x23
#define VK_HOME 0x24
#define VK_LEFT 0x25
#define VK_UP 0x26
#define VK_RIGHT 0x27
#define VK_DOWN 0x28
#define VK_INSERT 0x2D
#define VK_DELETE 0x2E
#define VK_F1 0x70
#ifndef VK_ADD
#define VK_ADD 0x6B
#define VK_SUBTRACT 0x6D
#endif
#ifndef VK_OEM_PLUS
#define VK_OEM_PLUS 0xBB
#define VK_OEM_MINUS 0xBD
#endif
#define VK_F2 0x71
#define VK_F3 0x72
#define VK_F4 0x73
#define VK_F5 0x74
#define VK_F6 0x75
#define VK_F7 0x76
#define VK_F8 0x77
#define VK_F9 0x78
#define VK_F10 0x79
#define VK_F11 0x7A
#define VK_F12 0x7B
#define HOTKEYF_SHIFT 0x01
#define HOTKEYF_CONTROL 0x02
#define HOTKEYF_ALT 0x04
#define HOTKEYF_EXT 0x08
#define ILC_MASK 0x00000001
#define ILC_COLOR 0x00000000
#define ILC_COLOR4 0x00000004
#define ILC_COLOR8 0x00000008
#define ILC_COLOR16 0x00000010
#define ILC_COLOR24 0x00000018
#define ILC_COLOR32 0x00000020
#define CSTR_LESS_THAN 1
#define CSTR_EQUAL 2
#define CSTR_GREATER_THAN 3
#define LMEM_FIXED 0x0000
#define LMEM_ZEROINIT 0x0040
#define LPTR (LMEM_FIXED | LMEM_ZEROINIT)
#define GMEM_FIXED 0x0000
#define GMEM_MOVEABLE 0x0002
#define GMEM_ZEROINIT 0x0040
#define GHND (GMEM_MOVEABLE | GMEM_ZEROINIT)
#define GPTR (GMEM_FIXED | GMEM_ZEROINIT)
#define DRIVE_REMOTE_DISCONNECTED 99
#define MOVEFILE_REPLACE_EXISTING 0x00000001
#define MOVEFILE_COPY_ALLOWED 0x00000002
#define TIME_ZONE_ID_INVALID ((DWORD)0xFFFFFFFF)
#define WAIT_ABANDONED 0x00000080L
#define MAX_COMPUTERNAME_LENGTH 15
#define MAXDWORD 0xffffffff
#define MAXLONG 0x7fffffff
#define UNREFERENCED_PARAMETER(P) (void)(P)
#define __try try
#define __except(x) catch (...)
#define __finally catch (...)

DWORD GetLastError();
void SetLastError(DWORD error);
#define ZeroMemory(p, n) memset((p), 0, (n))
#define CopyMemory(d, s, n) memcpy((d), (s), (n))
#define MoveMemory(d, s, n) memmove((d), (s), (n))
#define FillMemory(d, n, c) memset((d), (c), (n))
DWORD GetTickCount();
ULONGLONG GetTickCount64();
void Sleep(DWORD milliseconds);
inline LONG InterlockedExchange(volatile LONG* target, LONG value) { return __atomic_exchange_n(target, value, __ATOMIC_SEQ_CST); }
inline LONG InterlockedIncrement(volatile LONG* target) { return __atomic_add_fetch(target, 1, __ATOMIC_SEQ_CST); }
inline LONG InterlockedDecrement(volatile LONG* target) { return __atomic_sub_fetch(target, 1, __ATOMIC_SEQ_CST); }
inline LONG InterlockedCompareExchange(volatile LONG* target, LONG exchange, LONG comparand)
{
    __atomic_compare_exchange_n(target, &comparand, exchange, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    return comparand;
}
#ifndef __assume
#define __assume(condition) \
    do \
    { \
        if (!(condition)) \
            __builtin_unreachable(); \
    } while (0)
#endif
#define SHGFI_LARGEICON 0x000000000
#define SHGFI_SMALLICON 0x000000001
#define SHGFI_OPENICON 0x000000002
#define SHGFI_SHELLICONSIZE 0x000000004
#define SHGFI_USEFILEATTRIBUTES 0x000000010
#define SHGFI_ICON 0x000000100
#define SHGFI_DISPLAYNAME 0x000000200
#define SHGFI_TYPENAME 0x000000400
#define SHGFI_SELECTED 0x000010000
#ifndef SAL_SHFILEINFOW_DEFINED
#define SAL_SHFILEINFOW_DEFINED
typedef struct _SHFILEINFOW
{
    HICON hIcon;
    int iIcon;
    DWORD dwAttributes;
    WCHAR szDisplayName[MAX_PATH];
    WCHAR szTypeName[80];
} SHFILEINFOW;
#endif
DWORD_PTR SHGetFileInfoW(LPCWSTR path, DWORD fileAttributes, SHFILEINFOW* info, UINT size, UINT flags);
UINT RegisterWindowMessageW(LPCWSTR name);
BOOL Beep(DWORD frequency, DWORD duration);
DWORD GetCurrentThreadId();
DWORD GetCurrentProcessId();
HANDLE GetCurrentThread();
HANDLE GetCurrentProcess();
BOOL CloseHandle(HANDLE handle);
DWORDLONG VerSetConditionMask(DWORDLONG mask, DWORD typeMask, BYTE condition);
BOOL VerifyVersionInfoW(LPOSVERSIONINFOEXW info, DWORD typeMask, DWORDLONG conditionMask);
DWORD GetModuleFileNameW(HMODULE module, LPWSTR buffer, DWORD size);
HMODULE GetModuleHandleW(LPCWSTR name);
FARPROC GetProcAddress(HMODULE module, LPCSTR name);
DWORD GetShortPathNameW(LPCWSTR longPath, LPWSTR shortPath, DWORD size);
UINT GetSystemDirectoryW(LPWSTR buffer, UINT size);
UINT GetWindowsDirectoryW(LPWSTR buffer, UINT size);
BOOL GetVolumePathNameW(LPCWSTR fileName, LPWSTR volumePath, DWORD size);
DWORD ExpandEnvironmentStringsW(LPCWSTR source, LPWSTR destination, DWORD size);
DWORD GetEnvironmentVariableW(LPCWSTR name, LPWSTR buffer, DWORD size);
DWORD GetTempPathW(DWORD size, LPWSTR buffer);
DWORD CommDlgExtendedError();
int MultiByteToWideChar(UINT codePage, DWORD flags, LPCSTR text, int length, LPWSTR wide, int wideLength);
int WideCharToMultiByte(UINT codePage, DWORD flags, LPCWSTR wide, int wideLength, LPSTR text, int length, LPCSTR defaultChar,
                        LPBOOL usedDefault);
LPWSTR CharUpperW(LPWSTR text);
LPWSTR CharLowerW(LPWSTR text);
DWORD CharUpperBuffW(LPWSTR text, DWORD length);
DWORD CharLowerBuffW(LPWSTR text, DWORD length);
BOOL IsCharAlphaW(WCHAR ch);
BOOL IsCharAlphaNumericW(WCHAR ch);
int lstrlenW(LPCWSTR text);
int lstrlenA(LPCSTR text);
int lstrcmpiW(LPCWSTR a, LPCWSTR b);
int lstrcmpW(LPCWSTR a, LPCWSTR b);
LPWSTR lstrcpyW(LPWSTR d, LPCWSTR s);
LPWSTR lstrcpynW(LPWSTR d, LPCWSTR s, int n);
LPSTR lstrcpynA(LPSTR d, LPCSTR s, int n);
int CompareStringW(LCID locale, DWORD flags, LPCWSTR a, int an, LPCWSTR b, int bn);
HLOCAL LocalAlloc(UINT flags, SIZE_T bytes);
#define HEAP_NO_SERIALIZE 0x00000001
#define HEAP_ZERO_MEMORY 0x00000008
HANDLE HeapCreate(DWORD options, SIZE_T initialSize, SIZE_T maximumSize);
BOOL HeapDestroy(HANDLE heap);
LPVOID HeapAlloc(HANDLE heap, DWORD flags, SIZE_T bytes);
BOOL HeapFree(HANDLE heap, DWORD flags, LPVOID memory);
HANDLE GetProcessHeap();
HLOCAL LocalFree(HLOCAL memory);
HGLOBAL GlobalAlloc(UINT flags, SIZE_T bytes);
HGLOBAL GlobalFree(HGLOBAL memory);
LPVOID GlobalLock(HGLOBAL memory);
BOOL GlobalUnlock(HGLOBAL memory);
BOOL FileTimeToLocalFileTime(const FILETIME* fileTime, LPFILETIME localFileTime);
BOOL LocalFileTimeToFileTime(const FILETIME* localFileTime, LPFILETIME fileTime);
BOOL FileTimeToSystemTime(const FILETIME* fileTime, LPSYSTEMTIME systemTime);
BOOL SystemTimeToFileTime(const SYSTEMTIME* systemTime, LPFILETIME fileTime);
void GetSystemTime(LPSYSTEMTIME systemTime);
void GetLocalTime(LPSYSTEMTIME systemTime);
void GetSystemTimeAsFileTime(LPFILETIME fileTime);
BOOL DosDateTimeToFileTime(WORD fatDate, WORD fatTime, LPFILETIME fileTime);
BOOL FileTimeToDosDateTime(const FILETIME* fileTime, LPWORD fatDate, LPWORD fatTime);
LONG CompareFileTime(const FILETIME* a, const FILETIME* b);
void OutputDebugStringW(LPCWSTR text);
void OutputDebugStringA(LPCSTR text);
void DebugBreak();
DWORD GetFileAttributesW(LPCWSTR path);
BOOL SetFileAttributesW(LPCWSTR path, DWORD attributes);
HANDLE CreateFileW(LPCWSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security, DWORD disposition, DWORD flags,
                   HANDLE templateFile);
BOOL CreateDirectoryW(LPCWSTR path, LPSECURITY_ATTRIBUTES security);
BOOL RemoveDirectoryW(LPCWSTR path);
BOOL DeleteFileW(LPCWSTR path);
BOOL MoveFileW(LPCWSTR source, LPCWSTR target);
BOOL CopyFileW(LPCWSTR source, LPCWSTR target, BOOL failIfExists);
HANDLE FindFirstFileW(LPCWSTR pattern, LPWIN32_FIND_DATAW data);
BOOL FindNextFileW(HANDLE find, LPWIN32_FIND_DATAW data);
BOOL FindClose(HANDLE find);
BOOL GetFileSizeEx(HANDLE file, LARGE_INTEGER* size);
DWORD GetFileSize(HANDLE file, LPDWORD high);
BOOL SetFilePointerEx(HANDLE file, LARGE_INTEGER distance, LARGE_INTEGER* position, DWORD method);
BOOL ReadFile(HANDLE file, LPVOID buffer, DWORD count, LPDWORD read, LPOVERLAPPED overlapped);
BOOL WriteFile(HANDLE file, LPCVOID buffer, DWORD count, LPDWORD written, LPOVERLAPPED overlapped);
BOOL GetDiskFreeSpaceExW(LPCWSTR path, ULARGE_INTEGER* available, ULARGE_INTEGER* total, ULARGE_INTEGER* totalFree);
#define LOAD_WITH_ALTERED_SEARCH_PATH 0x00000008
bool SalPosixSystemPath(LPCWSTR path, std::string& systemPath);
HMODULE LoadLibraryExW(LPCWSTR path, HANDLE reserved, DWORD flags);
HMODULE LoadLibraryW(LPCWSTR path);
BOOL FreeLibrary(HMODULE module);
#define GetFileAttributes GetFileAttributesW
#define SetFileAttributes SetFileAttributesW
#define CreateDirectory CreateDirectoryW
#define RemoveDirectory RemoveDirectoryW
#define DeleteFile DeleteFileW
#define MoveFile MoveFileW
#define FindFirstFile FindFirstFileW
#define FindNextFile FindNextFileW
#define LoadLibrary LoadLibraryW
#define GetDiskFreeSpaceEx GetDiskFreeSpaceExW
#define LANG_ENGLISH 0x09
#define SUBLANG_ENGLISH_US 0x01
HWND GetDlgItem(HWND dialog, int id);
int GetWindowTextW(HWND window, LPWSTR text, int size);
int GetWindowTextLengthW(HWND window);
BOOL SetWindowTextW(HWND window, LPCWSTR text);
BOOL IsWindow(HWND window);
BOOL EnableWindow(HWND window, BOOL enable);
LRESULT SendMessageW(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
BOOL PostMessageW(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
HWND GetParent(HWND window);
HWND GetForegroundWindow();
HWND GetActiveWindow();
HWND GetFocus();
int MessageBoxW(HWND owner, LPCWSTR text, LPCWSTR caption, UINT type);
HCURSOR SetCursor(HCURSOR cursor);
HCURSOR LoadCursorW(HINSTANCE instance, LPCWSTR name);
BOOL DestroyIcon(HICON icon);
LRESULT DefWindowProcW(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
BOOL EndDialog(HWND dialog, INT_PTR result);
BOOL SetDlgItemTextW(HWND dialog, int id, LPCWSTR text);
UINT GetDlgItemTextW(HWND dialog, int id, LPWSTR text, int size);
BOOL CheckDlgButton(HWND dialog, int id, UINT check);
UINT IsDlgButtonChecked(HWND dialog, int id);
LRESULT SendDlgItemMessageW(HWND dialog, int id, UINT message, WPARAM wParam, LPARAM lParam);
HANDLE LoadImageW(HINSTANCE instance, LPCWSTR name, UINT type, int cx, int cy, UINT flags);
BOOL DeleteObject(HGDIOBJ object);
DWORD FormatMessageW(DWORD flags, LPCVOID source, DWORD messageId, DWORD languageId, LPWSTR buffer, DWORD size, va_list* args);
#define LoadImage LoadImageW
#define SendDlgItemMessage SendDlgItemMessageW
#define SetDlgItemText SetDlgItemTextW
#define GetDlgItemText GetDlgItemTextW
#define FormatMessage FormatMessageW
#define DefWindowProc DefWindowProcW
#define BST_UNCHECKED 0x0000
#define BST_CHECKED 0x0001
#define BN_CLICKED 0
#define DM_SETDEFID (WM_USER + 1)
#define IMAGE_BITMAP 0
#define IMAGE_ICON 1
#define LR_DEFAULTCOLOR 0x00000000
#define LR_SHARED 0x00008000
#define FORMAT_MESSAGE_ALLOCATE_BUFFER 0x00000100
#define FORMAT_MESSAGE_IGNORE_INSERTS 0x00000200
#define FORMAT_MESSAGE_FROM_SYSTEM 0x00001000
#define LANG_NEUTRAL 0x00
#define SUBLANG_DEFAULT 0x01
#define MAKELANGID(p, s) ((((WORD)(s)) << 10) | (WORD)(p))
#define Int32x32To64(a, b) ((LONGLONG)((LONG)(a)) * (LONGLONG)((LONG)(b)))
#define UInt32x32To64(a, b) ((ULONGLONG)((DWORD)(a)) * (ULONGLONG)((DWORD)(b)))
typedef int32_t __time32_t;
typedef int64_t __time64_t;
#ifdef __cplusplus
#include <type_traits>
template <class A, class B> constexpr typename std::common_type<A, B>::type max(A a, B b) { return a > b ? a : b; }
template <class A, class B> constexpr typename std::common_type<A, B>::type min(A a, B b) { return a < b ? a : b; }
#endif
#define IDC_WAIT MAKEINTRESOURCEW(32514)
#define IDC_ARROW MAKEINTRESOURCEW(32512)
#define SendMessage SendMessageW
#define PostMessage PostMessageW
#define MessageBox MessageBoxW
#define SetWindowText SetWindowTextW
#define GetWindowText GetWindowTextW
#define LoadCursor LoadCursorW
#define GetModuleFileName GetModuleFileNameW
#define GetModuleHandle GetModuleHandleW
#define OutputDebugString OutputDebugStringW
#define lstrlen lstrlenW
#define lstrcmpi lstrcmpiW
#define lstrcpyn lstrcpynW
#define CharUpper CharUpperW
#define CharLower CharLowerW
#define ExpandEnvironmentStrings ExpandEnvironmentStringsW
#define GetTempPath GetTempPathW
#define VerifyVersionInfo VerifyVersionInfoW

#include "SalWin32PosixWindows.h"
