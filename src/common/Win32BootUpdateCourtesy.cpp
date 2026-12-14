// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#include "update/BootUpdateCourtesy.h"

#ifdef SAL_ENABLE_BOOT_UPDATE_COURTESY
#include "IRegistry.h"
#include <sddl.h>
#include <array>
#include <memory>
#include <string>

namespace Sally::Update
{
namespace
{
    constexpr wchar_t BootKey[] = L"SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Memory Management\\PrefetchParameters";
    // Deliberately independent of profiles and SALLY_CONFIG_ROOT.
    constexpr wchar_t SharedKey[] = L"Software\\Sally\\Shared\\ManagedUpdateBoot";

    class Storage final : public IBootCourtesyStorage
    {
        HANDLE Mutex = nullptr;
        bool Owned = false;
    public:
        ~Storage() override { Release(); if (Mutex) CloseHandle(Mutex); }
        DWORD ReadBootId(DWORD& boot) override
        {
            DWORD type = 0, bytes = sizeof(boot);
            const auto result = RegGetValueW(HKEY_LOCAL_MACHINE, BootKey, L"BootId", RRF_RT_REG_DWORD, &type, &boot, &bytes);
            return result == ERROR_SUCCESS && bytes != sizeof(boot) ? ERROR_INVALID_DATA : result;
        }
        DWORD Acquire(bool& abandoned) override
        {
            HANDLE token = nullptr;
            if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return GetLastError();
            struct Close { HANDLE Value; ~Close() { CloseHandle(Value); } } close{token};
            DWORD bytes = 0;
            GetTokenInformation(token, TokenUser, nullptr, 0, &bytes);
            if (!bytes || GetLastError() != ERROR_INSUFFICIENT_BUFFER) return ERROR_INVALID_DATA;
            std::vector<unsigned char> user(bytes);
            if (!GetTokenInformation(token, TokenUser, user.data(), bytes, &bytes)) return GetLastError();
            LPWSTR text = nullptr;
            if (!ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(user.data())->User.Sid, &text)) return GetLastError();
            const std::wstring sid(text); LocalFree(text);
            const auto descriptorText = L"D:P(A;;GA;;;SY)(A;;GA;;;" + sid + L")S:(ML;;NW;;;ME)";
            PSECURITY_DESCRIPTOR descriptor = nullptr;
            if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(descriptorText.c_str(), SDDL_REVISION_1, &descriptor, nullptr)) return GetLastError();
            SECURITY_ATTRIBUTES attributes{sizeof(attributes), descriptor, FALSE};
            const auto name = L"Global\\Sally.ManagedUpdateBoot." + sid;
            Mutex = CreateMutexExW(&attributes, name.c_str(), 0, SYNCHRONIZE | MUTEX_MODIFY_STATE);
            const DWORD error = Mutex ? ERROR_SUCCESS : GetLastError();
            LocalFree(descriptor);
            if (!Mutex) return error;
            const DWORD wait = WaitForSingleObject(Mutex, 2000);
            Owned = wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED;
            abandoned = wait == WAIT_ABANDONED;
            return Owned ? ERROR_SUCCESS : wait == WAIT_TIMEOUT ? ERROR_TIMEOUT : GetLastError();
        }
        void Release() override
        {
            if (Owned) { ReleaseMutex(Mutex); Owned = false; }
        }
        DWORD Read(std::vector<unsigned char>& record) override
        {
            std::array<unsigned char, 12> bytes{};
            DWORD count = static_cast<DWORD>(bytes.size()), type = 0;
            const auto result = RegGetValueW(HKEY_CURRENT_USER, SharedKey, L"Decision", RRF_RT_REG_BINARY, &type, bytes.data(), &count);
            if (result != ERROR_SUCCESS) return result;
            if (count != bytes.size()) return ERROR_INVALID_DATA;
            record.assign(bytes.begin(), bytes.end());
            return ERROR_SUCCESS;
        }
        DWORD Write(const std::vector<unsigned char>& record) override
        {
            HKEY key = nullptr;
            const auto opened = RegCreateKeyExW(HKEY_CURRENT_USER, SharedKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr);
            if (opened != ERROR_SUCCESS) return opened;
            const auto result = RegSetValueExW(key, L"Decision", 0, REG_BINARY, record.data(), static_cast<DWORD>(record.size()));
            RegCloseKey(key);
            return result;
        }
    };
    class Provider final : public IBootUpdateCourtesy
    {
    public:
        BootCourtesy Evaluate() override
        {
            try { Storage storage; return EvaluateBootCourtesy(storage, *GetWin32SecureRandom()); }
            catch (...) { return BootCourtesy::Unavailable; }
        }
    };
}
IBootUpdateCourtesy& Win32BootUpdateCourtesy()
{
    static Provider provider;
    return provider;
}
void InitializeBootUpdateCourtesy()
{
    // No UI work or startup wait. Direct updater admission initializes the same
    // persisted decision if it runs before this background request completes.
    QueueUserWorkItem([](void*) -> DWORD {
        Provider provider;
        provider.Evaluate();
        return 0;
    }, nullptr, WT_EXECUTEDEFAULT);
}
} // namespace Sally::Update
#endif
