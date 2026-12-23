// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "../QtIconOverlays.h"

#include "common/IRegistry.h"
#include "common/configuration/DisabledOverlays.h"
#include "registry_names.h"
#include "shiconov_limits.h"

#include <windows.h>
#include <shlobj.h>
#include <shlwapi.h>

#include <algorithm>
#include <array>

namespace sally::qt
{
bool QtReadIconPixels(HICON icon, int size, SalIconPixels& pixels); // QtShellIconsWindows.cpp

namespace
{
constexpr std::array<int, 3> Sizes = {16, 32, 48};

struct Handler
{
    CLSID classId = {};
    int priority = 100; // 0 the highest; 100: it does not say
    std::array<SalIconPixels, 3> images;
};

struct State
{
    std::vector<QtIconOverlayHandler> registered;
    std::vector<Handler> loaded; // in the order they are asked; not changed after the start
};
State& Overlays()
{
    static State state;
    return state;
}

// The old Google Drive program's handlers crash when two threads ask them (native asks them in its folder only); that
// program is gone, its successor's have other names
bool IsOldGoogleDrive(const std::wstring& name)
{
    const size_t first = name.find_first_not_of(L' ');
    const std::wstring trimmed = first == std::wstring::npos ? std::wstring() : name.substr(first);
    for (const wchar_t* known : {L"GDriveBlacklistedOverlay", L"GDriveSharedEditOverlay", L"GDriveSharedOverlay", L"GDriveSharedViewOverlay",
                                 L"GDriveSyncedOverlay", L"GDriveSyncingOverlay", L"GoogleDriveBlacklisted", L"GoogleDriveSynced",
                                 L"GoogleDriveSyncing"})
        if (_wcsicmp(trimmed.c_str(), known) == 0)
            return true;
    return false;
}

// GetOverlayInfoDynamic: the icon's file whatever the length of its path
bool OverlayIcon(IShellIconOverlayIdentifier& identifier, std::wstring& file, int& index)
{
    for (size_t capacity = 512; capacity <= 65536; capacity *= 2)
    {
        std::vector<wchar_t> buffer(capacity);
        DWORD flags = 0;
        index = 0;
        const HRESULT result = identifier.GetOverlayInfo(buffer.data(), static_cast<int>(capacity), &index, &flags);
        const size_t length = wcsnlen(buffer.data(), capacity);
        if (result == S_OK && length < capacity)
        {
            file.assign(buffer.data(), length);
            if ((flags & ISIOI_ICONINDEX) == 0)
                index = 0;
            return (flags & ISIOI_ICONFILE) != 0;
        }
        if (result != S_OK && result != HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER) && result != HRESULT_FROM_WIN32(ERROR_MORE_DATA))
            return false;
    }
    return false;
}

// InitShellIconOverlaysAuxAux: a handler is used when it starts and its icon has every size
void Load(const CLSID& classId)
{
    IShellIconOverlayIdentifier* identifier = nullptr;
    if (CoCreateInstance(classId, nullptr, CLSCTX_INPROC_SERVER, IID_IShellIconOverlayIdentifier,
                         reinterpret_cast<void**>(&identifier)) != S_OK ||
        identifier == nullptr)
        return;
    Handler handler;
    handler.classId = classId;
    std::wstring file;
    int index = 0;
    bool whole = OverlayIcon(*identifier, file, index);
    if (whole && identifier->GetPriority(&handler.priority) != S_OK)
        handler.priority = 100;
    identifier->Release();
    for (size_t i = 0; whole && i < Sizes.size(); i++)
    {
        HICON icon = nullptr; // one size at a time: a file with a single icon has it scaled (shiconov_icons.h)
        whole = SHDefExtractIconW(file.c_str(), index, 0, &icon, nullptr, static_cast<UINT>(Sizes[i])) == S_OK && icon != nullptr &&
                QtReadIconPixels(icon, Sizes[i], handler.images[i]);
        if (icon != nullptr)
            DestroyIcon(icon);
    }
    if (whole)
        Overlays().loaded.push_back(std::move(handler));
}
} // namespace

void QtInitIconOverlays(bool enabled, const std::wstring& disabled)
{
    State& state = Overlays();
    if (!state.registered.empty())
        return;
    IRegistry& registry = *GetWin32Registry();
    HKEY key = nullptr;
    if (!registry.OpenKeyRead(HKEY_LOCAL_MACHINE, SAL_REG_KEY_SHELL_ICON_OVERLAY_IDENTIFIERS_W, key).success)
        return;
    std::vector<std::wstring> names;
    registry.EnumSubKeys(key, names);
    // by their names, as Explorer orders them
    std::stable_sort(names.begin(), names.end(), [](const std::wstring& a, const std::wstring& b) { return _wcsicmp(a.c_str(), b.c_str()) < 0; });
    for (const std::wstring& name : names)
    {
        HKEY handler = nullptr;
        if (!registry.OpenKeyRead(key, name.c_str(), handler).success)
            continue;
        std::wstring classText;
        const bool read = registry.GetString(handler, nullptr, classText).success;
        registry.CloseKey(handler);
        CLSID classId = {};
        if (!read || CLSIDFromString(classText.c_str(), &classId) != NOERROR)
            continue;
        QtIconOverlayHandler listed{name, {}};
        HKEY classKey = nullptr;
        if (registry.OpenKeyRead(HKEY_CLASSES_ROOT, (std::wstring(SAL_REG_KEY_CLASSES_ROOT_CLSID_W) + L"\\" + classText).c_str(), classKey).success)
        {
            registry.GetString(classKey, nullptr, listed.description);
            registry.CloseKey(classKey);
        }
        state.registered.push_back(std::move(listed));
        if (enabled && !configuration::IsOverlayDisabled(disabled, name) && !IsOldGoogleDrive(name) &&
            !ShellIconOverlayCapReached(static_cast<int>(state.loaded.size())))
            Load(classId);
    }
    registry.CloseKey(key);
}

const std::vector<QtIconOverlayHandler>& QtIconOverlayHandlers() { return Overlays().registered; }
bool QtHasIconOverlays() { return !Overlays().loaded.empty(); }

const SalIconPixels* QtIconOverlayImage(int handler, int size)
{
    const auto& loaded = Overlays().loaded;
    if (handler < 0 || handler >= static_cast<int>(loaded.size()))
        return nullptr;
    for (size_t i = 0; i < Sizes.size(); i++)
        if (Sizes[i] == size)
            return &loaded[static_cast<size_t>(handler)].images[i];
    return nullptr;
}

struct QtIconOverlayReader::Impl
{
    bool apartment = false;
    std::vector<IShellIconOverlayIdentifier*> identifiers; // beside the loaded handlers; null: it did not start here
};

QtIconOverlayReader::QtIconOverlayReader() : impl_(std::make_unique<Impl>())
{
    if (!QtHasIconOverlays())
        return;
    impl_->apartment = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE));
    for (const Handler& handler : Overlays().loaded)
    {
        IShellIconOverlayIdentifier* identifier = nullptr;
        if (CoCreateInstance(handler.classId, nullptr, CLSCTX_INPROC_SERVER, IID_IShellIconOverlayIdentifier,
                             reinterpret_cast<void**>(&identifier)) != S_OK)
            identifier = nullptr;
        impl_->identifiers.push_back(identifier);
    }
}

QtIconOverlayReader::~QtIconOverlayReader()
{
    for (IShellIconOverlayIdentifier* identifier : impl_->identifiers)
        if (identifier != nullptr)
            identifier->Release();
    if (impl_->apartment)
        CoUninitialize();
}

int QtIconOverlayReader::Overlay(const std::wstring& path, unsigned long attributes, bool ownMark)
{
    const auto& loaded = Overlays().loaded;
    for (size_t i = 0; i < impl_->identifiers.size() && i < loaded.size(); i++)
        if (impl_->identifiers[i] != nullptr && loaded[i].priority <= (ownMark ? 9 : 100) &&
            impl_->identifiers[i]->IsMemberOf(path.c_str(), attributes) == S_OK)
            return static_cast<int>(i);
    return -1;
}
} // namespace sally::qt
