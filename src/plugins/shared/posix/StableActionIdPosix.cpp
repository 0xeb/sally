// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "../actions/StableActionId.h"
#include <array>
#include <cstdint>
#include <vector>

namespace sally::plugin_actions
{
namespace
{
constexpr wchar_t Hex[] = L"0123456789abcdef";
constexpr std::array<std::uint32_t, 64> Sha256K = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u};

inline std::uint32_t RotR(std::uint32_t x, unsigned n) { return (x >> n) | (x << (32u - n)); }

std::array<unsigned char, 32> Sha256(const std::vector<unsigned char>& input)
{
    std::array<std::uint32_t, 8> h = {
        0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
        0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};

    std::vector<unsigned char> msg = input;
    const std::uint64_t bitLen = static_cast<std::uint64_t>(input.size()) * 8u;
    msg.push_back(0x80u);
    while ((msg.size() % 64u) != 56u)
        msg.push_back(0u);
    for (int shift = 56; shift >= 0; shift -= 8)
        msg.push_back(static_cast<unsigned char>((bitLen >> shift) & 0xffu));

    for (size_t offset = 0; offset < msg.size(); offset += 64u)
    {
        std::uint32_t w[64]{};
        for (int i = 0; i < 16; ++i)
        {
            const size_t j = offset + static_cast<size_t>(i) * 4u;
            w[i] = (static_cast<std::uint32_t>(msg[j]) << 24) |
                   (static_cast<std::uint32_t>(msg[j + 1]) << 16) |
                   (static_cast<std::uint32_t>(msg[j + 2]) << 8) |
                   static_cast<std::uint32_t>(msg[j + 3]);
        }
        for (int i = 16; i < 64; ++i)
        {
            const std::uint32_t s0 = RotR(w[i - 15], 7) ^ RotR(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const std::uint32_t s1 = RotR(w[i - 2], 17) ^ RotR(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }

        std::uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
        std::uint32_t e = h[4], f = h[5], g = h[6], k = h[7];
        for (int i = 0; i < 64; ++i)
        {
            const std::uint32_t S1 = RotR(e, 6) ^ RotR(e, 11) ^ RotR(e, 25);
            const std::uint32_t ch = (e & f) ^ ((~e) & g);
            const std::uint32_t temp1 = k + S1 + ch + Sha256K[i] + w[i];
            const std::uint32_t S0 = RotR(a, 2) ^ RotR(a, 13) ^ RotR(a, 22);
            const std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const std::uint32_t temp2 = S0 + maj;
            k = g; g = f; f = e; e = d + temp1;
            d = c; c = b; b = a; a = temp1 + temp2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d;
        h[4] += e; h[5] += f; h[6] += g; h[7] += k;
    }

    std::array<unsigned char, 32> out{};
    for (int i = 0; i < 8; ++i)
    {
        out[i * 4 + 0] = static_cast<unsigned char>((h[i] >> 24) & 0xffu);
        out[i * 4 + 1] = static_cast<unsigned char>((h[i] >> 16) & 0xffu);
        out[i * 4 + 2] = static_cast<unsigned char>((h[i] >> 8) & 0xffu);
        out[i * 4 + 3] = static_cast<unsigned char>(h[i] & 0xffu);
    }
    return out;
}
}

bool HashUtf16ActionIdentity(const std::wstring& path, std::wstring& digest)
{
    digest.clear();
    if (path.empty() || path.find(L'\0') != std::wstring::npos)
        return false;
    std::vector<unsigned char> encoded;
    encoded.reserve(path.size() * 2u);
    auto appendUnit = [&encoded](std::uint16_t unit) {
        encoded.push_back(static_cast<unsigned char>(unit & 0xffu));
        encoded.push_back(static_cast<unsigned char>(unit >> 8));
    };
    for (const wchar_t ch : path)
    {
        const std::uint32_t cp = static_cast<std::uint32_t>(ch);
        if (cp <= 0xffffu)
            appendUnit(static_cast<std::uint16_t>(cp));
        else if (cp <= 0x10ffffu)
        {
            const std::uint32_t v = cp - 0x10000u;
            appendUnit(static_cast<std::uint16_t>(0xd800u + (v >> 10)));
            appendUnit(static_cast<std::uint16_t>(0xdc00u + (v & 0x3ffu)));
        }
        else
            return false;
    }
    const auto hash = Sha256(encoded);
    digest.reserve(hash.size() * 2u);
    for (const auto byte : hash)
    {
        digest += Hex[byte >> 4];
        digest += Hex[byte & 15];
    }
    return true;
}
}
