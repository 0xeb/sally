// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdint>

typedef intptr_t (*SalWindowProc)(void* window, uint32_t message, uintptr_t wParam, intptr_t lParam);
typedef int (*SalWindowEnumProc)(void* window, intptr_t param);
struct HWND__;
using SalSubclassProc = intptr_t (*)(HWND__*, uint32_t, uintptr_t, intptr_t, uintptr_t, uintptr_t);
struct SalMenuItem
{
    uint32_t mask, type, state, id;
    void* submenu;
    const wchar_t* text;
};

struct SalWindowServices
{
    uint32_t version;
    intptr_t (*dialogBox)(void* module, int resId, void* parent, SalWindowProc proc, intptr_t param);
    intptr_t (*sendMessage)(void* window, uint32_t message, uintptr_t wParam, intptr_t lParam);
    void* (*dlgItem)(void* dialog, int id);
    int (*endDialog)(void* dialog, intptr_t result);
    int (*isWindow)(void* window);
    void* (*parent)(void* window);
    int (*ctrlId)(void* window);
    int (*enable)(void* window, int enable);
    int (*isEnabled)(void* window);
    int (*show)(void* window, int command);
    int (*isVisible)(void* window);
    void* (*setFocus)(void* window);
    void* (*focus)();
    void* (*activeWindow)();
    intptr_t (*windowLong)(void* window, int index);
    intptr_t (*setWindowLong)(void* window, int index, intptr_t value);
    int (*rect)(void* window, int client, int32_t rect[4]);
    int (*setPos)(void* window, int x, int y, int cx, int cy, uint32_t flags);
    int (*enumChildren)(void* parent, SalWindowEnumProc proc, intptr_t param);
    int (*className)(void* window, wchar_t* name, int size);
    int (*messageBox)(void* owner, const wchar_t* text, const wchar_t* caption, uint32_t type);
    void* (*beginPaint)(void* window, int32_t rect[4]);
    int (*fillRect)(void* surface, const int32_t rect[4], uint32_t color);
    int (*drawText)(void* surface, const wchar_t* text, int length, const int32_t rect[4], uint32_t format, uint32_t color,
                    int transparent, uint32_t background);
    uint32_t (*sysColor)(int index);
    void* (*menu)(void* window);
    int (*menuState)(void* menu, uint32_t item, int byPosition, int set, uint32_t state);
    int (*isUiThread)();
    void (*pumpEvents)(uint32_t milliseconds);

    void* (*createWindow)(void* parent, int kind, uint32_t style, uint32_t exStyle, const int32_t rect[4],
                          const wchar_t* text, SalWindowProc proc, intptr_t id);
    int (*destroyWindow)(void* window);
    int (*setText)(void* window, const wchar_t* text);
    int (*getText)(void* window, wchar_t* text, int size);
    int (*invalidate)(void* window, const int32_t rect[4]);
    int (*update)(void* window);
    int (*setTimer)(void* window, uintptr_t id, uint32_t milliseconds);
    int (*killTimer)(void* window, uintptr_t id);
    void* (*setCapture)(void* window);
    int (*postMessage)(void* window, uint32_t message, uintptr_t wParam, intptr_t lParam);
    int (*scrollBar)(void* window, int bar, int set, uint32_t mask, int32_t info[5], int show);
    int (*caret)(void* window, int op, int x, int y, int cx, int cy);
    int (*cursorPos)(int set, int32_t point[2]);
    int (*asyncKeyState)(int virtualKey);
    int (*setCursor)(void* window, int shape);
    int (*windowState)(void* window, int query);
    int (*scrollWindow)(void* window, int dx, int dy, const int32_t rect[4]);

    void* (*windowSurface)(void* window, int32_t rect[4]);
    void* (*createSurface)(int cx, int cy);
    void (*destroySurface)(void* surface);
    int (*fill)(void* surface, const int32_t clip[4], const int32_t rect[4], uint32_t color, int rop);
    int (*line)(void* surface, const int32_t clip[4], int x1, int y1, int x2, int y2, uint32_t color, int width, int style);
    int (*text)(void* surface, const int32_t clip[4], const struct SalFontSpec* font, int x, int y, const wchar_t* chars,
                int length, const int32_t* dx, uint32_t color, int opaque, uint32_t background, const int32_t opaqueRect[4]);
    int (*measure)(const struct SalFontSpec* font, const wchar_t* chars, int length, int32_t* cumulative, int32_t metrics[6]);
    int (*blit)(void* target, const int32_t clip[4], int x, int y, int cx, int cy, void* source, int sx, int sy, int scx,
                int scy);
    void (*runOnUiThread)(void (*fn)(void*), void* arg);
    void* (*createDialog)(void* module, int resId, void* parent, SalWindowProc proc, intptr_t param);
    void* (*loadImage)(const wchar_t* path, int32_t size[2]);
    void* (*loadMenu)(void* module, int resId);
    int (*setMenu)(void* window, void* menu);
    void* (*subMenu)(void* menu, int position);
    int (*trackPopup)(void* menu, int x, int y, void* window, int returnCommand);
    void* (*loadAccelerators)(void* module, int resId);
    int (*setAccelerators)(void* window, void* table);
    void* (*makeAccelerators)(const int32_t* keys, int count);
    int (*loadCursor)(const wchar_t* path);

    intptr_t (*propertySheet)(void* parent, const wchar_t* caption, const struct SalSheetPage* pages, int count, int start,
                              uint32_t flags, int (*callback)(void* sheet, uint32_t message, intptr_t lParam));

    int (*chooseFont)(void* owner, wchar_t face[32], int32_t* height, int32_t* weight, int32_t* italic, int fixedPitch,
                      int32_t* pointSize10);
    int (*chooseColor)(void* owner, uint32_t* color);
    int (*setSubclass)(void* window, SalSubclassProc proc, uintptr_t id, uintptr_t data);
    int (*getSubclass)(void* window, SalSubclassProc proc, uintptr_t id, uintptr_t* data);
    int (*removeSubclass)(void* window, SalSubclassProc proc, uintptr_t id);
    intptr_t (*nextSubclass)(void* window, uint32_t message, uintptr_t wParam, intptr_t lParam);
    void* (*createMenu)();
    int (*destroyMenu)(void* menu);
    int (*menuCount)(void* menu);
    uint32_t (*menuId)(void* menu, int position);
    int (*menuText)(void* menu, uint32_t item, int byPosition, wchar_t* text, int size);
    int (*writeMenuItem)(void* menu, uint32_t item, int byPosition, int insert, const SalMenuItem* value);
    uint32_t (*revealItem)(void* owner, const wchar_t* path);
    void* (*systemIcon)(int id, int size, int32_t outSize[2]);
    void* (*iconFile)(const wchar_t* path, int size, int32_t outSize[2]);
    void* (*fileIcon)(const wchar_t* path, int directory, int size, int32_t outSize[2]);
    void* (*alphaSurface)(int cx, int cy);
    int (*writeSurface)(void* surface, const void* pixels, int stride, int cx, int cy, int bottomUp);
    int (*trackLeave)(void* window);
    void* (*dibSurface)(void* pixels, int cx, int cy, int stride);
    int (*drainUiCalls)();
    int (*screens)(int index, int32_t monitor[4], int32_t work[4]);
    int (*fillPattern)(void* surface, const int32_t clip[4], const int32_t rect[4], const uint8_t rows[8], int originX,
                       int originY, uint32_t color, uint32_t background, int rop);
    int (*drawPixels)(void* surface, const int32_t clip[4], const int32_t target[4], const void* pixels, int stride, int cx,
                      int cy, const int32_t source[4], int smooth);
    int (*readSurface)(void* surface, void* pixels, int stride, int cx, int cy);
    int (*writeAlpha)(void* surface, int x, int y, const void* pixels, int stride, int cx, int cy);
    int (*acceptDrops)(void* window, int on);
    uint32_t (*clipboardSequence)();
    int (*clipboardListener)(void* window, int on);
    int (*clipboardPicture)(int32_t size[2], void* pixels, int stride);
    int (*setClipboardPicture)(const void* pixels, int stride, int cx, int cy);
    int (*hotKey)(void* window, int id, uint32_t modifiers, uint32_t key);
    int (*fileDialog)(void* owner, struct SalFileDialog* request);
    uint32_t (*moveToTrash)(void* owner, const wchar_t* path);
    uint32_t (*openExternal)(void* owner, const wchar_t* target);
    int (*dateTimeText)(int time, const int32_t fields[6], wchar_t* text, int size);
    void* (*getCapture)();
    int (*captureScreen)(void* owner, int area, int cursor, void (*taken)(void* arg, const void* pixels, int stride, int cx, int cy),
                         void* arg);
    int (*wallpaper)(int operation, const wchar_t* file);
    int (*wallpaperFolder)(wchar_t* path, int size);
    int (*choosePrinter)(void* owner, int setup, int from, uint32_t* error,
                         void (*named)(void* arg, const wchar_t* name, const wchar_t* place), void* arg);
    int (*printerCaps)(int printer, int32_t caps[8]);
    int (*printJob)(int printer, int operation, const wchar_t* name);
    int (*printPixels)(int printer, const int32_t target[4], const void* pixels, int stride, int cx, int cy, const int32_t source[4]);
    uint32_t (*statusBar)(void* pixels, int stride, int cx, int cy, const int32_t* panes, int count, int grip);
};

struct SalDroppedFiles
{
    const wchar_t* const* paths;
    int count;
    int x, y;
};

struct SalFileDialog
{
    int save;
    const wchar_t* title;
    const wchar_t* filter;
    const wchar_t* folder;
    const wchar_t* extension;
    int askOverwrite;
    int filterIndex;
    const wchar_t* file;
    void (*chosen)(void* arg, const wchar_t* path);
    void* arg;
    void* panelModule;
    int panelId;
    SalWindowProc panelProc;
    intptr_t panelParam;
};

struct SalSheetPage
{
    void* module;
    int resId;
    SalWindowProc proc;
    intptr_t param;
    const wchar_t* title;
};

struct SalImageList
{
    int cx, cy, count;
    void* surface;
    uint32_t mask;
    int hasMask;
    int alpha;
};

struct SalFontSpec
{
    const wchar_t* face;
    int height, weight, italic, underline, pitchAndFamily;
};

#define SAL_WM_SETFONTSPEC 0x03FEu
#define SAL_WM_SETICONSURFACE 0x03FDu
#define SAL_WM_MOVETOTRASH 0x03FCu

#define SAL_WINDOW_SERVICES_VERSION 12u
#define SAL_WINDOW_SERVICES_EXPORT "SalGetWindowServices"
typedef const SalWindowServices* (*SalGetWindowServicesFn)();
