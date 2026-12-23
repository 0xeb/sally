// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <vector>
#include <cstdint>

struct IDataObject;

struct ClipboardResult
{
    bool success;
    uint32_t errorCode;

    static ClipboardResult Ok() { return {true, 0}; }
    static ClipboardResult Error(uint32_t code) { return {false, code}; }
};

struct ClipboardRawData
{
    uint32_t format;
    const void* data;
    size_t size;
};

class IClipboard
{
public:
    virtual ~IClipboard() = default;

    virtual ClipboardResult SetText(const wchar_t* text) = 0;
    virtual ClipboardResult GetText(std::wstring& text) = 0;
    virtual bool HasText() = 0;

    virtual bool HasFileDrop() = 0;

    virtual ClipboardResult GetFilePaths(std::vector<std::wstring>& paths) = 0;

    virtual ClipboardResult Clear() = 0;

    virtual bool HasFormat(uint32_t format) = 0;

    virtual ClipboardResult SetRawData(uint32_t format, const void* data, size_t size) = 0;
    virtual ClipboardResult SetRawDataBatch(const ClipboardRawData* entries, size_t count) = 0;
    virtual ClipboardResult GetRawData(uint32_t format, std::vector<uint8_t>& data) = 0;

    virtual uint32_t RegisterFormat(const wchar_t* name) = 0;

    virtual ClipboardResult SetDataObject(IDataObject* dataObject) = 0;
    virtual ClipboardResult GetDataObject(IDataObject** dataObject) = 0;
    virtual ClipboardResult FlushDataObject() { return ClipboardResult::Ok(); }
};

extern IClipboard* gClipboard;

IClipboard* GetWin32Clipboard();
