// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "chm_lib.h"

#include <stdlib.h>
#include <wchar.h>

static size_t Utf8Length(const wchar_t* name)
{
    size_t n = 0;
    for (; *name != L'\0'; name++)
        n += *name < 0x80 ? 1 : *name < 0x800 ? 2 : *name < 0x10000 ? 3 : 4;
    return n;
}

__attribute__((visibility("default"))) struct chmFile* chm_open_w(const wchar_t* filename)
{
    if (filename == NULL)
        return NULL;
    char* bytes = (char*)malloc(Utf8Length(filename) + 1);
    if (bytes == NULL)
        return NULL;
    char* out = bytes;
    for (const wchar_t* c = filename; *c != L'\0'; c++)
    {
        unsigned long v = (unsigned long)*c;
        if (v < 0x80)
            *out++ = (char)v;
        else if (v < 0x800)
        {
            *out++ = (char)(0xC0 | (v >> 6));
            *out++ = (char)(0x80 | (v & 0x3F));
        }
        else if (v < 0x10000)
        {
            *out++ = (char)(0xE0 | (v >> 12));
            *out++ = (char)(0x80 | ((v >> 6) & 0x3F));
            *out++ = (char)(0x80 | (v & 0x3F));
        }
        else
        {
            *out++ = (char)(0xF0 | (v >> 18));
            *out++ = (char)(0x80 | ((v >> 12) & 0x3F));
            *out++ = (char)(0x80 | ((v >> 6) & 0x3F));
            *out++ = (char)(0x80 | (v & 0x3F));
        }
    }
    *out = '\0';
    struct chmFile* opened = chm_open(bytes);
    free(bytes);
    return opened;
}
