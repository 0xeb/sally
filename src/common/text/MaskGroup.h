// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// File-name masks and mask groups, toolkit-neutral: the parse and the match native's CMaskGroup,
// PrepareMask and AgreeMask do (masks.h documents the syntax: '?', '*', '#' in the extended mode;
// groups separated by ';' - ";;" is a literal ';' -, one '|' after which every mask excludes),
// with the case folds as inputs. Native's own classes keep their interfaces over this core.

#include <string>
#include <vector>

// How a mask compares letters: a character fold (the glob masks, character by character) and a
// whole-string comparison without case (the "*.ext" masks against the extension)
struct MaskFolds
{
    wchar_t (*foldChar)(wchar_t);
    int (*compareNoCase)(const wchar_t*, const wchar_t*);
};

// PrepareMask: the mask in the form the matcher takes - leading and trailing spaces trimmed,
// "**" to "*", "*?" to "?*". 'mask' holds at least as many characters as 'src', plus one.
void MaskPrepareInto(wchar_t* mask, const wchar_t* src);

// AgreeMask: whether 'filename' matches the prepared 'mask'; 'hasExtension' says whether the name has
// one (a name without one still matches "*.*" and "name.")
bool MaskAgree(const wchar_t* filename, const wchar_t* mask, bool hasExtension, bool extendedMode,
               const MaskFolds& folds);

// A prepared mask group
class MaskGroup
{
public:
    // Prepares 'masks'. False: the syntax is wrong at 'errorPos' (the masks read so far are kept, as
    // native keeps them).
    bool Prepare(const std::wstring& masks, bool extendedMode, int& errorPos);

    // Whether 'fileName' (a name, not a path) matches: an exclude mask it matches rejects it, an
    // include mask accepts it. 'fileExt' points into 'fileName' at its extension or its terminator;
    // nullptr: found here (".cvspass" has the extension "cvspass", ".." none).
    bool Agree(const wchar_t* fileName, const wchar_t* fileExt, const MaskFolds& folds) const;

    bool Empty() const { return items_.empty(); }

private:
    enum Optimize
    {
        OptimizeNone,      // a glob
        OptimizeAll,       // "*" or "*.*"
        OptimizeExtension, // "*.ext": the extension compared whole
    };
    struct Item
    {
        std::wstring mask; // prepared
        Optimize optimize = OptimizeNone;
        bool exclude = false;
    };
    std::vector<Item> items_; // the exclude masks first (each one inserted at the front), then the include masks
    bool extendedMode_ = false;
};
