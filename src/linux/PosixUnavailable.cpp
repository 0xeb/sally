// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef _WIN32

#include "PosixSystemServices.h"

namespace
{
class UnavailableClipboard : public IClipboard
{
public:
    ClipboardResult SetText(const wchar_t*) override { return No(); }
    ClipboardResult GetText(std::wstring& text) override
    {
        text.clear();
        return No();
    }
    bool HasText() override { return false; }
    bool HasFileDrop() override { return false; }
    ClipboardResult GetFilePaths(std::vector<std::wstring>& paths) override
    {
        paths.clear();
        return No();
    }
    ClipboardResult Clear() override { return No(); }
    bool HasFormat(uint32_t) override { return false; }
    ClipboardResult SetRawData(uint32_t, const void*, size_t) override { return No(); }
    ClipboardResult SetRawDataBatch(const ClipboardRawData*, size_t) override { return No(); }
    ClipboardResult GetRawData(uint32_t, std::vector<uint8_t>& data) override
    {
        data.clear();
        return No();
    }
    uint32_t RegisterFormat(const wchar_t*) override { return 0; }
    ClipboardResult SetDataObject(IDataObject*) override { return No(); }
    ClipboardResult GetDataObject(IDataObject** dataObject) override
    {
        if (dataObject != nullptr)
            *dataObject = nullptr;
        return No();
    }

private:
    static ClipboardResult No() { return ClipboardResult::Error(ERROR_NOT_SUPPORTED); }
};

class UnavailableHttpClient : public IHttpClient
{
public:
    DWORD CheckConnectivity() override { return ERROR_NOT_SUPPORTED; }
    HHTTPSESSION OpenSession(const wchar_t*, DWORD& error) override
    {
        error = ERROR_NOT_SUPPORTED;
        return nullptr;
    }
    HHTTPREQUEST OpenUrl(HHTTPSESSION, const wchar_t*, const wchar_t*, DWORD& error) override
    {
        error = ERROR_NOT_SUPPORTED;
        return nullptr;
    }
    bool QueryStatusCode(HHTTPREQUEST, DWORD& statusCode) override
    {
        statusCode = 0;
        return false;
    }
    bool Read(HHTTPREQUEST, void*, DWORD, DWORD& read, DWORD& error) override
    {
        read = 0;
        error = ERROR_NOT_SUPPORTED;
        return false;
    }
    void Close(void*) override {}
    std::wstring DescribeError(DWORD error) override
    {
        if (error == ERROR_NOT_SUPPORTED)
            return L"HTTP is not available in this build.";
        return L"Error " + std::to_wstring(error);
    }
};

class UnavailableNetworkResources : public INetworkResources
{
public:
    DWORD EnumDiskConnections(NetworkConnectionScope, bool, NetworkConnectionVisitor, void*, void*, DWORD) override
    {
        return ERROR_NO_NETWORK;
    }
    DWORD GetConnection(const wchar_t*, std::wstring& remoteName) override
    {
        remoteName.clear();
        return ERROR_NO_NETWORK;
    }
    DWORD GetConnectionUser(const wchar_t*, std::wstring& userName) override
    {
        userName.clear();
        return ERROR_NO_NETWORK;
    }
    DWORD GetProviderNetworkType(const wchar_t*, WORD& networkType) override
    {
        networkType = 0;
        return ERROR_NO_NETWORK;
    }
    DWORD AddConnection(HWND, NETRESOURCEW&, const wchar_t*, const wchar_t*, DWORD) override { return ERROR_NO_NETWORK; }
    bool GetLastProviderError(DWORD& providerCode, std::wstring& text, std::wstring& provider) override
    {
        providerCode = 0;
        text.clear();
        provider.clear();
        return false;
    }
    bool ShowConnectDialog(HWND, const wchar_t*, bool) override { return false; }
    DWORD ShowDisconnectDialog(HWND, const wchar_t*, const wchar_t*, DWORD) override { return ERROR_NOT_SUPPORTED; }
    DWORD EnumShares(std::vector<NetworkShareEntry>& shares) override
    {
        shares.clear();
        return ERROR_NOT_SUPPORTED;
    }
    DWORD DeleteShare(const wchar_t*) override { return ERROR_NOT_SUPPORTED; }
};

UnavailableClipboard g_clipboard;
UnavailableHttpClient g_httpClient;
UnavailableNetworkResources g_networkResources;
}

IClipboard* GetPosixClipboard() { return &g_clipboard; }
IHttpClient* GetPosixHttpClient() { return &g_httpClient; }
INetworkResources* GetPosixNetworkResources() { return &g_networkResources; }

#endif
