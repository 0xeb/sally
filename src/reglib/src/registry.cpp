// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"

#include <string>
#include <vector>

#include "regparse.h"

// The system registry is reached through IRegistry (sal_platform / sally.exe),
// like the rest of Sally.
#include "common/IRegistry.h"
#include "common/LegacyRegistryApi.h"

BOOL StrEndsWith(const wchar_t* txt, const wchar_t* pattern, size_t patternLen);

namespace RegLib
{

    class CSystemRegistry : public CSalamanderRegistryExAbstractW
    {
    public:
        virtual BOOL WINAPI ClearKey(HKEY key);
        virtual BOOL WINAPI CreateKey(HKEY key, const wchar_t* name, HKEY& createdKey);
        virtual BOOL WINAPI OpenKey(HKEY key, const wchar_t* name, HKEY& openedKey);
        virtual void WINAPI CloseKey(HKEY key);
        virtual BOOL WINAPI DeleteKey(HKEY key, const wchar_t* name);
        virtual BOOL WINAPI GetValue(HKEY key, const wchar_t* name, DWORD type, LPVOID data, DWORD dataSize);
        virtual BOOL WINAPI SetValue(HKEY key, const wchar_t* name, DWORD type, LPCVOID data, DWORD dataSize);
        virtual BOOL WINAPI DeleteValue(HKEY key, const wchar_t* name);
        virtual BOOL WINAPI GetSize(HKEY key, const wchar_t* name, DWORD type, DWORD& bufferSize);

        virtual BOOL WINAPI EnumKey(HKEY key, DWORD subKeyIndex, std::wstring& name);
        virtual BOOL WINAPI EnumValue(HKEY key, DWORD valIndex, std::wstring& name, LPDWORD valType, LPBYTE data, LPDWORD dataSize);

        virtual void WINAPI RemoveHiddenKeysAndValues() {}
        virtual BOOL WINAPI ClearKeyEx(HKEY key, BOOL doNotDeleteHiddenKeysAndValues, BOOL* keyIsNotEmpty);

        virtual void WINAPI Release();
        virtual BOOL WINAPI Dump(HANDLE /*outputFile*/, const wchar_t* /*clearKeyName*/) { return TRUE; }

    private:
        BOOL ClearKeyAux(HKEY key, BOOL doNotDeleteHiddenKeysAndValues, BOOL* keyIsNotEmpty);
    };

    void CSystemRegistry::Release()
    {
        delete this;
    }

    BOOL CSystemRegistry::ClearKey(HKEY key)
    {
        return ClearKeyAux(key, FALSE, NULL);
    }

    BOOL CSystemRegistry::ClearKeyEx(HKEY key, BOOL doNotDeleteHiddenKeysAndValues, BOOL* keyIsNotEmpty)
    {
        return ClearKeyAux(key, doNotDeleteHiddenKeysAndValues, keyIsNotEmpty);
    }

    BOOL CSystemRegistry::CreateKey(HKEY key, const wchar_t* name, HKEY& createdKey)
    {
        // The class parameter was a `char buff[] = ""` - an empty
        // ANSI string handed to a width-mapped API. NULL says the same thing (no
        // class) and says it in both builds; the buffer only ever existed because
        // the parameter is non-const in the SDK signature.
        // Read/write access covers every operation of this interface (deleting a
        // subkey needs rights on the subkey, not on this key).
        return gRegistry->CreateKey(key, name, createdKey).success;
    }

    BOOL CSystemRegistry::OpenKey(HKEY key, const wchar_t* name, HKEY& openedKey)
    {
        return gRegistry->OpenKeyReadWrite(key, name, openedKey).success;
    }

    void CSystemRegistry::CloseKey(HKEY key)
    {
        gRegistry->CloseKey(key);
    }

    BOOL CSystemRegistry::DeleteKey(HKEY key, const wchar_t* name)
    {
        return gRegistry->DeleteKey(key, name).success;
    }

    // String reads are terminated and size queries leave room for the terminators
    // (SalRegQueryValueExCompat), as this interface has always promised.


    BOOL CSystemRegistry::GetValue(HKEY key, const wchar_t* name, DWORD type, LPVOID data, DWORD dataSize)
    {
        DWORD realType;

        return (ERROR_SUCCESS == SalRegQueryValueExCompat(key, name, &realType, (BYTE*)data, &dataSize)) && (realType == type);
    }

    BOOL CSystemRegistry::SetValue(HKEY key, const wchar_t* name, DWORD type, LPCVOID data, DWORD dataSize)
    {
        return gRegistry->WriteValue(key, name, static_cast<RegValueType>(type), data, dataSize).success;
    }

    BOOL CSystemRegistry::DeleteValue(HKEY key, const wchar_t* name)
    {
        return gRegistry->DeleteValue(key, name).success;
    }

    BOOL CSystemRegistry::GetSize(HKEY key, const wchar_t* name, DWORD type, DWORD& dataSize)
    {
        DWORD realType;

        return (ERROR_SUCCESS == SalRegQueryValueExCompat(key, name, &realType, NULL, &dataSize)) && (realType == type);
    }

    BOOL CSystemRegistry::EnumKey(HKEY key, DWORD subKeyIndex, std::wstring& name)
    {
        return gRegistry->EnumSubKeyAt(key, subKeyIndex, name).success;
    }

    BOOL CSystemRegistry::EnumValue(HKEY key, DWORD valIndex, std::wstring& name, LPDWORD valType, LPBYTE data, LPDWORD dataSize)
    {
        return gRegistry->EnumValueAt(key, valIndex, name, valType, data, dataSize).success;
    }

    BOOL CSystemRegistry::ClearKeyAux(HKEY key, BOOL doNotDeleteHiddenKeysAndValues, BOOL* keyIsNotEmpty)
    {
        std::wstring name;
        HKEY subKey;
        DWORD index = 0;

        while (EnumKey(key, index, name))
        {
            if (!doNotDeleteHiddenKeysAndValues ||
                !::StrEndsWith(name.c_str(), L".hidden", SizeOf(L".hidden") - 1))
            {
                if (gRegistry->OpenKeyReadWrite(key, name.c_str(), subKey).success)
                {
                    BOOL subkeyIsNotEmpty = FALSE;
                    BOOL ret = ClearKeyAux(subKey, doNotDeleteHiddenKeysAndValues, &subkeyIsNotEmpty);
                    if (subkeyIsNotEmpty && keyIsNotEmpty != NULL)
                        *keyIsNotEmpty = TRUE;

                    gRegistry->CloseKey(subKey);
                    if (!ret || !subkeyIsNotEmpty && !gRegistry->DeleteKey(key, name.c_str()).success)
                        return FALSE;
                    if (subkeyIsNotEmpty)
                        index++;
                }
                else
                {
                    return FALSE;
                }
            }
            else
            {
                if (keyIsNotEmpty != NULL)
                    *keyIsNotEmpty = TRUE;
                index++;
            }
        }

        index = 0;
        while (EnumValue(key, index, name, NULL, NULL, NULL))
        {
            if (!doNotDeleteHiddenKeysAndValues ||
                !::StrEndsWith(name.c_str(), L".hidden", SizeOf(L".hidden") - 1))
            {
                if (!gRegistry->DeleteValue(key, name.c_str()).success)
                { // Unable to delete values in specified key (in registry)
                    break;
                }
            }
            else
            {
                if (keyIsNotEmpty != NULL)
                    *keyIsNotEmpty = TRUE;
                index++;
            }
        }

        return TRUE;
    }

} // namespace RegLib

CSalamanderRegistryExAbstractW* REG_SysRegistryFactoryW()
{
    try
    {
        return new RegLib::CSystemRegistry();
    }
    catch (...)
    {
        return NULL;
    }
}
