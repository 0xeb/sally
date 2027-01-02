// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <vector>

struct MaskFolds
{
    wchar_t (*foldChar)(wchar_t);
    int (*compareNoCase)(const wchar_t*, const wchar_t*);
};

void MaskPrepareInto(wchar_t* mask, const wchar_t* src);

bool MaskAgree(const wchar_t* filename, const wchar_t* mask, bool hasExtension, bool extendedMode,
               const MaskFolds& folds);

class MaskGroup
{
public:
    bool Prepare(const std::wstring& masks, bool extendedMode, int& errorPos);

    bool Agree(const wchar_t* fileName, const wchar_t* fileExt, const MaskFolds& folds) const;

    bool Empty() const { return items_.empty(); }

private:
    enum Optimize
    {
        OptimizeNone,
        OptimizeAll,
        OptimizeExtension,
    };
    struct Item
    {
        std::wstring mask;
        Optimize optimize = OptimizeNone;
        bool exclude = false;
    };
    std::vector<Item> items_;
    bool extendedMode_ = false;
};
