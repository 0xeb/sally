// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include <windows.h>
#include <bcrypt.h>
#include "StableActionId.h"
#include <array>
#include <limits>
#include <vector>
namespace sally::plugin_actions
{
namespace
{
constexpr wchar_t Hex[] = L"0123456789abcdef";
struct HashHandles
{
    BCRYPT_ALG_HANDLE Algorithm = nullptr;
    BCRYPT_HASH_HANDLE Hash = nullptr;
    ~HashHandles()
    {
        if (Hash) BCryptDestroyHash(Hash);
        if (Algorithm) BCryptCloseAlgorithmProvider(Algorithm, 0);
    }
};

}
bool HashUtf16ActionIdentity(const std::wstring& path, std::wstring& digest)
{
    static_assert(sizeof(wchar_t) == 2, "Windows action identities use UTF-16 code units");
    digest.clear();
    if (path.empty() || path.find(L'\0') != std::wstring::npos ||
        path.size() > (std::numeric_limits<ULONG>::max)() / 2) return false;
    std::vector<unsigned char> encoded;
    encoded.reserve(path.size() * 2);
    for (const auto unit : path)
    {
        encoded.push_back(static_cast<unsigned char>(unit & 255));
        encoded.push_back(static_cast<unsigned char>(static_cast<unsigned>(unit) >> 8));
    }
    HashHandles handles;
    if (BCryptOpenAlgorithmProvider(&handles.Algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0 ||
        BCryptCreateHash(handles.Algorithm, &handles.Hash, nullptr, 0, nullptr, 0, 0) < 0 ||
        BCryptHashData(handles.Hash, encoded.data(), static_cast<ULONG>(encoded.size()), 0) < 0) return false;
    std::array<unsigned char, 32> hash{}; // the SHA-256 protocol digest, not path storage
    if (BCryptFinishHash(handles.Hash, hash.data(), static_cast<ULONG>(hash.size()), 0) < 0) return false;
    digest.reserve(hash.size() * 2);
    for (const auto byte : hash)
    {
        digest += Hex[byte >> 4];
        digest += Hex[byte & 15];
    }
    return true;
}

}
