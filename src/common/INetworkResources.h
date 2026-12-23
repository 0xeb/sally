// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <vector>
#include "SalWinTypes.h"
#ifdef _WIN32
#include <winnetwk.h>
#else
typedef struct _NETRESOURCEW
{
    DWORD dwScope;
    DWORD dwType;
    DWORD dwDisplayType;
    DWORD dwUsage;
    wchar_t* lpLocalName;
    wchar_t* lpRemoteName;
    wchar_t* lpComment;
    wchar_t* lpProvider;
} NETRESOURCEW;
#define RESOURCETYPE_DISK 0x00000001
#define CONNECT_UPDATE_PROFILE 0x00000001
#define CONNECT_INTERACTIVE 0x00000008
#define DISC_UPDATE_PROFILE 0x00000001
#endif

enum class NetworkConnectionScope
{
    Connected,
    Remembered,
};

struct NetworkConnectionEntry
{
    const wchar_t* localName;
    const wchar_t* remoteName;
    const wchar_t* provider;
};

typedef bool (*NetworkConnectionVisitor)(void* context, const NetworkConnectionEntry& entry);

struct NetworkShareEntry
{
    std::wstring name;
    std::wstring path;
    std::wstring remark;
    DWORD type;
};

class INetworkResources
{
public:
    virtual ~INetworkResources() = default;

    virtual DWORD EnumDiskConnections(NetworkConnectionScope scope, bool connectableOnly,
                                      NetworkConnectionVisitor visit, void* context,
                                      void* scratch = nullptr, DWORD scratchSize = 0) = 0;

    virtual DWORD GetConnection(const wchar_t* localName, std::wstring& remoteName) = 0;

    virtual DWORD GetConnectionUser(const wchar_t* localName, std::wstring& userName) = 0;

    virtual DWORD GetProviderNetworkType(const wchar_t* provider, WORD& networkType) = 0;

    virtual DWORD AddConnection(HWND owner, NETRESOURCEW& resource, const wchar_t* password,
                                const wchar_t* userName, DWORD flags) = 0;

    virtual bool GetLastProviderError(DWORD& providerCode, std::wstring& text, std::wstring& provider) = 0;

    virtual bool ShowConnectDialog(HWND owner, const wchar_t* uncRoot, bool readOnlyPath) = 0;

    virtual DWORD ShowDisconnectDialog(HWND owner, const wchar_t* localName, const wchar_t* remoteName,
                                       DWORD flags) = 0;

    virtual DWORD EnumShares(std::vector<NetworkShareEntry>& shares) = 0;

    virtual DWORD DeleteShare(const wchar_t* name) = 0;
};

extern INetworkResources* gNetworkResources;

INetworkResources* GetWin32NetworkResources();
