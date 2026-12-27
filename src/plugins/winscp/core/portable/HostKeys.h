// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "SecureShell.h"
#include "SiteStore.h"

namespace winscp {
struct HostKeyRecord
{
    std::string host, keyType, key, fingerprint;
    unsigned port = 22;
    bool revoked = false;
};
enum class HostKeyState { Unknown, Trusted, Changed, Revoked };
HostKeyState ClassifyHostKey(const std::vector<HostKeyRecord>&, const HostKeyQuestion&);
void TrustHostKey(std::vector<HostKeyRecord>&, const HostKeyQuestion&);
std::vector<std::uint8_t> EncodeHostKeys(const std::vector<HostKeyRecord>&);
std::vector<HostKeyRecord> DecodeHostKeys(const std::vector<std::uint8_t>&);
struct HostKeySnapshot { std::vector<HostKeyRecord> keys; unsigned slot = 0; bool recovered = false; };
HostKeySnapshot LoadHostKeys(SiteStorage&);
unsigned SaveHostKeys(SiteStorage&, const std::vector<HostKeyRecord>&, unsigned previousSlot);
}
