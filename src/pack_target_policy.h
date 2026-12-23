// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

bool ShouldRerouteCopyTargetToArchive(bool isCopyOrMove,
                                      bool targetHadTrailingBackslash,
                                      bool targetExists,
                                      bool targetIsDirectory,
                                      int packIsArchiveFormat,
                                      bool packerUsableForFormat);

bool BuildArchiveProbeNameFromWidePath(const wchar_t* fullWidePath, std::string& probeName);