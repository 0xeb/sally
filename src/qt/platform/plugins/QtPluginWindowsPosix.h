// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdint>
#include <functional>
#include <vector>

class QImage;
class QKeyEvent;
class QWidget;
struct SalFileDialog;
struct SalImageList;

struct SalFontSpec;
typedef intptr_t (*SalWindowProc)(void* window, uint32_t message, uintptr_t wParam, intptr_t lParam);
typedef int (*SalWindowEnumProc)(void* window, intptr_t param);

namespace sally::qt
{
class QtToolTip;
class QtGdiText;
struct QtFormatPictures;
}

namespace sally::qt::pluginwindows
{
bool OwnIsOwn(void* window);

intptr_t OwnSend(void* window, uint32_t message, uintptr_t wParam, intptr_t lParam);
void* OwnParent(void* window);
int OwnCtrlId(void* window);
int OwnEnable(void* window, int enable);
int OwnIsEnabled(void* window);
int OwnShow(void* window, int command);
int OwnIsVisible(void* window);
void* OwnSetFocus(void* window);
void* OwnFocus();
intptr_t OwnWindowLong(void* window, int index);
intptr_t OwnSetWindowLong(void* window, int index, intptr_t value);
int OwnRect(void* window, int client, int32_t rect[4]);
int OwnSetPos(void* window, int x, int y, int cx, int cy, uint32_t flags);
int OwnEnumChildren(void* parent, SalWindowEnumProc proc, intptr_t param);
int OwnClassName(void* window, wchar_t* name, int size);

void* OwnCreateWindow(void* parent, int kind, uint32_t style, uint32_t exStyle, const int32_t rect[4], const wchar_t* text,
                   SalWindowProc proc, intptr_t id);
int OwnDestroyWindow(void* window);
int OwnSetText(void* window, const wchar_t* text);
int OwnGetText(void* window, wchar_t* text, int size);
int OwnInvalidate(void* window, const int32_t rect[4]);
int OwnUpdate(void* window);
int OwnSetTimer(void* window, uintptr_t id, uint32_t milliseconds);
int OwnKillTimer(void* window, uintptr_t id);
void* OwnSetCapture(void* window);
void* OwnGetCapture();
int OwnPostMessage(void* window, uint32_t message, uintptr_t wParam, intptr_t lParam);
int OwnScrollBar(void* window, int bar, int set, uint32_t mask, int32_t info[5], int show);
int OwnCaret(void* window, int op, int x, int y, int cx, int cy);
int OwnCursorPos(int set, int32_t point[2]);
int OwnAsyncKeyState(int virtualKey);
int OwnSetCursor(void* window, int shape);
int OwnWindowState(void* window, int query);
int OwnScrollWindow(void* window, int dx, int dy, const int32_t rect[4]);
void* OwnWindowSurface(void* window, int32_t rect[4]);
void* OwnCreateSurface(int cx, int cy);
void OwnDestroySurface(void* surface);
QImage SurfaceCopy(void* surface);
QImage* SurfacePicture(void* surface);
int OwnFill(void* surface, const int32_t clip[4], const int32_t rect[4], uint32_t color, int rop);
int OwnLine(void* surface, const int32_t clip[4], int x1, int y1, int x2, int y2, uint32_t color, int width, int style);
int OwnText(void* surface, const int32_t clip[4], const SalFontSpec* font, int x, int y, const wchar_t* chars, int length,
         const int32_t* dx, uint32_t color, int opaque, uint32_t background, const int32_t opaqueRect[4]);
int OwnMeasure(const SalFontSpec* font, const wchar_t* chars, int length, int32_t* cumulative, int32_t metrics[6]);
int OwnBlit(void* target, const int32_t clip[4], int x, int y, int cx, int cy, void* source, int sx, int sy, int scx, int scy);
void OwnRunOnUiThread(void (*fn)(void*), void* arg);
void* OwnLoadImage(const wchar_t* path, int32_t size[2]);
void* OwnSystemIcon(int id, int size, int32_t outSize[2]);
void* OwnIconFile(const wchar_t* path, int size, int32_t outSize[2]);
void* OwnFileIcon(const wchar_t* path, int directory, int size, int32_t outSize[2]);
void* OwnAlphaSurface(int cx, int cy);
int OwnWriteSurface(void* surface, const void* pixels, int stride, int cx, int cy, int bottomUp);
int OwnTrackLeave(void* window);
void* OwnDibSurface(void* pixels, int cx, int cy, int stride);
int OwnDrainUiCalls();
bool OwnWindowless();
int OwnScreens(int index, int32_t monitor[4], int32_t work[4]);
int OwnFillPattern(void* surface, const int32_t clip[4], const int32_t rect[4], const uint8_t rows[8], int originX, int originY,
                   uint32_t color, uint32_t background, int rop);
int OwnDrawPixels(void* surface, const int32_t clip[4], const int32_t target[4], const void* pixels, int stride, int cx, int cy,
                  const int32_t source[4], int smooth);
uint32_t OwnStatusBar(void* pixels, int stride, int cx, int cy, const int32_t* panes, int count, int grip);
int OwnReadSurface(void* surface, void* pixels, int stride, int cx, int cy);
int OwnWriteAlpha(void* surface, int x, int y, const void* pixels, int stride, int cx, int cy);
int OwnAcceptDrops(void* window, int on);
uint32_t OwnClipboardSequence();
int OwnClipboardListener(void* window, int on);
int OwnClipboardPicture(int32_t size[2], void* pixels, int stride);
int OwnSetClipboardPicture(const void* pixels, int stride, int cx, int cy);
int OwnHotKey(void* window, int id, uint32_t modifiers, uint32_t key);
int OwnFileDialog(void* owner, SalFileDialog* request);
uint32_t OwnMoveToTrash(void* owner, const wchar_t* path);
uint32_t OwnOpenExternal(void* owner, const wchar_t* target);
int OwnCaptureScreen(void* owner, int area, int cursor, void (*taken)(void*, const void*, int, int, int), void* arg);
int OwnWallpaper(int operation, const wchar_t* file);
int OwnWallpaperFolder(wchar_t* path, int size);
int OwnChoosePrinter(void* owner, int setup, int from, uint32_t* error, void (*named)(void*, const wchar_t*, const wchar_t*), void* arg);
int OwnPrinterCaps(int printer, int32_t caps[8]);
int OwnPrintJob(int printer, int operation, const wchar_t* name);
int OwnPrintPixels(int printer, const int32_t target[4], const void* pixels, int stride, int cx, int cy, const int32_t source[4]);
int OwnDateTimeText(int time, const int32_t fields[6], wchar_t* text, int size);
void SetDatePictures(const QtFormatPictures& pictures);
int OwnLoadCursor(const wchar_t* path);
void* OwnEmbed(void* parent, QWidget* widget);
QWidget* OwnEmbedded(void* window);
int OwnVirtualKey(const QKeyEvent& e);
QWidget* OwnTopWidget(void* window);
QImage OwnListImage(const SalImageList* list, int index);
bool OwnSetMenuBar(void* window, QWidget* bar, int height);
struct OwnAccelerator
{
    int virtualKey = 0;
    int modifiers = 0;
    unsigned command = 0;
};
bool OwnSetAccelerators(void* window, const std::vector<OwnAccelerator>* table);
void OwnDestroyModuleWindows(const void* moduleBase);
bool EndRunningDialogs();
const QtGdiText& FontText(const SalFontSpec* font);
}
