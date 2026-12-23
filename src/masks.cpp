// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "common/unicode/helpers.h"
#include "common/text/MaskGroup.h"
#include "common/text/QuickSearchMask.h"
#include "common/text/MaskName.h"
#include "common/UserMenuConditions.h"
#include <limits>
#include <stdexcept>

using sally::unicode::FoldCharW;

//
//*****************************************************************************
// Functions for wildcard operations
//

void PrepareMask(wchar_t* mask, const wchar_t* src)
{
    SLOW_CALL_STACK_MESSAGE2("PrepareMask(, %S)", src);
    MaskPrepareInto(mask, src); // common/text/MaskGroup.h, shared with the Qt panes
}


wchar_t* MaskName(wchar_t* buffer, int bufSize, const wchar_t* name, const wchar_t* mask)
{
    SLOW_CALL_STACK_MESSAGE1("MaskName()");
    return MaskNameInto(buffer, bufSize, name, mask); // common/text/MaskName.h, shared with the Qt panes
}

std::wstring MaskNameOwnedW(const wchar_t* name, const wchar_t* mask)
{
    return MaskNameOwned(name, mask);
}

//
//*****************************************************************************
// Functions for quick-search
// the '/' character represents any number of characters (like '*' in a standard mask)

// returns TRUE if it is a wildcard character replacing '*' (common/text/QuickSearchMask.h, shared
// with the Qt panes)
BOOL IsQSWildChar(wchar_t ch)
{
    return QuickSearchIsWildChar(ch);
}

std::wstring PrepareQSMask(const wchar_t* src)
{
    CALL_STACK_MESSAGE2("PrepareQSMask(%S)", src);
    return QuickSearchPrepareMask(src);
}

// folds with FoldCharW per character (a character-by-character matcher, as AgreeMask)
BOOL AgreeQSMask(const wchar_t* filename, BOOL hasExtension, const wchar_t* mask, BOOL wholeString, int& offset)
{
    SLOW_CALL_STACK_MESSAGE5("AgreeQSMask(%S, %d, %S, %d,)", filename, hasExtension, mask, wholeString);
    return QuickSearchAgree(filename, hasExtension != FALSE, mask, wholeString != FALSE, offset, FoldCharW);
}

//*****************************************************************************
//
// CMaskGroup: native's interface over the shared mask group (common/text/MaskGroup.h)
//

static wchar_t NativeFoldChar(wchar_t c) { return FoldCharW(c); }

const MaskFolds& CMaskGroup::NativeFolds()
{
    static const MaskFolds folds = {NativeFoldChar, StrICmpW};
    return folds;
}

const MaskFolds& Sally::UserMenuConditions::HostMaskFolds()
{
    return CMaskGroup::NativeFolds();
}

CMaskGroup::CMaskGroup()
{
    NeedPrepare = FALSE;
    ExtendedMode = FALSE;
}

CMaskGroup::CMaskGroup(const wchar_t* masks, BOOL extendedMode)
{
    SetMasksString(masks, extendedMode);
}

CMaskGroup::~CMaskGroup()
{
}

void CMaskGroup::Release()
{
    Group = MaskGroup();
}

CMaskGroup&
CMaskGroup::operator=(const CMaskGroup& s)
{
    // Still re-PREPARES rather than copying prepared state.
    MasksString = s.MasksString;
    ExtendedMode = s.ExtendedMode;
    Group = MaskGroup();
    NeedPrepare = TRUE;
    if (!s.NeedPrepare)
    {
        int errpos = 0;
        if (!PrepareMasks(errpos)) // an error shouldn't occur, the source mask is valid
            TRACE_E("CMaskGroup::operator= Internal error, PrepareMasks() failed.");
    }
    return *this;
}

void CMaskGroup::SetMasksString(const wchar_t* masks, BOOL extendedMode)
{
    MasksString = masks != NULL ? masks : L"";
    NeedPrepare = TRUE;
    ExtendedMode = extendedMode;
}

const wchar_t*
CMaskGroup::GetMasksString()
{
    return MasksString.c_str();
}

BOOL CMaskGroup::GetExtendedMode()
{
    return ExtendedMode;
}

BOOL CMaskGroup::PrepareMasks(int& errorPos, const wchar_t* masksString)
{
    CALL_STACK_MESSAGE1("CMaskGroup::PrepareMasks(,)");
    if (masksString == NULL && !NeedPrepare)
        return TRUE;
    if (!Group.Prepare(masksString == NULL ? MasksString : std::wstring(masksString), ExtendedMode != FALSE, errorPos))
        return FALSE;
    NeedPrepare = FALSE;
    return TRUE;
}

BOOL CMaskGroup::AgreeMasks(const wchar_t* fileName, const wchar_t* fileExt)
{
    if (NeedPrepare)
        TRACE_E("CMaskGroup::AgreeMasks: PrepareMasks must be called before AgreeMasks!");
    SLOW_CALL_STACK_MESSAGE3("CMaskGroup::AgreeMasks(%S, %S)", fileName, fileExt);
    return Group.Agree(fileName, fileExt, NativeFolds()) ? TRUE : FALSE;
}

// ****************************************************************************
// Wide mask matching.
//
// The narrow AgreeMask above folds with `LowerCase[]`, a 256-entry table built
// from CharLower under the active code page. Two characters that differ only
// outside CP_ACP therefore fold to the same entry, so a mask matches files it
// should not - and, more visibly, a mask containing non-ANSI characters matches
// nothing at all once the filename has been narrowed to '?'.
//
// FOLDING CHOICE. This is a character-by-character matcher, so
// sally::text::CompareFolded (which folds whole strings) does not fit, and
// towlower() is wrong: under MSVC's default C locale it folds ASCII only, which
// would silently reproduce the very limitation being removed. CharLowerW's
// single-character form is the exact wide analogue of how LowerCase[] itself was
// built, so the semantics carry over rather than being re-invented (the FoldCharW `using` itself
// is declared once, at the top of this file, since AgreeQSMaskAux above needs it too).
BOOL AgreeMask(const wchar_t* filename, const wchar_t* mask, BOOL hasExtension, BOOL extendedMode)
{
    CALL_STACK_MESSAGE_NONE;
    return MaskAgree(filename, mask, hasExtension != FALSE, extendedMode != FALSE, CMaskGroup::NativeFolds()) ? TRUE : FALSE;
}
