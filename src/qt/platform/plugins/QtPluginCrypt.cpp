// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

// native's CSalamanderCrypt (zip.cpp) for the Qt plugin host: the plugins' AES (WinZip AE-1/AE-2) and SHA-1

#include "QtPluginCrypt.h"
#include "QtPluginSdk.h"
#include "plugins/shared/spl_crypt.h"

#include "common/dep/crypt/fileenc.h"
#include "common/dep/crypt/sha1.h"

namespace sally::qt
{
namespace
{
class HostCrypt final : public CSalamanderCryptAbstract
{
public:
    int WINAPI AESInit(CSalAES* aes, int mode, LPCSTR pwd, size_t pwd_len, LPBYTE salt, LPWORD pwd_ver) override
    {
        static_assert(sizeof(CSalAES) == sizeof(fcrypt_ctx), "the SDK's AES record is the library's context");
        return fcrypt_init(mode, reinterpret_cast<const unsigned char*>(pwd), static_cast<unsigned int>(pwd_len), salt,
                           reinterpret_cast<unsigned char*>(pwd_ver), reinterpret_cast<fcrypt_ctx*>(aes));
    }
    void WINAPI AESEncrypt(CSalAES* aes, LPVOID data, size_t dataLen) override
    {
        fcrypt_encrypt(static_cast<unsigned char*>(data), static_cast<unsigned int>(dataLen), reinterpret_cast<fcrypt_ctx*>(aes));
    }
    void WINAPI AESDecrypt(CSalAES* aes, LPVOID data, size_t dataLen) override
    {
        fcrypt_decrypt(static_cast<unsigned char*>(data), static_cast<unsigned int>(dataLen), reinterpret_cast<fcrypt_ctx*>(aes));
    }
    void WINAPI AESEnd(CSalAES* aes, LPBYTE mac, LPDWORD pMacLen) override
    {
        if (pMacLen != nullptr)
            *pMacLen = SAL_AES_MAC_LENGTH(aes->mode);
        fcrypt_end(mac, reinterpret_cast<fcrypt_ctx*>(aes));
    }
    void WINAPI SHA1Init(CSalSHA1* sha1) override
    {
        static_assert(sizeof(CSalSHA1) == sizeof(SHA1_Context), "the SDK's SHA-1 record is the library's context");
        ::SHA1Init(reinterpret_cast<SHA1_CTX*>(sha1));
    }
    void WINAPI SHA1Update(CSalSHA1* sha1, const LPBYTE data, size_t dataLen) override
    {
        ::SHA1Update(reinterpret_cast<SHA1_CTX*>(sha1), data, static_cast<unsigned int>(dataLen));
    }
    void WINAPI SHA1Final(CSalSHA1* sha1, BYTE digest[20]) override
    {
        ::SHA1Final(digest, reinterpret_cast<SHA1_CTX*>(sha1));
    }
};
} // namespace

CSalamanderCryptAbstract* QtPluginCrypt()
{
    static HostCrypt crypt;
    return &crypt;
}
} // namespace sally::qt
