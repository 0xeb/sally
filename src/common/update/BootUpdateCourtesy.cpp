// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#include "update/BootUpdateCourtesy.h"

#ifdef SAL_ENABLE_BOOT_UPDATE_COURTESY
#include <array>

namespace Sally::Update
{
namespace
{
    DWORD Number(const std::vector<unsigned char>& bytes, size_t at)
    {
        return DWORD(bytes[at]) | (DWORD(bytes[at + 1]) << 8) |
               (DWORD(bytes[at + 2]) << 16) | (DWORD(bytes[at + 3]) << 24);
    }
    void Append(std::vector<unsigned char>& bytes, DWORD number)
    {
        for (int shift = 0; shift != 32; shift += 8)
            bytes.push_back(static_cast<unsigned char>(number >> shift));
    }
}

BootCourtesy EvaluateBootCourtesy(IBootCourtesyStorage& storage, ISecureRandom& random)
{
    DWORD boot = 0;
    if (storage.ReadBootId(boot) != ERROR_SUCCESS)
        return BootCourtesy::Unavailable;
    bool abandoned = false;
    if (storage.Acquire(abandoned) != ERROR_SUCCESS)
        return BootCourtesy::Unavailable;
    struct Unlock { IBootCourtesyStorage& Storage; ~Unlock() { Storage.Release(); } } unlock{storage};
    // Resume can happen while a process is alive. Never retain its old boot counter.
    if (storage.ReadBootId(boot) != ERROR_SUCCESS)
        return BootCourtesy::Unavailable;
    std::vector<unsigned char> record;
    const DWORD read = storage.Read(record);
    if (read == ERROR_SUCCESS)
    {
        if (record.size() != 12 || Number(record, 0) != 1 || Number(record, 8) > 1)
            return BootCourtesy::Unavailable;
        if (Number(record, 4) == boot)
            return Number(record, 8) ? BootCourtesy::Granted : BootCourtesy::Denied;
    }
    else if (read != ERROR_FILE_NOT_FOUND)
        return BootCourtesy::Unavailable;
    if (abandoned)
        return BootCourtesy::Unavailable;
    unsigned char bit = 0;
    if (random.Fill(&bit, 1) != ERROR_SUCCESS)
        return BootCourtesy::Unavailable;
    record.clear();
    Append(record, 1); Append(record, boot); Append(record, bit & 1);
    if (storage.Write(record) != ERROR_SUCCESS)
        return BootCourtesy::Unavailable;
    std::vector<unsigned char> committed;
    if (storage.Read(committed) != ERROR_SUCCESS || committed != record)
        return BootCourtesy::Unavailable;
    return bit & 1 ? BootCourtesy::Granted : BootCourtesy::Denied;
}
} // namespace Sally::Update
#endif
