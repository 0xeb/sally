// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "RegistryWriteBatch.h"

namespace sally::configuration
{
    class CheckedRegistryWriter final : public IRegistry
    {
    public:
        explicit CheckedRegistryWriter(IRegistry& store) : Store(store) {}
        RegistryResult Result() const { return Batch.result; }
        RegistryResult OpenKeyRead(HKEY h, const wchar_t* n, HKEY& out) override { return Observe(Store.OpenKeyRead(h, n, out), true); }
        RegistryResult OpenKeyReadWrite(HKEY h, const wchar_t* n, HKEY& out) override { return Observe(Store.OpenKeyReadWrite(h, n, out), true); }
        RegistryResult CreateKey(HKEY h, const wchar_t* n, HKEY& out) override { return Observe(Store.CreateKey(h, n, out)); }
        RegistryResult CreateKeyExclusive(HKEY h, const wchar_t* n, HKEY& out) override { return Observe(Store.CreateKeyExclusive(h, n, out)); }
        void CloseKey(HKEY h) override { Store.CloseKey(h); }
        RegistryResult DeleteKey(HKEY h, const wchar_t* n) override { return Observe(Store.DeleteKey(h, n), true); }
        RegistryResult DeleteKeyRecursive(HKEY h, const wchar_t* n) override { return Observe(Store.DeleteKeyRecursive(h, n), true); }
        RegistryResult DeleteValue(HKEY h, const wchar_t* n) override { return Observe(Store.DeleteValue(h, n), true); }
        RegistryResult SetString(HKEY h, const wchar_t* n, const wchar_t* v) override { return Observe(Store.SetString(h, n, v)); }
        RegistryResult SetDWord(HKEY h, const wchar_t* n, DWORD v) override { return Observe(Store.SetDWord(h, n, v)); }
        RegistryResult SetQWord(HKEY h, const wchar_t* n, uint64_t v) override { return Observe(Store.SetQWord(h, n, v)); }
        RegistryResult SetBinary(HKEY h, const wchar_t* n, const void* v, size_t bytes) override { return Observe(Store.SetBinary(h, n, v, bytes)); }
        RegistryResult WriteValue(HKEY h, const wchar_t* n, RegValueType t, const void* v, DWORD bytes) override { return Observe(Store.WriteValue(h, n, t, v, bytes)); }
        RegistryResult GetString(HKEY h, const wchar_t* n, std::wstring& v) override { return Store.GetString(h, n, v); }
        RegistryResult GetDWord(HKEY h, const wchar_t* n, DWORD& v) override { return Store.GetDWord(h, n, v); }
        RegistryResult GetQWord(HKEY h, const wchar_t* n, uint64_t& v) override { return Store.GetQWord(h, n, v); }
        RegistryResult GetBinary(HKEY h, const wchar_t* n, std::vector<uint8_t>& v) override { return Store.GetBinary(h, n, v); }
        RegistryResult GetValue(HKEY h, const wchar_t* n, RegValueType& t, std::vector<uint8_t>& v) override { return Store.GetValue(h, n, t, v); }
        RegistryResult ReadValue(HKEY h, const wchar_t* n, RegValueType& t, void* v, DWORD& bytes) override { return Store.ReadValue(h, n, t, v, bytes); }
        RegistryResult EnumSubKeys(HKEY h, std::vector<std::wstring>& names) override { return Observe(Store.EnumSubKeys(h, names)); }
        RegistryResult EnumValues(HKEY h, std::vector<std::wstring>& names) override { return Observe(Store.EnumValues(h, names)); }
        bool KeyExists(HKEY h, const wchar_t* n) override { return Store.KeyExists(h, n); }
        bool ValueExists(HKEY h, const wchar_t* n) override { return Store.ValueExists(h, n); }
        RegistryResult CopyTree(HKEY h, const wchar_t* n, HKEY to) override { return Observe(Store.CopyTree(h, n, to)); }
        RegistryResult FlushKey(HKEY h) override { return Observe(Store.FlushKey(h)); }

    private:
        RegistryResult Observe(RegistryResult status, bool optional = false)
        {
            if (!optional || (!status.notFound() && status.errorCode != ERROR_PATH_NOT_FOUND))
                Batch.Add(status);
            return status;
        }
        IRegistry& Store;
        RegistryWriteBatch Batch;
    };
}
