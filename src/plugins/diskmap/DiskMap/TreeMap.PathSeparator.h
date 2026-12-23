// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#ifdef SAL_POSIX_PLUGIN
constexpr wchar_t DISKMAP_PATH_SEPARATOR = L'/';
#else
constexpr wchar_t DISKMAP_PATH_SEPARATOR = L'\\';
#endif
