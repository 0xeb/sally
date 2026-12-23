// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "dep/crypt/fileenc.h"

#include <cstdint>
#include <cstring>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace sally::passwords
{
inline constexpr std::uint8_t SignatureUtf8Scrambled = 3;
inline constexpr std::uint8_t SignatureUtf8Encrypted = 4;
inline constexpr int AesMode = 3;
inline constexpr std::uint32_t VerifierMagic = 0x3256504Du;
inline constexpr std::uint32_t VerifierVersion = 2u;
inline constexpr size_t VerifierSize = 50;
inline constexpr size_t LengthDigits = 10;
inline constexpr size_t MaxKeyBytes = 256;

using RandomByte = std::function<std::uint8_t()>;

inline const unsigned char* ScrambleTable()
{
    static const unsigned char table[256] = {
        0, 223, 235, 233, 240, 185, 88, 102, 22, 130, 27, 53, 79, 125, 66, 201,
        90, 71, 51, 60, 134, 104, 172, 244, 139, 84, 91, 12, 123, 155, 237, 151,
        192, 6, 87, 32, 211, 38, 149, 75, 164, 145, 52, 200, 224, 226, 156, 50,
        136, 190, 232, 63, 129, 209, 181, 120, 28, 99, 168, 94, 198, 40, 238, 112,
        55, 217, 124, 62, 227, 30, 36, 242, 208, 138, 174, 231, 26, 54, 214, 148,
        37, 157, 19, 137, 187, 111, 228, 39, 110, 17, 197, 229, 118, 246, 153, 80,
        21, 128, 69, 117, 234, 35, 58, 67, 92, 7, 132, 189, 5, 103, 10, 15,
        252, 195, 70, 147, 241, 202, 107, 49, 20, 251, 133, 76, 204, 73, 203, 135,
        184, 78, 194, 183, 1, 121, 109, 11, 143, 144, 171, 161, 48, 205, 245, 46,
        31, 72, 169, 131, 239, 160, 25, 207, 218, 146, 43, 140, 127, 255, 81, 98,
        42, 115, 173, 142, 114, 13, 2, 219, 57, 56, 24, 126, 3, 230, 47, 215,
        9, 44, 159, 33, 249, 18, 93, 95, 29, 113, 220, 89, 97, 182, 248, 64,
        68, 34, 4, 82, 74, 196, 213, 165, 179, 250, 108, 254, 59, 14, 236, 175,
        85, 199, 83, 106, 77, 178, 167, 225, 45, 247, 163, 158, 8, 221, 61, 191,
        119, 16, 253, 105, 186, 23, 170, 100, 216, 65, 162, 122, 150, 176, 154, 193,
        206, 222, 188, 152, 210, 243, 96, 41, 86, 180, 101, 177, 166, 141, 212, 116};
    return table;
}

inline bool IsPasswordSecure(const std::wstring& password)
{
    int lower = 0, upper = 0, digit = 0, other = 0;
    for (wchar_t c : password)
    {
        if (c >= L'a' && c <= L'z')
            lower = 1;
        else if (c >= L'A' && c <= L'Z')
            upper = 1;
        else if (c >= L'0' && c <= L'9')
            digit = 1;
        else
            other = 1;
    }
    return password.size() >= 6 && lower + upper + digit + other >= 2;
}

inline std::string ScrambleUtf8(const std::string& text, const RandomByte& random)
{
    const size_t length = text.size();
    const size_t content = length + LengthDigits;
    const size_t total = (content / 17) * 17 + 17;
    const size_t padding = total - content;
    std::string out(total, '\0');
    for (size_t i = 0; i < padding; i++)
    {
        int value = 0;
        while (value <= 0 || value > 255 || (value >= '0' && value <= '9'))
            value = random();
        out[i] = static_cast<char>(value);
    }
    size_t remaining = length;
    for (size_t i = 0; i < LengthDigits; i++)
    {
        out[padding + i] = static_cast<char>('0' + remaining % 10);
        remaining /= 10;
    }
    std::memcpy(out.data() + padding + LengthDigits, text.data(), length);
    const unsigned char* table = ScrambleTable();
    int last = 31;
    for (char& value : out)
    {
        last = (last + static_cast<unsigned char>(value)) % 255 + 1;
        value = static_cast<char>(table[last]);
    }
    return out;
}

inline std::optional<std::string> UnscrambleUtf8(const std::uint8_t* bytes, size_t size)
{
    unsigned char unscramble[256];
    const unsigned char* table = ScrambleTable();
    for (int i = 0; i < 256; i++)
        unscramble[table[i]] = static_cast<unsigned char>(i);
    std::string decoded(reinterpret_cast<const char*>(bytes), size);
    int last = 31;
    for (char& value : decoded)
    {
        int original = static_cast<int>(unscramble[static_cast<unsigned char>(value)]) - 1 - (last % 255);
        if (original <= 0)
            original += 255;
        value = static_cast<char>(original);
        last = (last + original) % 255 + 1;
    }
    size_t offset = 0;
    while (offset < decoded.size() && (decoded[offset] < '0' || decoded[offset] > '9'))
        offset++;
    if (decoded.size() - offset < LengthDigits)
        return std::nullopt;
    size_t length = 0, multiplier = 1;
    for (size_t i = 0; i < LengthDigits; i++)
    {
        const char d = decoded[offset + i];
        if (d < '0' || d > '9')
            return std::nullopt;
        length += static_cast<size_t>(d - '0') * multiplier;
        multiplier *= 10;
    }
    const size_t total = ((length + LengthDigits) / 17) * 17 + 17;
    if (total != decoded.size() || decoded.size() - offset - LengthDigits != length)
        return std::nullopt;
    return decoded.substr(decoded.size() - length);
}

namespace detail
{
inline bool AesInit(const std::string& key, const std::uint8_t* salt, fcrypt_ctx& cx)
{
    if (key.empty() || key.size() > MaxKeyBytes)
        return false;
    unsigned char verifier[PWD_VER_LENGTH];
    return fcrypt_init(AesMode, reinterpret_cast<const unsigned char*>(key.data()), static_cast<unsigned int>(key.size()),
                       salt, verifier, &cx) == 0;
}

inline void Wipe(void* data, size_t size)
{
    volatile unsigned char* p = static_cast<volatile unsigned char*>(data);
    while (size--)
        *p++ = 0;
}
}

inline std::optional<std::vector<std::uint8_t>> EncryptPassword(const std::string& plainUtf8, const std::string& masterKey,
                                                                bool encrypt, const RandomByte& random)
{
    if (encrypt && masterKey.empty())
        return std::nullopt;
    std::string scrambled = ScrambleUtf8(plainUtf8, random);
    std::vector<std::uint8_t> out;
    if (!encrypt)
    {
        out.push_back(SignatureUtf8Scrambled);
        out.insert(out.end(), scrambled.begin(), scrambled.end());
        detail::Wipe(scrambled.data(), scrambled.size());
        return out;
    }
    out.resize(1 + 16 + scrambled.size() + 10);
    out[0] = SignatureUtf8Encrypted;
    for (size_t i = 0; i < 16; i++)
        out[1 + i] = random();
    std::memcpy(out.data() + 17, scrambled.data(), scrambled.size());
    detail::Wipe(scrambled.data(), scrambled.size());
    fcrypt_ctx cx;
    if (!detail::AesInit(masterKey, out.data() + 1, cx))
        return std::nullopt;
    fcrypt_encrypt(out.data() + 17, static_cast<unsigned int>(out.size() - 27), &cx);
    fcrypt_end(out.data() + out.size() - 10, &cx);
    detail::Wipe(&cx, sizeof(cx));
    return out;
}

inline bool IsEncrypted(const std::vector<std::uint8_t>& stored)
{
    return !stored.empty() && (stored[0] == SignatureUtf8Encrypted || stored[0] == 2);
}

inline std::optional<std::string> DecryptPassword(const std::vector<std::uint8_t>& stored, const std::string& masterKey)
{
    if (stored.size() <= 1)
        return std::nullopt;
    if (stored[0] == SignatureUtf8Scrambled)
        return UnscrambleUtf8(stored.data() + 1, stored.size() - 1);
    if (stored[0] != SignatureUtf8Encrypted || stored.size() < 1 + 16 + 10 + 1 || masterKey.empty())
        return std::nullopt;
    std::vector<std::uint8_t> payload(stored.begin() + 17, stored.end() - 10);
    fcrypt_ctx cx;
    if (!detail::AesInit(masterKey, stored.data() + 1, cx))
        return std::nullopt;
    fcrypt_decrypt(payload.data(), static_cast<unsigned int>(payload.size()), &cx);
    unsigned char mac[10];
    fcrypt_end(mac, &cx);
    detail::Wipe(&cx, sizeof(cx));
    if (std::memcmp(mac, stored.data() + stored.size() - 10, 10) != 0)
    {
        detail::Wipe(payload.data(), payload.size());
        return std::nullopt;
    }
    std::optional<std::string> text = UnscrambleUtf8(payload.data(), payload.size());
    detail::Wipe(payload.data(), payload.size());
    return text;
}

inline std::optional<std::vector<std::uint8_t>> CreateVerifier(const std::string& masterKey, const RandomByte& random)
{
    std::vector<std::uint8_t> v(VerifierSize, 0);
    auto put32 = [&v](size_t at, std::uint32_t x) {
        for (int i = 0; i < 4; i++)
            v[at + i] = static_cast<std::uint8_t>(x >> (8 * i));
    };
    put32(0, VerifierMagic);
    put32(4, VerifierVersion);
    for (size_t i = 0; i < 32; i++)
        v[8 + i] = random();
    fcrypt_ctx cx;
    if (!detail::AesInit(masterKey, v.data() + 8, cx))
        return std::nullopt;
    fcrypt_encrypt(v.data() + 24, 16, &cx);
    fcrypt_end(v.data() + 40, &cx);
    detail::Wipe(&cx, sizeof(cx));
    return v;
}

inline bool VerifyMasterPassword(const std::vector<std::uint8_t>& verifier, const std::string& masterKey)
{
    if (verifier.size() != VerifierSize)
        return false;
    auto get32 = [&verifier](size_t at) {
        std::uint32_t x = 0;
        for (int i = 0; i < 4; i++)
            x |= static_cast<std::uint32_t>(verifier[at + i]) << (8 * i);
        return x;
    };
    if (get32(0) != VerifierMagic || get32(4) != VerifierVersion)
        return false;
    std::uint8_t dummy[16];
    std::memcpy(dummy, verifier.data() + 24, 16);
    fcrypt_ctx cx;
    if (!detail::AesInit(masterKey, verifier.data() + 8, cx))
        return false;
    fcrypt_decrypt(dummy, 16, &cx);
    unsigned char mac[10];
    fcrypt_end(mac, &cx);
    detail::Wipe(&cx, sizeof(cx));
    return std::memcmp(mac, verifier.data() + 40, 10) == 0;
}
}
