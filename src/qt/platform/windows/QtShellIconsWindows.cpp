// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "../QtShellIcons.h"
#include "common/PaneAssociationIcon.h"
#include "common/ui/StockIconNames.h"

#include <QAbstractNativeEventFilter>
#include <QCoreApplication>
#include <QFile>

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <commoncontrols.h>

#include "QtWindowsDpi96.h"
#include <uxtheme.h>

#include <algorithm>
#include <vector>
#include <map>
#include <mutex>

namespace sally::qt
{
namespace
{
struct AssociationIcon
{
    bool present = false;
    bool openable = false;
    bool dynamic = false;
    std::wstring location;
};

// Registry text is owned UTF-16. A size change between query and read retries;
// empty values and malformed non-string values remain distinct from key existence.
bool AssociationString(HKEY root, const std::wstring& key, const wchar_t* value, std::wstring& text)
{
    HKEY handle = nullptr;
    text.clear();
    if (RegOpenKeyExW(root, key.c_str(), 0, KEY_READ, &handle) != ERROR_SUCCESS)
        return false;
    bool read = false;
    for (;;)
    {
        DWORD type = 0, bytes = 0;
        if (RegQueryValueExW(handle, value, nullptr, &type, nullptr, &bytes) != ERROR_SUCCESS ||
            (type != REG_SZ && type != REG_EXPAND_SZ) || bytes % sizeof(wchar_t) != 0)
            break;
        std::vector<wchar_t> data(bytes / sizeof(wchar_t) + 1, L'\0');
        DWORD actual = bytes;
        const LONG result = RegQueryValueExW(handle, value, nullptr, &type,
                                              reinterpret_cast<BYTE*>(data.data()), &actual);
        if (result == ERROR_MORE_DATA)
            continue;
        if (result != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ) ||
            actual % sizeof(wchar_t) != 0)
            break;
        text.assign(data.data(), actual / sizeof(wchar_t));
        while (!text.empty() && text.back() == L'\0')
            text.pop_back();
        read = true;
        break;
    }
    RegCloseKey(handle);
    return read;
}

bool AssociationKey(HKEY root, const std::wstring& key, bool requireSubkey = false)
{
    HKEY handle = nullptr;
    if (RegOpenKeyExW(root, key.c_str(), 0, KEY_READ, &handle) != ERROR_SUCCESS)
        return false;
    DWORD subkeys = 0;
    const bool exists = !requireSubkey ||
                        (RegQueryInfoKeyW(handle, nullptr, nullptr, nullptr, &subkeys, nullptr,
                                          nullptr, nullptr, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS && subkeys != 0);
    RegCloseKey(handle);
    return exists;
}

bool AssociationClass(const std::wstring& key, AssociationIcon& data)
{
    if (AssociationKey(HKEY_CLASSES_ROOT, key + L"\\Shell", true))
        data.openable = true;
    if (AssociationKey(HKEY_CLASSES_ROOT, key + L"\\ShellEx\\IconHandler"))
    {
        data.dynamic = true;
        data.location.clear();
        return true;
    }
    std::wstring location;
    if (!AssociationString(HKEY_CLASSES_ROOT, key + L"\\DefaultIcon", nullptr, location) || location.empty())
        return false;
    data.dynamic = PaneAssociationDynamicIcon(location);
    // Expansion and exact quote grammar are metadata; disk icons are acquired via
    // the actual file's IExtractIcon, as native's reader does, not from this location.
    data.location = PaneAssociationIconLocation(location);
    return true;
}

AssociationIcon ReadAssociation(const std::wstring& extension)
{
    AssociationIcon data;
    const std::wstring ext = L"." + extension;
    std::wstring type;
    bool hasIcon = false;
    if (AssociationString(HKEY_CLASSES_ROOT, ext, nullptr, type) && !type.empty())
    {
        data.present = true;
        hasIcon = AssociationClass(type, data);
    }
    if (!hasIcon)
    {
        hasIcon = AssociationClass(L"SystemFileAssociations\\" + ext, data);
        if (!hasIcon && AssociationString(HKEY_CLASSES_ROOT, ext, L"PerceivedType", type) && !type.empty())
            hasIcon = AssociationClass(L"SystemFileAssociations\\" + type, data);
        data.present = data.present || hasIcon;
    }
    const std::wstring user = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\FileExts\\" + ext;
    AssociationIcon choice;
    if (AssociationString(HKEY_CURRENT_USER, user + L"\\UserChoice", L"ProgId", type) &&
        !type.empty() && AssociationClass(type, choice))
    {
        data = std::move(choice);
        data.present = true;
    }
    if (!data.present)
    {
        HKEY handle = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, (user + L"\\OpenWithProgids").c_str(), 0, KEY_READ, &handle) == ERROR_SUCCESS)
        {
            DWORD longest = 0;
            if (RegQueryInfoKeyW(handle, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                                  nullptr, &longest, nullptr, nullptr, nullptr) == ERROR_SUCCESS)
            {
                std::vector<wchar_t> name(static_cast<size_t>(longest) + 1);
                for (DWORD index = 0; !data.present; ++index)
                {
                    DWORD length = static_cast<DWORD>(name.size());
                    const LONG result = RegEnumValueW(handle, index, name.data(), &length, nullptr, nullptr, nullptr, nullptr);
                    if (result == ERROR_MORE_DATA)
                    {
                        name.resize(name.size() * 2);
                        --index;
                        continue;
                    }
                    if (result != ERROR_SUCCESS)
                        break;
                    choice = {};
                    if (length != 0 && AssociationClass(std::wstring(name.data(), length), choice))
                    {
                        data = std::move(choice);
                        data.present = true;
                    }
                }
            }
            RegCloseKey(handle);
        }
    }
    HKEY handle = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, user.c_str(), 0, KEY_READ, &handle) == ERROR_SUCCESS)
    {
        if (RegQueryValueExW(handle, L"Application", nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS)
            data.present = data.openable = true;
        RegCloseKey(handle);
    }
    return data;
}

// Native's GetFileIcon(path, ..., FALSE, FALSE): query the actual file's extractor
// without SHGetFileInfo's synthetic default. Keep IExtractIconA-only legacy handlers
// at this shell boundary. Its MAX_PATH output is the frozen shell extension contract.
HICON AssociationFileIcon(const std::wstring& path, int size)
{
    PIDLIST_ABSOLUTE full = ILCreateFromPathW(path.c_str());
    if (full == nullptr)
        return nullptr;
    IShellFolder* parent = nullptr;
    PCUITEMID_CHILD child = nullptr;
    HICON largeIcon = nullptr, smallIcon = nullptr;
    if (SUCCEEDED(SHBindToParent(full, __uuidof(IShellFolder), reinterpret_cast<void**>(&parent), &child)))
    {
        IExtractIconW* wide = nullptr;
        IExtractIconA* narrow = nullptr;
        std::vector<wchar_t> location(MAX_PATH, L'\0');
        std::vector<char> legacy(MAX_PATH, '\0');
        int index = 0;
        UINT flags = 0;
        HRESULT result = parent->GetUIObjectOf(nullptr, 1, &child, __uuidof(IExtractIconW), nullptr,
                                                reinterpret_cast<void**>(&wide));
        if (SUCCEEDED(result))
            result = wide->GetIconLocation(GIL_FORSHELL, location.data(), static_cast<UINT>(location.size()), &index, &flags);
        if (FAILED(result))
        {
            if (wide != nullptr)
                wide->Release();
            wide = nullptr;
            result = parent->GetUIObjectOf(nullptr, 1, &child, __uuidof(IExtractIconA), nullptr,
                                            reinterpret_cast<void**>(&narrow));
            if (SUCCEEDED(result))
                result = narrow->GetIconLocation(GIL_FORSHELL, legacy.data(), static_cast<UINT>(legacy.size()), &index, &flags);
        }
        if (SUCCEEDED(result))
        {
            const bool systemIndex = wide != nullptr ? location[0] == L'*' && location[1] == 0
                                                     : legacy[0] == '*' && legacy[1] == 0;
            if ((flags & GIL_NOTFILENAME) && systemIndex)
            {
                IImageList* list = nullptr;
                if (SUCCEEDED(SHGetImageList(size <= 16 ? 1 : size == 48 ? 2 : 0,
                                             __uuidof(IImageList), reinterpret_cast<void**>(&list))))
                {
                    list->GetIcon(index, ILD_NORMAL, size <= 16 ? &smallIcon : &largeIcon);
                    list->Release();
                }
                if (smallIcon == nullptr && largeIcon == nullptr)
                {
                    SHFILEINFOW info = {};
                    HIMAGELIST images = reinterpret_cast<HIMAGELIST>(SHGetFileInfoW(path.c_str(), 0, &info, sizeof(info),
                                                      SHGFI_SYSICONINDEX | (size <= 16 ? SHGFI_SMALLICON : 0)));
                    HICON handle = images != nullptr ? ImageList_GetIcon(images, info.iIcon, ILD_NORMAL) : nullptr;
                    if (handle == nullptr && SHGetFileInfoW(path.c_str(), 0, &info, sizeof(info),
                                                      SHGFI_ICON | (size <= 16 ? SHGFI_SMALLICON : SHGFI_LARGEICON)) != 0)
                        handle = info.hIcon;
                    (size <= 16 ? smallIcon : largeIcon) = handle;
                }
            }
            if (smallIcon == nullptr && largeIcon == nullptr)
            {
                const UINT dimensions = MAKELONG(size == 48 ? 48 : 32, 16);
                if (wide != nullptr)
                    wide->Extract(location.data(), index, &largeIcon, &smallIcon, dimensions);
                else
                    narrow->Extract(legacy.data(), index, &largeIcon, &smallIcon, dimensions);
                if (smallIcon == nullptr && largeIcon == nullptr && !(flags & GIL_NOTFILENAME))
                {
                    if (wide != nullptr)
                        SHDefExtractIconW(location.data(), index, 0, &largeIcon, &smallIcon, dimensions);
                    else
                        SHDefExtractIconA(legacy.data(), index, 0, &largeIcon, &smallIcon, dimensions);
                }
            }
        }
        if (wide != nullptr)
            wide->Release();
        if (narrow != nullptr)
            narrow->Release();
        parent->Release();
    }
    ILFree(full);
    HICON result = size <= 16 ? smallIcon : largeIcon;
    HICON other = size <= 16 ? largeIcon : smallIcon;
    if (result == nullptr || result == other)
        result = other != nullptr ? static_cast<HICON>(CopyImage(other, IMAGE_ICON, size, size, LR_COPYFROMRESOURCE)) : nullptr;
    if (other != nullptr)
        DestroyIcon(other);
    return result;
}

// GetIconInfo's colour (with its alpha) and mask as top-down pixels
bool ReadIcon(HICON shellIcon, int size, SalIconPixels& icon)
{
    // CIconList::ReplaceIcon: the icon copied to the list's size first (CopyImage, LR_COPYRETURNORG) - a
    // shell that gives 32 x 32 when 48 is asked (Wine's IExtractIcon::Extract) has it stretched
    HICON copy = static_cast<HICON>(CopyImage(shellIcon, IMAGE_ICON, size, size, LR_COPYRETURNORG));
    HICON handle = copy != nullptr ? copy : shellIcon;
    struct Owned
    {
        HICON copy, original;
        ~Owned()
        {
            if (copy != nullptr && copy != original)
                DestroyIcon(copy);
        }
    } owned{copy, shellIcon};
    ICONINFO info = {};
    if (!GetIconInfo(handle, &info))
        return false;
    HDC dc = GetDC(nullptr);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = size;
    bi.bmiHeader.biHeight = -size;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    std::vector<std::uint32_t> color(static_cast<size_t>(size) * size);
    std::vector<std::uint32_t> mask(static_cast<size_t>(size) * size);
    const bool read = info.hbmColor != nullptr &&
                      GetDIBits(dc, info.hbmColor, 0, size, color.data(), &bi, DIB_RGB_COLORS) == size &&
                      GetDIBits(dc, info.hbmMask, 0, size, mask.data(), &bi, DIB_RGB_COLORS) == size;
    ReleaseDC(nullptr, dc);
    if (info.hbmColor != nullptr)
        DeleteObject(info.hbmColor);
    DeleteObject(info.hbmMask);
    if (!read)
        return false;
    icon.size = size;
    icon.argb = color;
    icon.mask.resize(mask.size());
    for (size_t i = 0; i < mask.size(); i++)
        icon.mask[i] = (mask[i] & 0xFFFFFF) != 0 ? 1 : 0;
    return true;
}
}

bool QtReadPluginIcon(std::uintptr_t handle, int size, SalIconPixels& icon)
{
    return ReadIcon(reinterpret_cast<HICON>(handle), size, icon);
}

bool QtShellFolderIcon(SalIconPixels& icon, int size)
{
    // sally_entry_lifecycle.cpp: GetFileIcon of the system directory, ICONSIZE_16 (ICONSIZE_32: the
    // shell's large icon; ICONSIZE_48: GetFileIcon's own way, AssociationFileIcon)
    const UINT needed = GetSystemDirectoryW(nullptr, 0); // with the terminator
    if (needed == 0)
        return false;
    std::vector<wchar_t> system(needed);
    const UINT length = GetSystemDirectoryW(system.data(), needed);
    if (length == 0 || length >= needed)
        return false;
    if (size == 48)
    {
        HICON large = AssociationFileIcon(std::wstring(system.data(), length), 48);
        if (large == nullptr)
            return false;
        const bool read = ReadIcon(large, 48, icon);
        DestroyIcon(large);
        return read;
    }
    SHFILEINFOW info = {};
    if (SHGetFileInfoW(system.data(), 0, &info, sizeof(info), SHGFI_ICON | (size == 16 ? SHGFI_SMALLICON : SHGFI_LARGEICON)) == 0 ||
        info.hIcon == nullptr)
        return false;
    const bool read = ReadIcon(info.hIcon, size, icon);
    DestroyIcon(info.hIcon);
    return read;
}

int QtFileIconCount(const std::wstring& path)
{
    const UINT count = path.empty() ? 0 : ExtractIconExW(path.c_str(), -1, nullptr, nullptr, 0);
    return count == UINT_MAX ? 0 : static_cast<int>(count);
}

bool QtFileOwnIcon(const std::wstring& path, int index, int size, SalIconPixels& icon)
{
    if (path.empty())
        return false;
    HICON handle = nullptr;
    const UINT got = size > 16 ? ExtractIconExW(path.c_str(), index, &handle, nullptr, 1) : ExtractIconExW(path.c_str(), index, nullptr, &handle, 1);
    if (got == 0 || got == UINT_MAX || handle == nullptr)
        return false;
    const bool read = ReadIcon(handle, size, icon);
    DestroyIcon(handle);
    return read;
}

bool QtReadIconPixels(HICON icon, int size, SalIconPixels& pixels) { return ReadIcon(icon, size, pixels); }

bool QtShellFileIcon(const std::wstring& path, SalIconPixels& icon)
{
    SHFILEINFOW info = {};
    if (SHGetFileInfoW(path.c_str(), 0, &info, sizeof(info), SHGFI_ICON | SHGFI_SMALLICON) == 0 || info.hIcon == nullptr)
        return false;
    const bool read = ReadIcon(info.hIcon, 16, icon);
    DestroyIcon(info.hIcon);
    return read;
}

namespace
{
// the icons' state, shared by the GUI thread and the panels' icon readers
std::mutex& IconsLock()
{
    static std::mutex lock;
    return lock;
}

std::map<std::wstring, AssociationIcon>& AssociationTable() // under IconsLock: per lower-case extension
{
    static std::map<std::wstring, AssociationIcon> table;
    return table;
}

std::map<std::pair<std::wstring, int>, SalIconPixels>& TypeIcons() // under IconsLock: per extension and size
{
    static std::map<std::pair<std::wstring, int>, SalIconPixels> icons;
    return icons;
}

std::wstring LowerExtension(const std::wstring& name)
{
    const size_t dot = name.rfind(L'.');
    std::wstring extension = dot == std::wstring::npos ? L"" : name.substr(dot + 1);
    for (wchar_t& c : extension)
        c = static_cast<wchar_t>(std::towlower(c));
    return extension;
}

// Associations: read once per extension for this process (ReadAssociations)
AssociationIcon AssociationOf(const std::wstring& extension)
{
    std::lock_guard<std::mutex> guard(IconsLock());
    auto found = AssociationTable().find(extension);
    if (found == AssociationTable().end())
        found = AssociationTable().emplace(extension, ReadAssociation(extension)).first;
    return found->second;
}

// the association cache's fixed slots (bundled stock icons), loaded once per size
bool LoadStockIcon(StockIcon stock, int size, SalIconPixels& icon)
{
    static std::map<std::pair<StockIcon, int>, SalIconPixels> loaded; // under IconsLock
    {
        std::lock_guard<std::mutex> guard(IconsLock());
        const auto found = loaded.find(std::make_pair(stock, size));
        if (found != loaded.end())
        {
            icon = found->second;
            return icon.IsValid();
        }
    }
    SalIconPixels pixels;
    QFile file(QStringLiteral(":/sally/stock/") + QLatin1String(StockIconFileName(stock)));
    if (file.open(QIODevice::ReadOnly))
    {
        const QByteArray bytes = file.readAll();
        if (!QtLoadIcon(reinterpret_cast<const unsigned char*>(bytes.constData()), static_cast<size_t>(bytes.size()), size,
                        pixels))
            pixels = SalIconPixels();
    }
    std::lock_guard<std::mutex> guard(IconsLock());
    loaded[std::make_pair(stock, size)] = pixels;
    icon = pixels;
    return icon.IsValid();
}

// the reader thread's COM apartment (the icon reader's OleInitialize)
struct ComApartment
{
    ComApartment() : initialized(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) {}
    ~ComApartment()
    {
        if (initialized)
            CoUninitialize();
    }
    bool initialized;
};
}

QtPaneIconSource QtPaneIconSourceOf(const std::wstring& name, bool directory, std::wstring& typeKey)
{
    if (directory)
        return QtPaneIconSource::Own; // each directory's own (files_window_directory_read.cpp)
    const std::wstring extension = LowerExtension(name);
    const AssociationIcon association = AssociationOf(extension);
    if (!association.present && !PaneAssociationFileIconException(extension))
        return QtPaneIconSource::None;
    // a file's own icon read from it (an exception, a dynamic %1 icon); otherwise the
    // extension's, read once from its first file and shared (IsAssociated)
    if (PaneAssociationPerFileIcon(extension, association.dynamic))
        return QtPaneIconSource::Own;
    typeKey = extension;
    return QtPaneIconSource::Type;
}

bool QtPaneTypeIcon(const std::wstring& typeKey, int size, SalIconPixels& icon)
{
    std::lock_guard<std::mutex> guard(IconsLock());
    const auto found = TypeIcons().find(std::make_pair(typeKey, size));
    if (found == TypeIcons().end() || !found->second.IsValid())
        return false;
    icon = found->second;
    return true;
}

bool QtPaneIconFallback(const std::wstring& name, int size, SalIconPixels& icon)
{
    // DrawIcon: an associated (or per-file) extension waiting for its icon, else no association
    const std::wstring extension = LowerExtension(name);
    const AssociationIcon association = AssociationOf(extension);
    const bool exception = PaneAssociationFileIconException(extension);
    const int slot = exception || association.present
                         ? PaneAssociationFallbackIcon(extension, true, exception || association.openable)
                         : PaneAssociationFallbackIcon(extension, false, false);
    return LoadStockIcon(PaneAssociationStockIcon(slot), size, icon);
}

bool QtReadPaneIcon(const std::wstring& directory, const std::wstring& name, bool /*directoryItem*/,
                    QtPaneIconSource source, const std::wstring& typeKey, int size, SalIconPixels& icon)
{
    static thread_local ComApartment apartment;
    std::wstring path = directory;
    if (!path.empty() && path.back() != L'\\' && path.back() != L'/')
        path += L'\\';
    path += name;
    // GetFileIcon without a default icon: none read leaves the fallback
    HICON handle = AssociationFileIcon(path, size);
    if (handle == nullptr)
        return false;
    SalIconPixels pixels;
    const bool read = ReadIcon(handle, size, pixels);
    DestroyIcon(handle);
    if (!read)
        return false;
    if (source == QtPaneIconSource::Type)
    {
        std::lock_guard<std::mutex> guard(IconsLock());
        TypeIcons()[std::make_pair(typeKey, size)] = pixels;
    }
    icon = std::move(pixels);
    return true;
}

int QtAssociationsSettleMs()
{
    return 0; // the registry read at once (ReadAssociations)
}

void QtDropPaneIcons()
{
    std::lock_guard<std::mutex> guard(IconsLock());
    AssociationTable().clear();
    TypeIcons().clear();
}

bool QtDrawIcon(const SalIconPixels& icon, std::vector<SalRgb>& cell)
{
    const int size = icon.size;
    if (!icon.IsValid() || cell.size() != icon.argb.size())
        return false;
    HDC screen = GetDC(nullptr);
    BITMAPV5HEADER h = {};
    h.bV5Size = sizeof(h);
    h.bV5Width = size;
    h.bV5Height = -size;
    h.bV5Planes = 1;
    h.bV5BitCount = 32;
    h.bV5Compression = BI_RGB;
    void* bits = nullptr;
    HBITMAP color = CreateDIBSection(screen, reinterpret_cast<BITMAPINFO*>(&h), DIB_RGB_COLORS, &bits, nullptr, 0);
    const int stride = (size + 15) / 16 * 2;
    std::vector<unsigned char> maskBits(static_cast<size_t>(stride) * size, 0);
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++)
            if (icon.mask[static_cast<size_t>(y) * size + x] != 0)
                maskBits[static_cast<size_t>(y) * stride + x / 8] |= static_cast<unsigned char>(0x80 >> (x % 8));
    HBITMAP mask = CreateBitmap(size, size, 1, 1, maskBits.data());
    bool done = false;
    if (color != nullptr && mask != nullptr)
    {
        std::copy(icon.argb.begin(), icon.argb.end(), static_cast<std::uint32_t*>(bits));
        ICONINFO info = {};
        info.fIcon = TRUE;
        info.hbmColor = color;
        info.hbmMask = mask;
        HICON handle = CreateIconIndirect(&info);
        if (handle != nullptr)
        {
            BITMAPINFO bi = {};
            bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
            bi.bmiHeader.biWidth = size;
            bi.bmiHeader.biHeight = -size;
            bi.bmiHeader.biPlanes = 1;
            bi.bmiHeader.biBitCount = 32;
            bi.bmiHeader.biCompression = BI_RGB;
            HBITMAP target = CreateCompatibleBitmap(screen, size, size); // CToolBar's cache
            HDC dc = CreateCompatibleDC(screen);
            std::vector<std::uint32_t> px(cell.size());
            for (size_t i = 0; i < cell.size(); i++)
                px[i] = static_cast<std::uint32_t>(cell[i].R) << 16 | cell[i].G << 8 | cell[i].B;
            SetDIBits(screen, target, 0, size, px.data(), &bi, DIB_RGB_COLORS);
            HGDIOBJ old = SelectObject(dc, target);
            done = DrawIconEx(dc, 0, 0, handle, size, size, 0, nullptr, DI_NORMAL) != FALSE;
            SelectObject(dc, old);
            if (done && GetDIBits(screen, target, 0, size, px.data(), &bi, DIB_RGB_COLORS) == size)
                for (size_t i = 0; i < cell.size(); i++)
                    cell[i] = {static_cast<unsigned char>(px[i] >> 16), static_cast<unsigned char>(px[i] >> 8),
                               static_cast<unsigned char>(px[i])};
            DeleteDC(dc);
            DeleteObject(target);
            DestroyIcon(handle);
        }
    }
    if (mask != nullptr)
        DeleteObject(mask);
    if (color != nullptr)
        DeleteObject(color);
    ReleaseDC(nullptr, screen);
    return done;
}

bool QtLoadIcon(const unsigned char* ico, size_t length, int size, SalIconPixels& icon)
{
    // the 'size' frame, else the file's one frame, made at 'size' as LoadImage makes it
    size_t offset = 0, bytes = 0;
    if (!FindIcoFrame(ico, length, size, offset, bytes))
    {
        if (length < 22 || (ico[4] | ico[5] << 8) != 1)
            return false;
        bytes = static_cast<size_t>(ico[14] | ico[15] << 8 | ico[16] << 16 | static_cast<size_t>(ico[17]) << 24);
        offset = static_cast<size_t>(ico[18] | ico[19] << 8 | ico[20] << 16 | static_cast<size_t>(ico[21]) << 24);
        if (offset + bytes > length)
            return false;
    }
    HICON handle = CreateIconFromResourceEx(const_cast<PBYTE>(ico + offset), static_cast<DWORD>(bytes), TRUE, 0x00030000,
                                            size, size, LR_DEFAULTCOLOR);
    if (handle == nullptr)
        return false;
    const bool read = ReadIcon(handle, size, icon);
    DestroyIcon(handle);
    return read;
}

bool QtImageListDraw(const std::vector<QtIcoData>& icons, int size, SalRgb background, std::vector<SalRgb>& out)
{
    // LoadImage of each ICON resource: the frame's bits (ICONRESVER 0x00030000)
    std::vector<HICON> handles;
    for (const QtIcoData& ico : icons)
    {
        size_t offset = 0, bytes = 0;
        HICON icon = FindIcoFrame(ico.data, ico.length, size, offset, bytes)
                         ? CreateIconFromResourceEx(const_cast<PBYTE>(ico.data + offset), static_cast<DWORD>(bytes), TRUE,
                                                    0x00030000, size, size, LR_DEFAULTCOLOR)
                         : nullptr;
        if (icon == nullptr)
        {
            for (HICON h : handles)
                DestroyIcon(h);
            return false;
        }
        handles.push_back(icon);
    }
    if (handles.empty())
        return false;
    const COLORREF bk = RGB(background.R, background.G, background.B);
    out.assign(static_cast<size_t>(size) * size, background);
    HIMAGELIST list = ImageList_Create(size, size, ILC_MASK | ILC_COLORDDB, 1, 1);
    HICON handle = handles.back();
    if (list != nullptr)
    {
        ImageList_SetBkColor(list, bk);
        for (size_t n = 0; n < handles.size(); n++)
            ImageList_ReplaceIcon(list, n == 0 ? -1 : 0, handles[n]); // add, then replace image 0
        // CToolBar draws into its cache, a bitmap compatible with the screen (CBitmap)
        HDC screen = GetDC(nullptr);
        HDC dc = CreateCompatibleDC(screen);
        HBITMAP target = CreateCompatibleBitmap(screen, size, size);
        if (dc != nullptr && target != nullptr)
        {
            HGDIOBJ old = SelectObject(dc, target);
            ImageList_Draw(list, 0, dc, 0, 0, ILD_NORMAL);
            SelectObject(dc, old);
            BITMAPINFO bi = {};
            bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
            bi.bmiHeader.biWidth = size;
            bi.bmiHeader.biHeight = -size;
            bi.bmiHeader.biPlanes = 1;
            bi.bmiHeader.biBitCount = 32;
            bi.bmiHeader.biCompression = BI_RGB;
            std::vector<std::uint32_t> p(static_cast<size_t>(size) * size);
            if (GetDIBits(screen, target, 0, size, p.data(), &bi, DIB_RGB_COLORS) == size)
                for (size_t i = 0; i < out.size(); i++)
                    out[i] = {static_cast<unsigned char>(p[i] >> 16), static_cast<unsigned char>(p[i] >> 8),
                              static_cast<unsigned char>(p[i])};
        }
        ReleaseDC(nullptr, screen);
        if (target != nullptr)
            DeleteObject(target);
        if (dc != nullptr)
            DeleteDC(dc);
    }
    for (HICON h : handles)
        DestroyIcon(h);
    if (list != nullptr)
        ImageList_Destroy(list);
    return handle != nullptr;
}

bool QtDrawStockIconCell(const unsigned char* ico, size_t length, int size, SalRgb face, SalRgb transparent,
                         std::vector<SalRgb>& cell)
{
    size_t offset = 0, bytes = 0;
    if (!FindIcoFrame(ico, length, size, offset, bytes))
        return false;
    // LoadIconWithScaleDown of the bundled ICON resource: the frame's bits
    HICON icon = CreateIconFromResourceEx(const_cast<PBYTE>(ico + offset), static_cast<DWORD>(bytes), TRUE, 0x00030000,
                                          size, size, LR_DEFAULTCOLOR);
    if (icon == nullptr)
        return false;
    cell.assign(static_cast<size_t>(size) * size, face);
    HDC screen = GetDC(nullptr);
    HDC target = CreateCompatibleDC(screen);
    HBITMAP color = CreateCompatibleBitmap(screen, size, size); // the strip is screen-compatible
    HDC mono = CreateCompatibleDC(nullptr);
    HBITMAP monoBitmap = CreateBitmap(size, size, 1, 1, nullptr);
    bool done = false;
    if (target != nullptr && color != nullptr && mono != nullptr && monoBitmap != nullptr)
    {
        HGDIOBJ oldTarget = SelectObject(target, color);
        HGDIOBJ oldMono = SelectObject(mono, monoBitmap);
        // CreateToolbarBitmaps: the mask, then set bits in the transparent colour, clear ones in
        // the face, then the icon over it
        DrawIconEx(mono, 0, 0, icon, size, size, 0, nullptr, DI_MASK);
        SetBkColor(target, RGB(transparent.R, transparent.G, transparent.B));
        SetTextColor(target, RGB(face.R, face.G, face.B));
        BitBlt(target, 0, 0, size, size, mono, 0, 0, SRCCOPY);
        done = DrawIconEx(target, 0, 0, icon, size, size, 0, nullptr, DI_NORMAL) != FALSE;
        SelectObject(mono, oldMono);
        SelectObject(target, oldTarget);
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = size;
        bi.bmiHeader.biHeight = -size;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        std::vector<std::uint32_t> p(static_cast<size_t>(size) * size);
        if (done && GetDIBits(screen, color, 0, size, p.data(), &bi, DIB_RGB_COLORS) == size)
            for (size_t i = 0; i < cell.size(); i++)
                cell[i] = {static_cast<unsigned char>(p[i] >> 16), static_cast<unsigned char>(p[i] >> 8),
                           static_cast<unsigned char>(p[i])};
    }
    if (monoBitmap != nullptr)
        DeleteObject(monoBitmap);
    if (mono != nullptr)
        DeleteDC(mono);
    if (color != nullptr)
        DeleteObject(color);
    if (target != nullptr)
        DeleteDC(target);
    ReleaseDC(nullptr, screen);
    DestroyIcon(icon);
    return done;
}

bool QtDrawAlphaListIcon(const SalIconPixels& icon, bool viaIconList, std::vector<SalRgb>& cell)
{
    const int size = icon.size;
    if (!icon.IsValid() || cell.size() != icon.argb.size())
        return false;
    HDC screen = GetDC(nullptr);
    // the icon: the colour (through a screen-compatible bitmap for CIconList::GetIcon) and mask
    BITMAPV5HEADER h = {};
    h.bV5Size = sizeof(h);
    h.bV5Width = size;
    h.bV5Height = -size;
    h.bV5Planes = 1;
    h.bV5BitCount = 32;
    h.bV5Compression = BI_RGB;
    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(screen, reinterpret_cast<BITMAPINFO*>(&h), DIB_RGB_COLORS, &bits, nullptr, 0);
    if (dib == nullptr)
    {
        ReleaseDC(nullptr, screen);
        return false;
    }
    std::uint32_t* p = static_cast<std::uint32_t*>(bits);
    for (size_t i = 0; i < icon.argb.size(); i++)
        p[i] = viaIconList && (icon.argb[i] >> 24) == 0 ? 0 : icon.argb[i];
    HBITMAP color = dib;
    HBITMAP compatible = nullptr;
    if (viaIconList)
    {
        compatible = CreateCompatibleBitmap(screen, size, size);
        HDC from = CreateCompatibleDC(screen), to = CreateCompatibleDC(screen);
        HGDIOBJ oldFrom = SelectObject(from, dib), oldTo = SelectObject(to, compatible);
        BitBlt(to, 0, 0, size, size, from, 0, 0, SRCCOPY);
        SelectObject(from, oldFrom);
        SelectObject(to, oldTo);
        DeleteDC(from);
        DeleteDC(to);
        color = compatible;
    }
    const int stride = (size + 15) / 16 * 2;
    std::vector<unsigned char> maskBits(static_cast<size_t>(stride) * size, 0);
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++)
        {
            const size_t i = static_cast<size_t>(y) * size + x;
            const bool transparent = viaIconList ? (icon.argb[i] >> 24) == 0 : icon.mask[i] != 0;
            if (transparent)
                maskBits[static_cast<size_t>(y) * stride + x / 8] |= static_cast<unsigned char>(0x80 >> (x % 8));
        }
    HBITMAP mask = CreateBitmap(size, size, 1, 1, maskBits.data());
    ICONINFO info = {};
    info.fIcon = TRUE;
    info.hbmColor = color;
    info.hbmMask = mask;
    HICON handle = mask != nullptr ? CreateIconIndirect(&info) : nullptr;
    // the image list and the draw onto the cell's pixels
    bool done = false;
    HIMAGELIST list = ImageList_Create(size, size, ILC_COLOR32 | ILC_MASK, 0, 1);
    if (handle != nullptr && list != nullptr && ImageList_AddIcon(list, handle) == 0)
    {
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = size;
        bi.bmiHeader.biHeight = -size;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        HBITMAP target = CreateCompatibleBitmap(screen, size, size); // CToolBar's cache
        HDC dc = CreateCompatibleDC(screen);
        std::vector<std::uint32_t> px(cell.size());
        for (size_t i = 0; i < cell.size(); i++)
            px[i] = static_cast<std::uint32_t>(cell[i].R) << 16 | cell[i].G << 8 | cell[i].B;
        SetDIBits(screen, target, 0, size, px.data(), &bi, DIB_RGB_COLORS);
        HGDIOBJ old = SelectObject(dc, target);
        done = ImageList_Draw(list, 0, dc, 0, 0, ILD_NORMAL) != FALSE;
        SelectObject(dc, old);
        if (done && GetDIBits(screen, target, 0, size, px.data(), &bi, DIB_RGB_COLORS) == size)
            for (size_t i = 0; i < cell.size(); i++)
                cell[i] = {static_cast<unsigned char>(px[i] >> 16), static_cast<unsigned char>(px[i] >> 8),
                           static_cast<unsigned char>(px[i])};
        DeleteDC(dc);
        DeleteObject(target);
    }
    if (list != nullptr)
        ImageList_Destroy(list);
    if (handle != nullptr)
        DestroyIcon(handle);
    if (mask != nullptr)
        DeleteObject(mask);
    if (compatible != nullptr)
        DeleteObject(compatible);
    DeleteObject(dib);
    ReleaseDC(nullptr, screen);
    return done;
}

bool QtDrawThemedComboButton(int width, int height, std::vector<SalRgb>& cell)
{
    if (width <= 0 || height <= 0 || cell.size() != static_cast<size_t>(width) * height)
        return false;
    HTHEME theme = sally::qt::OpenThemeData96(L"COMBOBOX");
    if (theme == nullptr)
        return false;
    HDC screen = GetDC(nullptr);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = width;
    bi.bmiHeader.biHeight = -height;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    HBITMAP target = CreateCompatibleBitmap(screen, width, height);
    HDC dc = CreateCompatibleDC(screen);
    std::vector<std::uint32_t> px(cell.size());
    for (size_t i = 0; i < cell.size(); i++)
        px[i] = static_cast<std::uint32_t>(cell[i].R) << 16 | cell[i].G << 8 | cell[i].B;
    SetDIBits(screen, target, 0, height, px.data(), &bi, DIB_RGB_COLORS);
    HGDIOBJ old = SelectObject(dc, target);
    RECT r = {0, 0, width, height};
    // Windows' own combo box draws its arrow alone (CP_DROPDOWNBUTTONRIGHT, CBXSR_NORMAL); Wine's the whole button
    static const bool wine = GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != nullptr;
    const int part = !wine && IsThemePartDefined(theme, 6, 0) ? 6 : 1; // 1: CP_DROPDOWNBUTTON, CBXS_NORMAL
    if (part == 6)
        OffsetRect(&r, 2, -1); // where Windows 11's combo box has it (measured on native's command line, 96 dpi)
    bool done = SUCCEEDED(DrawThemeBackground(theme, dc, part, 1, &r, nullptr));
    SelectObject(dc, old);
    if (done && GetDIBits(screen, target, 0, height, px.data(), &bi, DIB_RGB_COLORS) == height)
        for (size_t i = 0; i < cell.size(); i++)
            cell[i] = {static_cast<unsigned char>(px[i] >> 16), static_cast<unsigned char>(px[i] >> 8),
                       static_cast<unsigned char>(px[i])};
    else
        done = false;
    DeleteDC(dc);
    DeleteObject(target);
    ReleaseDC(nullptr, screen);
    CloseThemeData(theme);
    return done;
}

bool QtMenuArrowGlyph(int size, std::vector<unsigned char>& ink)
{
    if (size <= 0)
        return false;
    HBITMAP mono = CreateBitmap(size, size, 1, 1, nullptr);
    HDC dc = CreateCompatibleDC(nullptr);
    HGDIOBJ old = SelectObject(dc, mono);
    RECT r = {0, 0, size, size};
    const bool drawn = DrawFrameControl(dc, &r, DFC_MENU, DFCS_MENUARROW) != FALSE;
    ink.assign(static_cast<size_t>(size) * size, 0);
    for (int y = 0; drawn && y < size; y++)
        for (int x = 0; x < size; x++)
            ink[static_cast<size_t>(y) * size + x] = GetPixel(dc, x, y) == RGB(0, 0, 0) ? 1 : 0;
    SelectObject(dc, old);
    DeleteDC(dc);
    DeleteObject(mono);
    return drawn;
}
namespace
{
class MenuEndingFilter final : public QtMenuEndingWatch, public QAbstractNativeEventFilter
{
public:
    explicit MenuEndingFilter(std::function<void(const char*, unsigned long long)> seen) : seen_(std::move(seen)) {}
    ~MenuEndingFilter() override
    {
        if (QCoreApplication* app = QCoreApplication::instance())
            app->removeNativeEventFilter(this);
    }
    bool nativeEventFilter(const QByteArray& type, void* message, qintptr*) override
    {
        if (type != "windows_generic_MSG")
            return false;
        const MSG* msg = static_cast<const MSG*>(message);
        const char* name = nullptr;
        switch (msg->message)
        {
        case WM_CANCELMODE: name = "WM_CANCELMODE"; break;
        case WM_ACTIVATEAPP: name = "WM_ACTIVATEAPP"; break;
        case WM_ACTIVATE: name = "WM_ACTIVATE"; break;
        case WM_KILLFOCUS: name = "WM_KILLFOCUS"; break;
        case WM_CAPTURECHANGED: name = "WM_CAPTURECHANGED"; break;
        case WM_NCACTIVATE: name = "WM_NCACTIVATE"; break;
        default: return false;
        }
        seen_(name, static_cast<unsigned long long>(msg->wParam));
        return false; // observed only
    }

private:
    std::function<void(const char*, unsigned long long)> seen_;
};
}

std::unique_ptr<QtMenuEndingWatch> QtWatchMenuEndingMessages(
    std::function<void(const char* message, unsigned long long wParam)> seen)
{
    auto watch = std::make_unique<MenuEndingFilter>(std::move(seen));
    QCoreApplication::instance()->installNativeEventFilter(watch.get());
    return watch;
}

std::wstring QtPaneFolderTypeName()
{
    // icncache.cpp: SHGetFileInfo's type name of the system directory
    wchar_t systemDir[MAX_PATH] = L"";
    if (GetSystemDirectoryW(systemDir, MAX_PATH) == 0)
        return std::wstring();
    SHFILEINFOW shi = {};
    if (SHGetFileInfoW(systemDir, 0, &shi, sizeof(shi), SHGFI_TYPENAME) == 0)
        return std::wstring();
    return shi.szTypeName;
}

std::wstring QtPaneFileTypeName(const std::wstring& extension)
{
    // the association's type (CShellExecuteWnd's Associations): HKCR\.<ext>'s class, that class's name
    if (extension.empty())
        return std::wstring();
    auto read = [](const std::wstring& key, std::wstring& value) {
        DWORD bytes = 0;
        if (RegGetValueW(HKEY_CLASSES_ROOT, key.c_str(), nullptr, RRF_RT_REG_SZ, nullptr, nullptr, &bytes) != ERROR_SUCCESS ||
            bytes < sizeof(wchar_t))
            return false;
        std::vector<wchar_t> data(bytes / sizeof(wchar_t) + 1, L'\0');
        if (RegGetValueW(HKEY_CLASSES_ROOT, key.c_str(), nullptr, RRF_RT_REG_SZ, nullptr, data.data(), &bytes) != ERROR_SUCCESS)
            return false;
        value = data.data();
        return !value.empty();
    };
    std::wstring classKey, type;
    if (!read(L"." + extension, classKey) || !read(classKey, type))
        return std::wstring();
    return type;
}

}
