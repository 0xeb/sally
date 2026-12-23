// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

namespace sally::qt
{

bool ImportFileExists(const std::wstring& file);

std::wstring ImportFileOpenError(const std::wstring& file);

enum class ImportFileCheck
{
    Ok,
    Missing,
    TooBig,
    InvalidFormat,
    NotRegistry,
};

ImportFileCheck CheckImportFile(const std::wstring& file, bool (*wholeFileParses)(const std::wstring&));

bool ImportFileHoldsOurConfiguration(const std::wstring& file, const std::wstring& root);
}
