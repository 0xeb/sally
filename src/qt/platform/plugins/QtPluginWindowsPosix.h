// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdint>
#include <functional>
#include <vector>

class QWidget;

struct SalFontSpec;
typedef intptr_t (*SalWindowProc)(void* window, uint32_t message, uintptr_t wParam, intptr_t lParam);
typedef int (*SalWindowEnumProc)(void* window, intptr_t param);

namespace sally::qt
{
class QtToolTip;
class QtGdiText;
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
int OwnLoadCursor(const wchar_t* path);
bool OwnSetMenuBar(void* window, QWidget* bar, int height);
struct OwnAccelerator
{
    int virtualKey = 0;
    int modifiers = 0;
    unsigned command = 0;
};
bool OwnSetAccelerators(void* window, const std::vector<OwnAccelerator>* table);
void SetToolTipSource(std::function<QtToolTip*()> source);
void OwnDestroyModuleWindows(const void* moduleBase);
bool EndRunningDialogs();
const QtGdiText& FontText(const SalFontSpec* font);
}
