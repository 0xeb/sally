// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include "SalWinTypes.h"

struct RegistryResult
{
    bool success;
    LONG errorCode;

    static RegistryResult Ok() { return {true, ERROR_SUCCESS}; }
    static RegistryResult Error(LONG err) { return {false, err}; }

    bool notFound() const { return errorCode == ERROR_FILE_NOT_FOUND; }
};

enum class RegValueType : DWORD
{
    None = REG_NONE,
    String = REG_SZ,
    ExpandString = REG_EXPAND_SZ,
    Binary = REG_BINARY,
    DWord = REG_DWORD,
    QWord = REG_QWORD,
    MultiString = REG_MULTI_SZ
};

class IRegistry
{
public:
    virtual ~IRegistry() = default;

    virtual RegistryResult OpenKeyRead(HKEY root, const wchar_t* subKey, HKEY& outKey) = 0;

    virtual RegistryResult OpenKeyReadWrite(HKEY root, const wchar_t* subKey, HKEY& outKey) = 0;

    virtual RegistryResult OpenKeyNotify(HKEY root, const wchar_t* subKey, HKEY& outKey)
    { (void)root; (void)subKey; outKey = NULL; return RegistryResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }
    virtual RegistryResult NotifyChange(HKEY key, bool watchSubtree, DWORD notifyFilter,
                                        HANDLE eventHandle, bool asynchronous)
    { (void)key; (void)watchSubtree; (void)notifyFilter; (void)eventHandle; (void)asynchronous; return RegistryResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual RegistryResult CreateKey(HKEY root, const wchar_t* subKey, HKEY& outKey) = 0;

    virtual RegistryResult CreateKeyExclusive(HKEY root, const wchar_t* subKey, HKEY& outKey)
    { (void)root; (void)subKey; outKey = nullptr; return RegistryResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual void CloseKey(HKEY key) = 0;

    virtual RegistryResult DeleteKey(HKEY root, const wchar_t* subKey) = 0;

    virtual RegistryResult DeleteKeyRecursive(HKEY root, const wchar_t* subKey) = 0;

    virtual RegistryResult GetString(HKEY key, const wchar_t* valueName, std::wstring& value) = 0;
    virtual RegistryResult GetDWord(HKEY key, const wchar_t* valueName, DWORD& value) = 0;
    virtual RegistryResult GetQWord(HKEY key, const wchar_t* valueName, uint64_t& value) = 0;
    virtual RegistryResult GetBinary(HKEY key, const wchar_t* valueName, std::vector<uint8_t>& value) = 0;

    virtual RegistryResult GetValue(HKEY key, const wchar_t* valueName,
                                    RegValueType& type, std::vector<uint8_t>& data) = 0;

    virtual RegistryResult ReadValue(HKEY key, const wchar_t* valueName,
                                     RegValueType& type, void* data, DWORD& dataSize) = 0;

    virtual RegistryResult SetString(HKEY key, const wchar_t* valueName, const wchar_t* value) = 0;
    virtual RegistryResult SetDWord(HKEY key, const wchar_t* valueName, DWORD value) = 0;
    virtual RegistryResult SetQWord(HKEY key, const wchar_t* valueName, uint64_t value) = 0;
    virtual RegistryResult SetBinary(HKEY key, const wchar_t* valueName,
                                     const void* data, size_t size) = 0;
    virtual RegistryResult WriteValue(HKEY key, const wchar_t* valueName,
                                      RegValueType type, const void* data, DWORD dataSize) = 0;

    virtual RegistryResult DeleteValue(HKEY key, const wchar_t* valueName) = 0;

    virtual RegistryResult EnumSubKeys(HKEY key, std::vector<std::wstring>& subKeys) = 0;
    virtual RegistryResult EnumValues(HKEY key, std::vector<std::wstring>& valueNames) = 0;

    virtual bool KeyExists(HKEY root, const wchar_t* subKey) = 0;
    virtual bool ValueExists(HKEY key, const wchar_t* valueName) = 0;

    virtual RegistryResult EnumSubKeyAt(HKEY key, DWORD index, std::wstring& name)
    { (void)key; (void)index; (void)name; return RegistryResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }
    virtual RegistryResult EnumValueAt(HKEY key, DWORD index, std::wstring& name,
                                       DWORD* type, void* data, DWORD* dataSize)
    { (void)key; (void)index; (void)name; (void)type; (void)data; (void)dataSize; return RegistryResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual RegistryResult CopyTree(HKEY sourceRoot, const wchar_t* sourceSubKey, HKEY target)
    { (void)sourceRoot; (void)sourceSubKey; (void)target; return RegistryResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual RegistryResult FlushKey(HKEY key)
    { (void)key; return RegistryResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }
};

extern IRegistry* gRegistry;

IRegistry* GetWin32Registry();
