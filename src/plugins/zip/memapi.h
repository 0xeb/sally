// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// inlined across files by MSVC (__forceinline on an extern function); elsewhere plain functions
#ifdef _MSC_VER
#define ZIP_MEMAPI_INLINE __forceinline
#else
#define ZIP_MEMAPI_INLINE
#endif

extern ZIP_MEMAPI_INLINE void* MemAlloc(long bytes, void* heapInfo);

extern ZIP_MEMAPI_INLINE int MemFree(void* pointer, void* heapInfo);

extern ZIP_MEMAPI_INLINE void MemCopy(void* destination, const void* source, long length);

extern ZIP_MEMAPI_INLINE void MemZero(void* pointer, long length);

#ifndef NULL
#define NULL 0
#endif
