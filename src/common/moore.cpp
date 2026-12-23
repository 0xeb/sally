// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#ifdef SALLY_SEARCH_ENGINES_STANDALONE
// without the native core (the Qt frontend): the types, the case table
#include "SalWinTypes.h" // <windows.h> on Windows
#include "SalText.h"
#include <cstdlib>
#include <cstring>
#include <limits.h>
#else
#include "precomp.h"

#include <windows.h>
#include <crtdbg.h>
#include <ostream>
#include <limits.h>
#include <commctrl.h> // I need LPCOLORMAP
#endif

#if defined(_DEBUG) && defined(_MSC_VER) && !defined(SALLY_SEARCH_ENGINES_STANDALONE) // without passing file+line to 'new' operator, list of memory leaks shows only 'crtdbg.h(552)'
#define new new (_NORMAL_BLOCK, __FILE__, __LINE__)
#endif

#pragma warning(3 : 4706) // warning C4706: assignment within conditional expression

#ifdef SALLY_SEARCH_ENGINES_STANDALONE
#define TRACE_E(text)
// the case table the byte engines fold through, filled as str.cpp's InitializeCase fills it
BYTE LowerCase[256];
#include "moore.h"

namespace
{
struct CLowerCaseTable
{
    CLowerCaseTable()
    {
        for (int i = 0; i < 256; i++)
            LowerCase[i] = (char)(UINT_PTR)SalCharLowerA((char*)(UINT_PTR)i);
    }
} LowerCaseTable;
}
#else
#include "trace.h"
#include "messages.h"
#include "handles.h"

#include "str.h"
#include "moore.h"
#endif

//
// ****************************************************************************
// Initialize
// calculation of Fail1 and Fail2 arrays
//

BOOL CSearchData::Initialize()
{
    if (Pattern == NULL || Length == 0)
    {
        TRACE_E("Empty search pattern.");
        return FALSE;
    }

    if (Fail1 == NULL)
        Fail1 = new int[256];
    if (Fail1 == NULL)
    {
        TRACE_E("Low memory for searching.");
        return FALSE;
    }

    if (Fail2 == NULL)
        Fail2 = new int[Length + 1];
    if (Fail2 == NULL)
    {
        delete[] (Fail1);
        Fail1 = NULL;
        TRACE_E("Low memory for searching.");
        return FALSE;
    }

    int* f = new int[Length + 1];
    if (f == NULL)
    {
        delete[] (Fail1);
        Fail1 = NULL;
        delete[] (Fail2);
        Fail2 = NULL;
        TRACE_E("Low memory for searching.");
        return FALSE;
    }

    int i;
    for (i = 0; i < 256; i++)
        Fail1[i] = Length;
    for (i = Length; i > 0; i--)
    {
        if (Fail1[Pattern[i - 1]] == Length)
            Fail1[Pattern[i - 1]] = Length - i;
        Fail2[i - 1] = 2 * Length - i;
    }
    Fail2[Length] = Length - 1; // filled in, the algorithm accesses this value, further not needed

    i = Length;
    int t = Length + 1;
    while (i > 0)
    {
        f[i - 1] = t;
        while (t <= Length && Pattern[i - 1] != Pattern[t - 1])
        {
            Fail2[t - 1] = Minimum(Fail2[t - 1], Length - i);
            t = f[t - 1];
        }
        i--;
        t--;
    }

    for (i = 0; i < t; i++)
        Fail2[i] = Minimum(Fail2[i], Length + t - i - 1);

    i = f[t - 1];
    if (t <= Length)
    {
        while (1)
        {
            while (t <= i)
            {
                Fail2[t - 1] = Minimum(Fail2[t - 1], i - t + Length);
                t++;
            }
            if (t > Length)
                break;
            i = f[i - 1];
        }
    }

    delete[] (f);

    return TRUE;
}

void CSearchData::Clear() noexcept
{
    if (Fail1 != NULL)
        delete[] (Fail1);
    if (Fail2 != NULL)
        delete[] (Fail2);
    if (Pattern != NULL)
        free(Pattern);
    if (OriginalPattern != NULL)
        free(OriginalPattern);
    Pattern = NULL;
    Fail1 = Fail2 = NULL;
    OriginalPattern = NULL;
    Length = 0;
    Flags = 0;
}

void CSearchData::SetFlags(WORD flags)
{
    Flags = flags;
    if (OriginalPattern == NULL || Length <= 0)
    {
        TRACE_E("Empty search pattern.");
        return;
    }
    if (Pattern == NULL)
        Pattern = (char*)malloc(Length + 1);
    if (Pattern == NULL)
    {
        TRACE_E("Low memory for searching.");
        return;
    }
    if (OriginalPattern != NULL)
        if (Flags & sfForward)
            memcpy(Pattern, OriginalPattern, Length + 1);
        else
        {
            char* s = Pattern;
            const char* s2 = OriginalPattern + Length - 1;
            int c = Length;
            while (c--)
                *s++ = *s2--;
            *s = 0;
        }

    if ((Flags & sfCaseSensitive) == 0)
    {
        char* s = Pattern;
        int c = Length;
        while (c--)
        {
            *s = LowerCase[*s];
            s++;
        }
    }
    Initialize();
}

void CSearchData::Set(const char* pattern, WORD flags)
{
    Clear();
    if (pattern == NULL)
        return;
    Length = (int)strlen(pattern);
    if (Length == 0)
        return;
    OriginalPattern = (char*)malloc(Length + 1);
    if (OriginalPattern != NULL)
    {
        memcpy(OriginalPattern, pattern, Length);
        OriginalPattern[Length] = 0; // for compatibility with a normal string
    }
    SetFlags(flags);
}

void CSearchData::Set(const char* pattern, const int length, WORD flags)
{
    Clear();
    if (pattern == NULL || length <= 0)
        return;
    Length = length;
    OriginalPattern = (char*)malloc(Length + 1);
    if (OriginalPattern != NULL)
    {
        memcpy(OriginalPattern, pattern, Length);
        OriginalPattern[Length] = 0; // for compatibility with a normal string
    }
    SetFlags(flags);
}
