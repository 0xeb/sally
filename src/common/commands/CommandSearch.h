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
    std::wstring Provider; // literal owned display text; no menu mnemonic markup
};
struct SearchHit
{
    std::size_t Index = 0;
    int Rank = 0;
};

std::wstring DisplayActionText(const std::wstring& menuText);
std::wstring SearchText(const std::wstring& text);
// Recents affect empty queries only; identity breaks every other tie. The
// caller supplies only records applicable to the captured invocation context.
std::vector<SearchHit> Search(const std::vector<SearchRecord>& records, const std::wstring& query,
                              bool availableOnly, const std::vector<std::wstring>& recents = {});
// Native presentation has already removed menu mnemonics from its displayed
// names. Preserve literal ampersands there and in typed queries; resource aliases
// retain the usual menu-markup normalization.
std::vector<SearchHit> SearchLiteralNames(const std::vector<SearchRecord>& records, const std::wstring& query,
                                        bool availableOnly, const std::vector<std::wstring>& recents = {});
}
