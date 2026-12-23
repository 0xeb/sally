// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The search objects a plugin gets from CSalamanderGeneral (AllocSalamanderBMSearchData, AllocSalamanderREGEXPSearchData).
// Include it after the plugin SDK (spl_gen.h)

extern BYTE LowerCase[256]; // the byte engines' case table (common/str.cpp, or moore.cpp without it)
#include "moore.h"
#include "regexp.h"

class CSalamanderBMSearchDataImp : public CSalamanderBMSearchData
{
protected:
    CSearchData Moore;

public:
    CSalamanderBMSearchDataImp() : Moore() {}

    virtual void WINAPI Set(const char* pattern, WORD flags) { Moore.Set(pattern, flags); }
    virtual void WINAPI Set(const char* pattern, const int length, WORD flags) { Moore.Set(pattern, length, flags); }
    virtual void WINAPI SetFlags(WORD flags) { Moore.SetFlags(flags); }
    virtual int WINAPI GetLength() const { return Moore.GetLength(); }
    virtual const char* WINAPI GetPattern() const { return Moore.GetPattern(); }
    virtual BOOL WINAPI IsGood() const { return Moore.IsGood(); }
    virtual int WINAPI SearchForward(const char* text, int length, int start) { return Moore.SearchForward(text, length, start); }
    virtual int WINAPI SearchBackward(const char* text, int length) { return Moore.SearchBackward(text, length); }
};

class CSalamanderREGEXPSearchDataImp : public CSalamanderREGEXPSearchData
{
protected:
    CRegularExpression REGEXP;

    // Both Set and SetFlags rebuild the folded pattern, so the encoding has to be chosen
    // before either of them runs - not once at construction, since a plugin may call
    // SetFlags again with a different encoding on the same object.
    void ApplyFoldEncoding(WORD flags)
    {
        REGEXP.SetFoldEncoding((flags & SASF_UTF8) != 0 ? CRegularExpression::FoldEncoding::Utf8
                                                        : CRegularExpression::FoldEncoding::Acp);
    }

public:
    CSalamanderREGEXPSearchDataImp() : REGEXP() {}

    virtual BOOL WINAPI Set(const char* pattern, WORD flags)
    {
        ApplyFoldEncoding(flags);
        return REGEXP.Set(pattern, flags);
    }
    virtual BOOL WINAPI SetFlags(WORD flags)
    {
        ApplyFoldEncoding(flags);
        return REGEXP.SetFlags(flags);
    }
    virtual const char* WINAPI GetLastErrorText() const { return REGEXP.GetLastErrorText(); }
    virtual const char* WINAPI GetPattern() const { return REGEXP.GetPattern(); }
    virtual BOOL WINAPI SetLine(const char* start, const char* end)
    {
        REGEXP.SetLine(start, end);
        return TRUE;
    }
    virtual int WINAPI SearchForward(int start, int& foundLen) { return REGEXP.SearchForward(start, foundLen); }
    virtual int WINAPI SearchBackward(int length, int& foundLen) { return REGEXP.SearchBackward(length, foundLen); }
};
