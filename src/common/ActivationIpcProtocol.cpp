// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#ifdef SALLY_ACTIVATION_IPC_STANDALONE
#define NOMINMAX
#include <windows.h>
#else
#include "precomp.h"
#endif

#include "common/ActivationIpcProtocol.h"
#include "common/StartupActions.h"

#include <cstdio>
#include <cstring>
#include <limits>
#include <new>
#include <stdexcept>
#include <utility>

namespace
{
using sally::cmdline::CommandLineRequest;

bool AddFieldSize(const std::wstring& text, std::size_t& total)
{
    if (text.empty())
        return true;
    if (text.size() > (std::numeric_limits<DWORD>::max)())
        return false;
    const std::size_t chars = text.size() + 1;
    if (chars > ((std::numeric_limits<DWORD>::max)() - total) / sizeof(wchar_t))
        return false;
    total += chars * sizeof(wchar_t);
    return true;
}

void WriteField(std::vector<BYTE>& payload, CActivationPayloadField& field,
                const std::wstring& text, std::size_t& cursor)
{
    if (text.empty())
    {
        field.Offset = 0;
        field.LengthChars = 0;
        return;
    }
    field.Offset = static_cast<DWORD>(cursor);
    field.LengthChars = static_cast<DWORD>(text.size());
    const std::size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    std::memcpy(payload.data() + cursor, text.c_str(), bytes);
    cursor += bytes;
}

bool ReadField(const BYTE* bytes, std::size_t total,
               const CActivationPayloadField& field, std::size_t& cursor,
               std::wstring& output)
{
    if (field.LengthChars == 0)
    {
        if (field.Offset != 0)
            return false;
        output.clear();
        return true;
    }
    if (field.Offset != cursor || (field.Offset & 1u) != 0)
        return false;
    const std::size_t chars = static_cast<std::size_t>(field.LengthChars) + 1;
    if (chars > ((std::numeric_limits<std::size_t>::max)() / sizeof(wchar_t)))
        return false;
    const std::size_t fieldBytes = chars * sizeof(wchar_t);
    if (cursor > total || fieldBytes > total - cursor)
        return false;

    const wchar_t* text = reinterpret_cast<const wchar_t*>(bytes + cursor);
    if (text[field.LengthChars] != L'\0')
        return false;
    for (DWORD i = 0; i < field.LengthChars; ++i)
        if (text[i] == L'\0')
            return false;
    output.assign(text, field.LengthChars);
    cursor += fieldBytes;
    return true;
}
} // namespace

bool BuildActivationPayload(const CommandLineRequest& request,
                            DWORD requestUID, DWORD generation, DWORD senderPID,
                            std::vector<BYTE>& payload)
{
    if (requestUID == 0 || generation == 0 || senderPID == 0 ||
        request.activatePanel > 2 ||
        (request.setMainWindowIconIndex && request.mainWindowIconIndex > 3) ||
        (!request.setMainWindowIconIndex && request.mainWindowIconIndex != 0) ||
        request.setTitlePrefix != !request.titlePrefix.empty())
    {
        return false;
    }

    const bool hasActions = !request.actions.empty();
    std::size_t total = hasActions ? sizeof(CActivationActionsHeader) : sizeof(CActivationPayloadHeader);
    if (!AddFieldSize(request.leftPath, total) ||
        !AddFieldSize(request.rightPath, total) ||
        !AddFieldSize(request.activePath, total) ||
        !AddFieldSize(request.titlePrefix, total) ||
        total > (std::numeric_limits<DWORD>::max)())
    {
        return false;
    }
    if (request.actions.size() > ((std::numeric_limits<DWORD>::max)() - total) / sizeof(DWORD))
        return false;
    for (const auto& name : request.actions)
    {
        sally::actions::StartupAction action;
        if (name.find(L'\0') != std::wstring::npos || !sally::actions::FindStartupAction(name, action))
            return false;
    }
    total += request.actions.size() * sizeof(DWORD);

    try
    {
        std::vector<BYTE> built(total, 0);
        CActivationPayloadHeader* header =
            reinterpret_cast<CActivationPayloadHeader*>(built.data());
        header->Magic = hasActions ? SALLY_ACTIVATION_ACTIONS_MAGIC : SALLY_ACTIVATION_PROTOCOL_MAGIC;
        header->Version = hasActions ? SALLY_ACTIVATION_ACTIONS_VERSION : SALLY_ACTIVATION_PROTOCOL_VERSION;
        header->HeaderSize = hasActions ? sizeof(CActivationActionsHeader) : sizeof(*header);
        if (hasActions)
            reinterpret_cast<CActivationActionsHeader*>(header)->ActionCount = static_cast<DWORD>(request.actions.size());
        header->TotalSize = static_cast<DWORD>(total);
        header->RequestUID = requestUID;
        header->Generation = generation;
        header->SenderPID = senderPID;
        header->ActivatePanel = request.activatePanel;
        header->Flags = (request.setTitlePrefix ? SALLY_ACTIVATION_FLAG_SET_TITLE : 0) |
                        (request.setMainWindowIconIndex ? SALLY_ACTIVATION_FLAG_SET_ICON : 0);
        header->MainWindowIconIndex = request.mainWindowIconIndex;

        std::size_t cursor = header->HeaderSize;
        WriteField(built, header->LeftPath, request.leftPath, cursor);
        WriteField(built, header->RightPath, request.rightPath, cursor);
        WriteField(built, header->ActivePath, request.activePath, cursor);
        WriteField(built, header->TitlePrefix, request.titlePrefix, cursor);
        for (const auto& name : request.actions)
        {
            sally::actions::StartupAction action;
            sally::actions::FindStartupAction(name, action);
            const DWORD code = action == sally::actions::StartupAction::View ? 1u : 2u;
            // UTF-16 field lengths need not leave the cursor DWORD-aligned.
            std::memcpy(built.data() + cursor, &code, sizeof(code));
            cursor += sizeof(code);
        }
        if (cursor != total)
            return false;
        payload.swap(built);
        return true;
    }
    catch (const std::bad_alloc&)
    {
        return false;
    }
    catch (const std::length_error&)
    {
        return false;
    }
}

bool ParseActivationPayload(const void* payload, std::size_t payloadBytes,
                            DWORD expectedRequestUID, DWORD expectedGeneration,
                            DWORD expectedSenderPID, CommandLineRequest& request)
{
    if (payload == nullptr || payloadBytes < sizeof(CActivationPayloadHeader) ||
        payloadBytes > (std::numeric_limits<DWORD>::max)())
    {
        return false;
    }

    const BYTE* bytes = static_cast<const BYTE*>(payload);
    const CActivationPayloadHeader* header =
        reinterpret_cast<const CActivationPayloadHeader*>(bytes);
    const bool hasActions = header->Version == SALLY_ACTIVATION_ACTIONS_VERSION;
    const auto headerSize = hasActions ? sizeof(CActivationActionsHeader) : sizeof(*header);
    if (payloadBytes < headerSize ||
        header->Magic != (hasActions ? SALLY_ACTIVATION_ACTIONS_MAGIC : SALLY_ACTIVATION_PROTOCOL_MAGIC) ||
        header->Version != (hasActions ? SALLY_ACTIVATION_ACTIONS_VERSION : SALLY_ACTIVATION_PROTOCOL_VERSION) ||
        header->HeaderSize != headerSize ||
        header->TotalSize != payloadBytes ||
        header->RequestUID != expectedRequestUID ||
        header->Generation != expectedGeneration ||
        header->SenderPID != expectedSenderPID ||
        header->ActivatePanel > 2 ||
        (header->Flags & ~(SALLY_ACTIVATION_FLAG_SET_TITLE |
                           SALLY_ACTIVATION_FLAG_SET_ICON)) != 0 ||
        ((header->Flags & SALLY_ACTIVATION_FLAG_SET_ICON) != 0 &&
         header->MainWindowIconIndex > 3) ||
        ((header->Flags & SALLY_ACTIVATION_FLAG_SET_ICON) == 0 &&
         header->MainWindowIconIndex != 0))
    {
        return false;
    }

    try
    {
        CommandLineRequest parsed;
        parsed.requestUID = header->RequestUID;
        parsed.activatePanel = header->ActivatePanel;
        parsed.setTitlePrefix =
            (header->Flags & SALLY_ACTIVATION_FLAG_SET_TITLE) != 0;
        parsed.setMainWindowIconIndex =
            (header->Flags & SALLY_ACTIVATION_FLAG_SET_ICON) != 0;
        parsed.mainWindowIconIndex = header->MainWindowIconIndex;

        std::size_t cursor = headerSize;
        if (!ReadField(bytes, payloadBytes, header->LeftPath, cursor,
                       parsed.leftPath) ||
            !ReadField(bytes, payloadBytes, header->RightPath, cursor,
                       parsed.rightPath) ||
            !ReadField(bytes, payloadBytes, header->ActivePath, cursor,
                       parsed.activePath) ||
            !ReadField(bytes, payloadBytes, header->TitlePrefix, cursor,
                       parsed.titlePrefix) ||
            parsed.setTitlePrefix != !parsed.titlePrefix.empty())
        {
            return false;
        }
        if (hasActions)
        {
            const auto count = reinterpret_cast<const CActivationActionsHeader*>(header)->ActionCount;
            if (count == 0 || count > (payloadBytes - cursor) / sizeof(DWORD) ||
                count * sizeof(DWORD) != payloadBytes - cursor)
                return false;
            parsed.actions.reserve(count);
            for (DWORD index = 0; index < count; ++index)
            {
                DWORD code;
                std::memcpy(&code, bytes + cursor, sizeof(code));
                cursor += sizeof(code);
                if (code != 1 && code != 2)
                    return false;
                parsed.actions.emplace_back(code == 1 ? L"view" : L"edit");
            }
        }
        if (cursor != payloadBytes)
            return false;
        request = std::move(parsed);
        return true;
    }
    catch (const std::bad_alloc&)
    {
        return false;
    }
    catch (const std::length_error&)
    {
        return false;
    }
}

std::string BuildActivationPayloadName(const std::string& namespacedBase,
                                       DWORD senderPID, DWORD requestUID,
                                       DWORD generation)
{
    char suffix[40] = {};
    std::snprintf(suffix, sizeof(suffix), "_%08lX_%08lX_%08lX",
                  static_cast<unsigned long>(senderPID),
                  static_cast<unsigned long>(requestUID),
                  static_cast<unsigned long>(generation));
    return namespacedBase + suffix;
}
