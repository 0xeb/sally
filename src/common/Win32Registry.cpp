// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "IRegistry.h"
#include "Win32EarlyStartupRegistry.h"
#include <commctrl.h>
#include "handles.h"
#include <shlwapi.h>
#pragma comment(lib, "shlwapi.lib")

#include <cstring>
#include <limits>
#include <new>
#include <stdexcept>

namespace
{
RegistryResult ReadRegistryValueDynamic(HKEY key, const wchar_t* valueName,
                                        DWORD& type, std::vector<uint8_t>& data)
{
    try
    {
        DWORD requiredBytes = 0;
        LONG result = RegQueryValueExW(key, valueName, nullptr, &type, nullptr, &requiredBytes);
        if (result != ERROR_SUCCESS)
            return RegistryResult::Error(result);

        std::vector<uint8_t> candidate;
        for (;;)
        {
            candidate.resize(requiredBytes);
            DWORD actualBytes = requiredBytes;
            DWORD actualType = type;
            result = RegQueryValueExW(key, valueName, nullptr, &actualType,
                                      candidate.empty() ? nullptr : candidate.data(),
                                      &actualBytes);
            if (result == ERROR_MORE_DATA)
            {
                if (actualBytes > requiredBytes)
                    requiredBytes = actualBytes;
                else
                {
                    if (requiredBytes > (std::numeric_limits<DWORD>::max)() / 2)
                        return RegistryResult::Error(ERROR_ARITHMETIC_OVERFLOW);
                    requiredBytes = requiredBytes == 0 ? sizeof(wchar_t) : requiredBytes * 2;
                }
                continue;
            }
            if (result != ERROR_SUCCESS)
                return RegistryResult::Error(result);

            candidate.resize(actualBytes);
            type = actualType;
            data.swap(candidate);
            return RegistryResult::Ok();
        }
    }
    catch (const std::bad_alloc&)
    {
        return RegistryResult::Error(ERROR_NOT_ENOUGH_MEMORY);
    }
    catch (const std::length_error&)
    {
        return RegistryResult::Error(ERROR_ARITHMETIC_OVERFLOW);
    }
}

LONG EnsureRegStringTerminator(HKEY key, DWORD type, void* data, DWORD capacity,
                               DWORD& dataSize, LONG result)
{
    if (type != REG_SZ && type != REG_EXPAND_SZ && type != REG_MULTI_SZ)
        return result;

    const DWORD unit = static_cast<DWORD>(sizeof(wchar_t));
    const DWORD terminators = type == REG_MULTI_SZ ? 2u : 1u;

    if (key == HKEY_PERFORMANCE_DATA)
        return result;

    if (result == ERROR_MORE_DATA)
    {
        if (dataSize <= (std::numeric_limits<DWORD>::max)() - terminators * unit)
            dataSize += terminators * unit;
        return result;
    }
    if (result != ERROR_SUCCESS || data == nullptr)
        return result;

    const BYTE* const bytes = static_cast<const BYTE*>(data);
    const DWORD units = dataSize / unit;
    auto unitIsZero = [bytes, unit](DWORD index) {
        for (DWORD i = 0; i < unit; i++)
            if (bytes[index * unit + i] != 0)
                return false;
        return true;
    };

    DWORD missing = 0;
    if (units == 0 || !unitIsZero(units - 1))
        missing = terminators;
    else if (terminators == 2 && (units < 2 || !unitIsZero(units - 2)))
        missing = 1;

    if (missing == 0)
    {
        dataSize = units * unit;
        return result;
    }
    if (units + missing > capacity / unit)
    {
        dataSize = (units + missing) * unit;
        return ERROR_MORE_DATA;
    }
    memset(static_cast<BYTE*>(data) + units * unit, 0, missing * unit);
    dataSize = (units + missing) * unit;
    return result;
}
}

class Win32Registry : public IRegistry
{
public:
    RegistryResult CreateKeyExclusive(HKEY root, const wchar_t* subKey, HKEY& outKey) override
    {
        outKey = nullptr;
        DWORD disposition = 0;
        HKEY key = nullptr;
        const LONG error = HANDLES_Q(RegCreateKeyExW(root, subKey, 0, nullptr, REG_OPTION_NON_VOLATILE,
                                                    KEY_READ | KEY_WRITE, nullptr, &key, &disposition));
        if (error != ERROR_SUCCESS) return RegistryResult::Error(error);
        if (disposition != REG_CREATED_NEW_KEY)
        {
            HANDLES(RegCloseKey(key));
            return RegistryResult::Error(ERROR_ALREADY_EXISTS);
        }
        outKey = key;
        return RegistryResult::Ok();
    }
    RegistryResult OpenKeyRead(HKEY root, const wchar_t* subKey, HKEY& outKey) override
    {
        LONG res = HANDLES_Q(RegOpenKeyExW(root, subKey, 0, KEY_READ, &outKey));
        return res == ERROR_SUCCESS ? RegistryResult::Ok() : RegistryResult::Error(res);
    }

    RegistryResult OpenKeyReadWrite(HKEY root, const wchar_t* subKey, HKEY& outKey) override
    {
        LONG res = HANDLES_Q(RegOpenKeyExW(root, subKey, 0, KEY_READ | KEY_WRITE, &outKey));
        return res == ERROR_SUCCESS ? RegistryResult::Ok() : RegistryResult::Error(res);
    }

    RegistryResult CreateKey(HKEY root, const wchar_t* subKey, HKEY& outKey) override
    {
        DWORD disposition;
        LONG res = HANDLES(RegCreateKeyExW(root, subKey, 0, nullptr, REG_OPTION_NON_VOLATILE,
                                          KEY_READ | KEY_WRITE, nullptr, &outKey, &disposition));
        return res == ERROR_SUCCESS ? RegistryResult::Ok() : RegistryResult::Error(res);
    }

    void CloseKey(HKEY key) override
    {
        if (key)
            HANDLES(RegCloseKey(key));
    }

    RegistryResult DeleteKey(HKEY root, const wchar_t* subKey) override
    {
        LONG res = RegDeleteKeyW(root, subKey);
        return res == ERROR_SUCCESS ? RegistryResult::Ok() : RegistryResult::Error(res);
    }

    RegistryResult DeleteKeyRecursive(HKEY root, const wchar_t* subKey) override
    {
        LONG res = RegDeleteTreeW(root, subKey);
        return res == ERROR_SUCCESS ? RegistryResult::Ok() : RegistryResult::Error(res);
    }

    RegistryResult GetString(HKEY key, const wchar_t* valueName, std::wstring& value) override
    {
        DWORD type = REG_NONE;
        std::vector<uint8_t> bytes;
        RegistryResult result = ReadRegistryValueDynamic(key, valueName, type, bytes);
        if (!result.success)
            return result;
        if (type != REG_SZ && type != REG_EXPAND_SZ)
            return RegistryResult::Error(ERROR_INVALID_DATATYPE);
        if ((bytes.size() % sizeof(wchar_t)) != 0)
            return RegistryResult::Error(ERROR_INVALID_DATA);

        try
        {
            std::wstring candidate(bytes.size() / sizeof(wchar_t), L'\0');
            if (!bytes.empty())
                memcpy(candidate.data(), bytes.data(), bytes.size());
            const size_t terminator = candidate.find(L'\0');
            if (terminator != std::wstring::npos)
                candidate.resize(terminator);
            value.swap(candidate);
            return RegistryResult::Ok();
        }
        catch (const std::bad_alloc&)
        {
            return RegistryResult::Error(ERROR_NOT_ENOUGH_MEMORY);
        }
        catch (const std::length_error&)
        {
            return RegistryResult::Error(ERROR_ARITHMETIC_OVERFLOW);
        }
    }

    RegistryResult GetDWord(HKEY key, const wchar_t* valueName, DWORD& value) override
    {
        DWORD candidate = 0;
        DWORD type = REG_NONE;
        DWORD size = sizeof(candidate);
        LONG res = RegQueryValueExW(key, valueName, nullptr, &type,
                                    reinterpret_cast<BYTE*>(&candidate), &size);
        if (res != ERROR_SUCCESS)
            return RegistryResult::Error(res);
        if (type != REG_DWORD || size != sizeof(candidate))
            return RegistryResult::Error(ERROR_INVALID_DATATYPE);
        value = candidate;
        return RegistryResult::Ok();
    }

    RegistryResult GetQWord(HKEY key, const wchar_t* valueName, uint64_t& value) override
    {
        uint64_t candidate = 0;
        DWORD type = REG_NONE;
        DWORD size = sizeof(candidate);
        LONG res = RegQueryValueExW(key, valueName, nullptr, &type,
                                    reinterpret_cast<BYTE*>(&candidate), &size);
        if (res != ERROR_SUCCESS)
            return RegistryResult::Error(res);
        if (type != REG_QWORD || size != sizeof(candidate))
            return RegistryResult::Error(ERROR_INVALID_DATATYPE);
        value = candidate;
        return RegistryResult::Ok();
    }

    RegistryResult GetBinary(HKEY key, const wchar_t* valueName, std::vector<uint8_t>& value) override
    {
        DWORD type = REG_NONE;
        std::vector<uint8_t> candidate;
        RegistryResult result = ReadRegistryValueDynamic(key, valueName, type, candidate);
        if (result.success)
            value.swap(candidate);
        return result;
    }

    RegistryResult GetValue(HKEY key, const wchar_t* valueName,
                            RegValueType& type, std::vector<uint8_t>& data) override
    {
        DWORD nativeType = REG_NONE;
        std::vector<uint8_t> candidate;
        RegistryResult result = ReadRegistryValueDynamic(key, valueName, nativeType, candidate);
        if (result.success)
        {
            type = static_cast<RegValueType>(nativeType);
            data.swap(candidate);
        }
        return result;
    }

    RegistryResult OpenKeyNotify(HKEY root, const wchar_t* subKey, HKEY& outKey) override
    {
        outKey = NULL;
        LONG result = HANDLES_Q(RegOpenKeyExW(root, subKey, 0, KEY_NOTIFY, &outKey));
        return result == ERROR_SUCCESS ? RegistryResult::Ok() : RegistryResult::Error(result);
    }

    RegistryResult NotifyChange(HKEY key, bool watchSubtree, DWORD notifyFilter,
                                HANDLE eventHandle, bool asynchronous) override
    {
        LONG result = ::RegNotifyChangeKeyValue(key, watchSubtree ? TRUE : FALSE, notifyFilter,
                                                eventHandle, asynchronous ? TRUE : FALSE);
        return result == ERROR_SUCCESS ? RegistryResult::Ok() : RegistryResult::Error(result);
    }

    RegistryResult ReadValue(HKEY key, const wchar_t* valueName,
                             RegValueType& type, void* data, DWORD& dataSize) override
    {
        const DWORD capacity = data == nullptr ? 0 : dataSize;
        DWORD nativeType = 0;
        LONG res = RegQueryValueExW(key, valueName, nullptr, &nativeType,
                                    static_cast<BYTE*>(data), &dataSize);
        type = static_cast<RegValueType>(nativeType);
        res = EnsureRegStringTerminator(key, nativeType, data, capacity, dataSize, res);
        return res == ERROR_SUCCESS ? RegistryResult::Ok() : RegistryResult::Error(res);
    }

    RegistryResult SetString(HKEY key, const wchar_t* valueName, const wchar_t* value) override
    {
        if (value == nullptr)
            return RegistryResult::Error(ERROR_INVALID_PARAMETER);
        const size_t length = wcslen(value);
        if (length > (std::numeric_limits<DWORD>::max)() / sizeof(wchar_t) - 1)
            return RegistryResult::Error(ERROR_ARITHMETIC_OVERFLOW);
        DWORD size = static_cast<DWORD>((length + 1) * sizeof(wchar_t));
        LONG res = RegSetValueExW(key, valueName, 0, REG_SZ,
                                  reinterpret_cast<const BYTE*>(value), size);
        return res == ERROR_SUCCESS ? RegistryResult::Ok() : RegistryResult::Error(res);
    }

    RegistryResult SetDWord(HKEY key, const wchar_t* valueName, DWORD value) override
    {
        LONG res = RegSetValueExW(key, valueName, 0, REG_DWORD,
                                  reinterpret_cast<const BYTE*>(&value), sizeof(DWORD));
        return res == ERROR_SUCCESS ? RegistryResult::Ok() : RegistryResult::Error(res);
    }

    RegistryResult SetQWord(HKEY key, const wchar_t* valueName, uint64_t value) override
    {
        LONG res = RegSetValueExW(key, valueName, 0, REG_QWORD,
                                  reinterpret_cast<const BYTE*>(&value), sizeof(uint64_t));
        return res == ERROR_SUCCESS ? RegistryResult::Ok() : RegistryResult::Error(res);
    }

    RegistryResult SetBinary(HKEY key, const wchar_t* valueName,
                             const void* data, size_t size) override
    {
        if (size > (std::numeric_limits<DWORD>::max)())
            return RegistryResult::Error(ERROR_ARITHMETIC_OVERFLOW);
        LONG res = RegSetValueExW(key, valueName, 0, REG_BINARY,
                                  static_cast<const BYTE*>(data), static_cast<DWORD>(size));
        return res == ERROR_SUCCESS ? RegistryResult::Ok() : RegistryResult::Error(res);
    }

    RegistryResult WriteValue(HKEY key, const wchar_t* valueName,
                              RegValueType type, const void* data, DWORD dataSize) override
    {
        LONG res = RegSetValueExW(key, valueName, 0, static_cast<DWORD>(type),
                                  static_cast<const BYTE*>(data), dataSize);
        return res == ERROR_SUCCESS ? RegistryResult::Ok() : RegistryResult::Error(res);
    }

    RegistryResult DeleteValue(HKEY key, const wchar_t* valueName) override
    {
        LONG res = RegDeleteValueW(key, valueName);
        return res == ERROR_SUCCESS ? RegistryResult::Ok() : RegistryResult::Error(res);
    }

    RegistryResult EnumSubKeys(HKEY key, std::vector<std::wstring>& subKeys) override
    {
        subKeys.clear();
        DWORD maxSubKeyNameLen = 0;
        LONG infoRes = RegQueryInfoKeyW(key, nullptr, nullptr, nullptr,
                                        nullptr, &maxSubKeyNameLen, nullptr,
                                        nullptr, nullptr, nullptr, nullptr, nullptr);
        if (infoRes != ERROR_SUCCESS)
            return RegistryResult::Error(infoRes);

        std::vector<wchar_t> name(maxSubKeyNameLen + 1, L'\0');
        DWORD index = 0;

        while (true)
        {
            DWORD nameSize = static_cast<DWORD>(name.size());
            LONG res = RegEnumKeyExW(key, index, name.data(), &nameSize, nullptr, nullptr, nullptr, nullptr);
            if (res == ERROR_NO_MORE_ITEMS)
                break;
            if (res == ERROR_MORE_DATA)
            {
                name.resize(name.size() * 2);
                continue;
            }
            if (res != ERROR_SUCCESS)
                return RegistryResult::Error(res);
            subKeys.emplace_back(name.data(), nameSize);
            index++;
        }
        return RegistryResult::Ok();
    }

    RegistryResult EnumSubKeyAt(HKEY key, DWORD index, std::wstring& name) override
    {
        try
        {
            for (;;)
            {
                DWORD maximumLength = 0;
                LONG res = RegQueryInfoKeyW(key, nullptr, nullptr, nullptr, nullptr, &maximumLength, nullptr,
                                            nullptr, nullptr, nullptr, nullptr, nullptr);
                if (res != ERROR_SUCCESS)
                    return RegistryResult::Error(res);
                if (maximumLength == MAXDWORD)
                    return RegistryResult::Error(ERROR_FILENAME_EXCED_RANGE);
                std::vector<wchar_t> buffer(static_cast<size_t>(maximumLength) + 1, L'\0');
                DWORD length = static_cast<DWORD>(buffer.size());
                res = RegEnumKeyExW(key, index, buffer.data(), &length, nullptr, nullptr, nullptr, nullptr);
                if (res == ERROR_MORE_DATA)
                    continue;
                if (res != ERROR_SUCCESS)
                    return RegistryResult::Error(res);
                name.assign(buffer.data(), length);
                return RegistryResult::Ok();
            }
        }
        catch (const std::bad_alloc&)
        {
            return RegistryResult::Error(ERROR_NOT_ENOUGH_MEMORY);
        }
    }

    RegistryResult EnumValueAt(HKEY key, DWORD index, std::wstring& name,
                               DWORD* type, void* data, DWORD* dataSize) override
    {
        try
        {
            for (;;)
            {
                DWORD maximumLength = 0;
                LONG res = RegQueryInfoKeyW(key, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                                            nullptr, &maximumLength, nullptr, nullptr, nullptr);
                if (res != ERROR_SUCCESS)
                    return RegistryResult::Error(res);
                if (maximumLength == MAXDWORD)
                    return RegistryResult::Error(ERROR_FILENAME_EXCED_RANGE);
                std::vector<wchar_t> buffer(static_cast<size_t>(maximumLength) + 1, L'\0');
                DWORD length = static_cast<DWORD>(buffer.size());
                res = RegEnumValueW(key, index, buffer.data(), &length, nullptr, type,
                                    static_cast<BYTE*>(data), dataSize);
                if (res == ERROR_MORE_DATA && data == nullptr)
                    continue;
                if (res != ERROR_SUCCESS)
                    return RegistryResult::Error(res);
                name.assign(buffer.data(), length);
                return RegistryResult::Ok();
            }
        }
        catch (const std::bad_alloc&)
        {
            return RegistryResult::Error(ERROR_NOT_ENOUGH_MEMORY);
        }
    }

    RegistryResult CopyTree(HKEY sourceRoot, const wchar_t* sourceSubKey, HKEY target) override
    {
        LONG res = static_cast<LONG>(SHCopyKeyW(sourceRoot, sourceSubKey, target, 0));
        return res == ERROR_SUCCESS ? RegistryResult::Ok() : RegistryResult::Error(res);
    }

    RegistryResult EnumValues(HKEY key, std::vector<std::wstring>& valueNames) override
    {
        valueNames.clear();
        DWORD maxValueNameLen = 0;
        LONG infoRes = RegQueryInfoKeyW(key, nullptr, nullptr, nullptr,
                                        nullptr, nullptr, nullptr, nullptr,
                                        &maxValueNameLen, nullptr, nullptr, nullptr);
        if (infoRes != ERROR_SUCCESS)
            return RegistryResult::Error(infoRes);

        std::vector<wchar_t> name(maxValueNameLen + 1, L'\0');
        DWORD index = 0;

        while (true)
        {
            DWORD nameSize = static_cast<DWORD>(name.size());
            LONG res = RegEnumValueW(key, index, name.data(), &nameSize, nullptr, nullptr, nullptr, nullptr);
            if (res == ERROR_NO_MORE_ITEMS)
                break;
            if (res == ERROR_MORE_DATA)
            {
                name.resize(name.size() * 2);
                continue;
            }
            if (res != ERROR_SUCCESS)
                return RegistryResult::Error(res);
            valueNames.emplace_back(name.data(), nameSize);
            index++;
        }
        return RegistryResult::Ok();
    }

    bool KeyExists(HKEY root, const wchar_t* subKey) override
    {
        HKEY key;
        LONG res = RegOpenKeyExW(root, subKey, 0, KEY_READ, &key);
        if (res == ERROR_SUCCESS)
        {
            RegCloseKey(key);
            return true;
        }
        return false;
    }

    RegistryResult FlushKey(HKEY key) override
    {
        const LONG result = RegFlushKey(key);
        return result == ERROR_SUCCESS ? RegistryResult::Ok() : RegistryResult::Error(result);
    }

    bool ValueExists(HKEY key, const wchar_t* valueName) override
    {
        LONG res = RegQueryValueExW(key, valueName, nullptr, nullptr, nullptr, nullptr);
        return res == ERROR_SUCCESS;
    }
};

static Win32Registry g_win32Registry;
IRegistry* gRegistry = &g_win32Registry;

IRegistry* GetWin32Registry()
{
    return &g_win32Registry;
}

LONG sally::registry::QueryValueForEarlyStartupW(HKEY key, const wchar_t* valueName, DWORD* type,
                                                  BYTE* data, DWORD* dataBytes)
{
    return RegQueryValueExW(key, valueName, nullptr, type, data, dataBytes);
}
