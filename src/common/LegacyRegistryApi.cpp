// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "LegacyRegistryApi.h"

#include "IRegistry.h"

LONG SalRegQueryValueExCompat(HKEY key, const wchar_t* valueName, DWORD* type, BYTE* data, DWORD* dataSize)
{
    DWORD size = dataSize != NULL ? *dataSize : 0;
    RegValueType valueType = RegValueType::None;
    const RegistryResult read = gRegistry->ReadValue(key, valueName, valueType, data, size);
    if (type != NULL)
        *type = static_cast<DWORD>(valueType);
    LONG result = read.success ? ERROR_SUCCESS : read.errorCode;
    const DWORD nativeType = static_cast<DWORD>(valueType);
    if (result == ERROR_SUCCESS && data == NULL && key != HKEY_PERFORMANCE_DATA &&
        (nativeType == REG_SZ || nativeType == REG_EXPAND_SZ || nativeType == REG_MULTI_SZ))
        size += (nativeType == REG_MULTI_SZ ? 2 : 1) * static_cast<DWORD>(sizeof(wchar_t));
    if (dataSize != NULL)
        *dataSize = size;
    return result;
}

LONG SalRegQueryValueCompat(HKEY key, const wchar_t* subKey, wchar_t* data, LONG* dataSize)
{
    HKEY target = key;
    if (subKey != NULL && subKey[0] != L'\0')
    {
        const RegistryResult opened = gRegistry->OpenKeyRead(key, subKey, target);
        if (!opened.success)
            return opened.errorCode;
    }
    DWORD size = dataSize != NULL ? static_cast<DWORD>(*dataSize) : 0;
    LONG result = SalRegQueryValueExCompat(target, NULL, NULL, reinterpret_cast<BYTE*>(data),
                                           dataSize != NULL ? &size : NULL);
    if (result == ERROR_FILE_NOT_FOUND)
    {
        result = ERROR_SUCCESS;
        if (data != NULL)
        {
            if (size < sizeof(wchar_t))
                result = ERROR_MORE_DATA;
            else
                data[0] = L'\0';
        }
        size = static_cast<DWORD>(sizeof(wchar_t)) * (data == NULL ? 2 : 1);
    }
    if (target != key)
        gRegistry->CloseKey(target);
    if (dataSize != NULL)
        *dataSize = static_cast<LONG>(size);
    return result;
}
