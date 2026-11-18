// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CommandBindingsConfig.h"
#include <limits>

namespace sally::commands
{
namespace
{
constexpr std::uint32_t Magic = 0x31414353; // SCA1, little endian
constexpr std::size_t MaxBytes = 4 * 1024 * 1024; // Configuration input/DoS bound, not text storage capacity.
constexpr wchar_t Subkey[] = L"CommandActions\\V1";
std::mutex PersistenceMutex;

std::uint32_t Checksum(const std::uint8_t* data, std::size_t size)
{
    std::uint32_t crc = 0xffffffffu;
    for (std::size_t i = 0; i < size; ++i)
    {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

void SetNumber(std::vector<std::uint8_t>& out, std::size_t position, std::uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i)
        out[position + i] = static_cast<std::uint8_t>(value >> (8 * i));
}

void Number(std::vector<std::uint8_t>& out, std::uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i)
        out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
}
void String(std::vector<std::uint8_t>& out, const std::wstring& value)
{
    Number(out, static_cast<std::uint32_t>(value.size()));
    for (wchar_t ch : value)
    {
        out.push_back(static_cast<std::uint8_t>(ch));
        out.push_back(static_cast<std::uint8_t>(ch >> 8));
    }
}
struct Reader
{
    const std::vector<std::uint8_t>& Bytes;
    std::size_t Pos;
    std::size_t End;
    bool Number(std::uint32_t& value)
    {
        if (End - Pos < 4)
            return false;
        value = 0;
        for (unsigned i = 0; i < 4; ++i)
            value |= static_cast<std::uint32_t>(Bytes[Pos++]) << (8 * i);
        return true;
    }
    bool String(std::wstring& value)
    {
        std::uint32_t size;
        if (!Number(size) || size > (End - Pos) / 2)
            return false;
        value.clear();
        for (std::uint32_t i = 0; i < size; ++i)
        {
            const auto ch = static_cast<wchar_t>(Bytes[Pos] | (static_cast<unsigned>(Bytes[Pos + 1]) << 8));
            Pos += 2;
            if (!ch)
                return false;
            // Semantic UTF-16: reject isolated surrogates, preserve valid pairs.
            if (ch >= 0xd800 && ch <= 0xdbff)
            {
                if (++i >= size)
                    return false;
                const auto low = static_cast<wchar_t>(Bytes[Pos] | (static_cast<unsigned>(Bytes[Pos + 1]) << 8));
                Pos += 2;
                if (low < 0xdc00 || low > 0xdfff)
                    return false;
                value.push_back(ch);
                value.push_back(low);
            }
            else if (ch >= 0xdc00 && ch <= 0xdfff)
                return false;
            else
                value.push_back(ch);
        }
        return true;
    }
};
void Record(std::vector<std::uint8_t>& out, std::uint32_t type, const std::vector<std::uint8_t>& data)
{
    Number(out, type);
    Number(out, static_cast<std::uint32_t>(data.size()));
    out.insert(out.end(), data.begin(), data.end());
}
struct Key
{
    IRegistry& Registry;
    HKEY Handle = nullptr;
    ~Key() { if (Handle) Registry.CloseKey(Handle); }
};
}

bool EncodeSettings(const BindingSettings& settings, std::vector<std::uint8_t>& bytes)
{
    std::vector<std::uint8_t> result;
    Number(result, Magic);
    Number(result, 1);
    Number(result, 0); // body size
    Number(result, 0); // CRC32 of the complete body
    std::vector<std::uint8_t> data;
    String(data, settings.Preset);
    Record(result, 1, data);
    for (const auto& pair : settings.Overrides)
    {
        if (!ValidIdentity(pair.first))
            return false;
        data.clear();
        String(data, pair.first);
        Number(data, static_cast<std::uint32_t>(pair.second.size()));
        for (const auto& binding : pair.second)
        {
            if (!ValidIdentity(binding.Context) || !binding.Key.Valid())
                return false;
            String(data, binding.Context);
            Number(data, binding.Key.Key);
            Number(data, binding.Key.Modifiers);
        }
        Record(result, 2, data);
        if (result.size() > MaxBytes)
            return false;
    }
    for (const auto& pair : settings.LegacyPluginBindings)
    {
        if (!ValidIdentity(pair.first))
            return false;
        data.clear();
        String(data, pair.first);
        Number(data, pair.second);
        Record(result, 3, data);
        if (result.size() > MaxBytes)
            return false;
    }
    if (settings.LegacyTabPresetImported)
    {
        data.clear();
        Number(data, 1);
        Record(result, 4, data);
    }
    for (const auto& unknown : settings.UnknownRecords)
    {
        Reader check{unknown, 0, unknown.size()};
        std::uint32_t type, size;
        if (!check.Number(type) || type <= 4 || !check.Number(size) || size != unknown.size() - check.Pos)
            return false;
        result.insert(result.end(), unknown.begin(), unknown.end());
        if (result.size() > MaxBytes)
            return false;
    }
    SetNumber(result, 8, static_cast<std::uint32_t>(result.size() - 16));
    SetNumber(result, 12, Checksum(result.data() + 16, result.size() - 16));
    // Use the same decoder to reject invalid UTF-16 or duplicate bindings before
    // persisting. This also keeps the writer/reader acceptance domains identical.
    BindingSettings checked;
    if (!DecodeSettings(result, checked))
        return false;
    bytes = std::move(result);
    return true;
}

bool DecodeSettings(const std::vector<std::uint8_t>& bytes, BindingSettings& settings)
{
    if (bytes.size() > MaxBytes)
        return false;
    Reader input{bytes, 0, bytes.size()};
    std::uint32_t magic, schema, size, checksum;
    if (!input.Number(magic) || magic != Magic || !input.Number(schema) || schema != 1 ||
        !input.Number(size) || !input.Number(checksum) || size != bytes.size() - input.Pos ||
        checksum != Checksum(bytes.data() + input.Pos, size))
        return false;
    BindingSettings result;
    bool presetSeen = false, tabMigrationSeen = false;
    while (input.Pos < input.End)
    {
        const auto start = input.Pos;
        std::uint32_t type, size;
        if (!input.Number(type) || !input.Number(size) || size > input.End - input.Pos)
            return false;
        Reader record{bytes, input.Pos, input.Pos + size};
        input.Pos += size;
        if (type == 1)
        {
            if (presetSeen || !record.String(result.Preset))
                return false;
            presetSeen = true;
        }
        else if (type == 2)
        {
            std::wstring id;
            std::uint32_t count;
            if (!record.String(id) || !ValidIdentity(id) || result.Overrides.count(id) ||
                !record.Number(count) || count > (record.End - record.Pos) / 12)
                return false;
            BindingList list;
            for (std::uint32_t i = 0; i < count; ++i)
            {
                Binding binding;
                std::uint32_t key, modifiers;
                if (!record.String(binding.Context) || !ValidIdentity(binding.Context) ||
                    !record.Number(key) || key > 0xffff || !record.Number(modifiers) || modifiers > 0xffff)
                    return false;
                binding.Key = {static_cast<std::uint16_t>(key), static_cast<std::uint16_t>(modifiers)};
                if (!binding.Key.Valid())
                    return false;
                for (const auto& existing : list)
                    if (existing == binding)
                        return false;
                list.push_back(std::move(binding));
            }
            result.Overrides.emplace(std::move(id), std::move(list));
        }
        else if (type == 3)
        {
            std::wstring id;
            std::uint32_t hotkey;
            if (!record.String(id) || !ValidIdentity(id) || result.LegacyPluginBindings.count(id) || !record.Number(hotkey))
                return false;
            result.LegacyPluginBindings.emplace(std::move(id), hotkey);
        }
        else if (type == 4)
        {
            std::uint32_t version;
            if (tabMigrationSeen || !record.Number(version) || version != 1) return false;
            tabMigrationSeen = result.LegacyTabPresetImported = true;
        }
        else if (type > 4)
        {
            result.UnknownRecords.emplace_back(bytes.begin() + start, bytes.begin() + input.Pos);
            record.Pos = record.End;
        }
        else
            return false;
        if (record.Pos != record.End)
            return false;
    }
    if (!presetSeen)
        return false;
    settings = std::move(result);
    return true;
}

RegistryResult LoadSettings(IRegistry& registry, HKEY profile, BindingSettings& settings)
{
    std::lock_guard<std::mutex> lock(PersistenceMutex);
    Key root{registry};
    auto status = registry.OpenKeyRead(profile, Subkey, root.Handle);
    if (status.notFound())
    {
        settings = {};
        return RegistryResult::Ok();
    }
    if (!status.success)
        return status;
    DWORD slot = 0;
    status = registry.GetDWord(root.Handle, L"Active", slot);
    if (status.notFound())
    {
        // A first Save may have failed during staging; no marker means no commit.
        settings = {};
        return RegistryResult::Ok();
    }
    if (!status.success)
        return status;
    if (slot > 1)
        return RegistryResult::Error(ERROR_INVALID_DATA);
    std::vector<std::uint8_t> bytes;
    status = registry.GetBinary(root.Handle, slot ? L"Slot1" : L"Slot0", bytes);
    if (!status.success)
        return status;
    return DecodeSettings(bytes, settings) ? RegistryResult::Ok() : RegistryResult::Error(ERROR_INVALID_DATA);
}

RegistryResult SaveSettings(IRegistry& registry, HKEY profile, const BindingSettings& settings)
{
    std::lock_guard<std::mutex> lock(PersistenceMutex);
    std::vector<std::uint8_t> bytes;
    if (!EncodeSettings(settings, bytes))
        return RegistryResult::Error(ERROR_INVALID_DATA);
    Key root{registry};
    auto status = registry.CreateKey(profile, Subkey, root.Handle);
    if (!status.success)
        return status;
    DWORD active = 1;
    status = registry.GetDWord(root.Handle, L"Active", active);
    if (!status.success && !status.notFound())
        return status;
    if (active > 1)
        return RegistryResult::Error(ERROR_INVALID_DATA);
    const DWORD next = active ^ 1;
    const auto slot = next ? L"Slot1" : L"Slot0";
    status = registry.SetBinary(root.Handle, slot, bytes.data(), bytes.size());
    if (!status.success)
        return status;
    status = registry.FlushKey(root.Handle);
    if (!status.success)
        return status;
    std::vector<std::uint8_t> check;
    status = registry.GetBinary(root.Handle, slot, check);
    if (!status.success)
        return status;
    if (check != bytes)
        return RegistryResult::Error(ERROR_INVALID_DATA);
    // SetDWord is the commit point. Do not perform a fallible operation after it
    // and report failure even though the selected generation has changed.
    return registry.SetDWord(root.Handle, L"Active", next);
}
}
