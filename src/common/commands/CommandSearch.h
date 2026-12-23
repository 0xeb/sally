// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "CommandCatalog.h"

namespace sally::commands
{
struct SearchRecord
{
    std::wstring Id;
    std::wstring Name;
    std::wstring Category;
    std::vector<std::wstring> Aliases;
    bool Available = true;
    std::wstring UnavailableReason;
    std::wstring Provider;
};
struct SearchHit
{
    std::size_t Index = 0;
    int Rank = 0;
};

std::wstring DisplayActionText(const std::wstring& menuText);
std::wstring SearchText(const std::wstring& text);
std::vector<SearchHit> Search(const std::vector<SearchRecord>& records, const std::wstring& query,
                              bool availableOnly, const std::vector<std::wstring>& recents = {});
std::vector<SearchHit> SearchLiteralNames(const std::vector<SearchRecord>& records, const std::wstring& query,
                                        bool availableOnly, const std::vector<std::wstring>& recents = {});
}
