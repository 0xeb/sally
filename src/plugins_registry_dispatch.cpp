// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "common/configuration/RegistryWriteMonitor.h"

#include "ui/IPrompter.h"
#include "menu.h"
#include "drivelst.h"
#include "cfgdlg.h"
#include "plugins.h"
#include "wide_commctrl.h"
#include "fileswnd.h"
#include "mainwnd.h"
#include "toolbar.h"
#include "zip.h"
#include "common/IRegistry.h"
#include "common/IFileSystem.h"
#include "common/IPathService.h"
#include "common/PluginCatalogTextEncoding.h"
#include "common/unicode/helpers.h"
#include "pack.h"
#include "dialogs.h"
#include "common/peutils.h"
#include "common/PluginsVerPolicy.h"
#include "command_actions_native.h"

// header for saving a DIB to the registry

#define DIB_METHOD_STORE 1   // direct storage 1:1
#define DIB_METHOD_HUFFMAN 2 // static huffman codec

struct CDIBHeader
{
    BYTE Method; // DIB_METHOD_xxx
    WORD bmWidth;
    WORD bmHeight;
    WORD bmWidthBytes;
    BYTE bmPlanes;
    BYTE bmBitsPixel;
};

static IRegistry* GetPluginsRegistryService()
{
    return gRegistry != nullptr ? gRegistry : GetWin32Registry();
}

static bool GetPluginsDirectory(std::wstring& directory)
{
    if (gPathService == nullptr ||
        !gPathService->GetModuleFileName(HInstance, directory).success)
        return false;

    const size_t separator = directory.find_last_of(L"\\/");
    if (separator == std::wstring::npos)
        return false;

    directory.erase(separator + 1);
    directory += L"plugins";
    return true;
}

static bool IsAbsolutePluginPath(const std::wstring& path)
{
    return (path.size() >= 2 && path[0] == L'\\' && path[1] == L'\\') ||
           (path.size() >= 2 && path[1] == L':');
}

static std::wstring GetPluginFullPath(const std::wstring& pluginsDirectory,
                                      const std::wstring& dllName)
{
    if (IsAbsolutePluginPath(dllName))
        return dllName;
    return pluginsDirectory + L"\\" + dllName;
}

static std::wstring EscapeMenuAmpersands(const std::wstring& text)
{
    std::wstring escaped;
    escaped.reserve(text.size());
    for (const wchar_t ch : text)
    {
        if (ch == L'&')
            escaped.push_back(L'&');
        escaped.push_back(ch);
    }
    return escaped;
}

static std::wstring RemoveMenuAmpersands(const std::wstring& text)
{
    std::wstring plain;
    plain.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i)
    {
        if (text[i] != L'&')
            plain.push_back(text[i]);
        else if (i + 1 < text.size() && text[i + 1] == L'&')
            plain.push_back(text[i++]);
    }
    return plain;
}

static std::vector<std::wstring> SplitPluginExtensions(const std::wstring& extensions)
{
    std::vector<std::wstring> result;
    if (extensions.empty())
        return result;

    size_t start = 0;
    for (;;)
    {
        const size_t separator = extensions.find(L';', start);
        result.push_back(extensions.substr(start, separator - start));
        if (separator == std::wstring::npos)
            break;
        start = separator + 1;
    }
    return result;
}

//****************************************************************************
//
// CreateGrayscaleAndMaskBitmaps
//
// Creates a new 24-bit bitmap, copies the source bitmap into it
// and converts it to grayscale (leaving the transparent color unchanged).
//

BOOL CreateGrayscaleDIB(HBITMAP hSource, COLORREF transparent, HBITMAP& hGrayscale)
{
    CALL_STACK_MESSAGE1("CreateGrayscaleDIB(, , ,)");
    BOOL ret = FALSE;
    VOID* lpvBits = NULL;
    hGrayscale = NULL;
    HDC hDC = HANDLES(GetDC(NULL));

    // retrieve the bitmap dimensions
    BITMAPINFO bi;
    memset(&bi, 0, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biBitCount = 0; // we don't want a palette

    if (!GetDIBits(hDC,
                   hSource,
                   0, 0,
                   NULL,
                   &bi,
                   DIB_RGB_COLORS))
    {
        TRACE_E("GetDIBits failed");
        goto exitus;
    }

    if (bi.bmiHeader.biSizeImage == 0)
    {
        TRACE_E("bi.bmiHeader.biSizeImage = 0");
        goto exitus;
    }

    // required color depth is 24 bits
    bi.bmiHeader.biSizeImage = ((((bi.bmiHeader.biWidth * 24) + 31) & ~31) >> 3) * bi.bmiHeader.biHeight;
    // allocate the required space
    lpvBits = malloc(bi.bmiHeader.biSizeImage);
    if (lpvBits == NULL)
    {
        TRACE_E("malloc failed");
        goto exitus;
    }

    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 24;
    bi.bmiHeader.biCompression = BI_RGB;

    // retrieve the actual bitmap data
    if (!GetDIBits(hDC,
                   hSource,
                   0, bi.bmiHeader.biHeight,
                   lpvBits,
                   &bi,
                   DIB_RGB_COLORS))
    {
        TRACE_E("GetDIBits failed");
        goto exitus;
    }

    // convert to grayscale
    BYTE* rgb;
    rgb = (BYTE*)lpvBits;
    int i;
    for (i = 0; i < bi.bmiHeader.biWidth * bi.bmiHeader.biHeight; i++)
    {
        BYTE r = rgb[2];
        BYTE g = rgb[1];
        BYTE b = rgb[0];
        if (transparent != RGB(r, g, b))
        {
            BYTE brightness = GetGrayscaleFromRGB(r, g, b);
            rgb[0] = rgb[1] = rgb[2] = brightness;
        }
        rgb += 3;
    }

    // create a new bitmap from the grayscale data
    hGrayscale = HANDLES(CreateDIBitmap(hDC,
                                        &bi.bmiHeader,
                                        (LONG)CBM_INIT,
                                        lpvBits,
                                        &bi,
                                        DIB_RGB_COLORS));
    if (hGrayscale == NULL)
    {
        TRACE_E("CreateDIBitmap failed");
        goto exitus;
    }

    ret = TRUE;
exitus:
    if (lpvBits != NULL)
        free(lpvBits);
    if (hDC != NULL)
        HANDLES(ReleaseDC(NULL, hDC));
    return ret;
}

BOOL SaveIconList(HKEY hKey, const wchar_t* valueName, CIconList* iconList)
{
    BYTE* rawPNG;
    DWORD rawPNGSize;
    if (iconList->SaveToPNG(&rawPNG, &rawPNGSize))
    {
        IRegistry* registry = GetPluginsRegistryService();
        const bool saved = sally::configuration::RegistryWriteMonitor::Record(
            registry->SetBinary(hKey, valueName, rawPNG, rawPNGSize));
        free(rawPNG);
        return saved;
    }
    else
        return FALSE;
}

BOOL LoadIconList(HKEY hKey, const wchar_t* valueName, CIconList** iconList)
{
    IRegistry* registry = GetPluginsRegistryService();
    RegValueType valueType = RegValueType::None;
    std::vector<uint8_t> data;
    auto result = registry->GetValue(hKey, valueName, valueType, data);
    if (!result.success || valueType != RegValueType::Binary)
        return FALSE;

    *iconList = new CIconList();
    //(*iconList)->Dump = TRUE;
    BOOL ret = (*iconList)->CreateFromRawPNG(data.empty() ? NULL : data.data(), (DWORD)data.size(), 16);
    return ret;
}

/*
BOOL
SaveDIB(HKEY hKey, const char *valueName, HBITMAP hBitmap)
{
  BITMAP bmp;
  if (GetObject(hBitmap, sizeof(bmp), &bmp) == 0 || bmp.bmBits == NULL)
  {
    TRACE_E("GetObject failed");
    return FALSE;
  }

  DWORD buffSize = sizeof(CDIBHeader) + bmp.bmWidthBytes * bmp.bmHeight;
  BYTE *buff = (BYTE*)malloc(buffSize);
  if (buff == NULL)
  {
    TRACE_E(LOW_MEMORY);
    return FALSE;
  }

  CDIBHeader *hdr = (CDIBHeader*)buff;
  hdr->Method = DIB_METHOD_HUFFMAN;
  hdr->bmWidth = (BYTE)bmp.bmWidth;
  hdr->bmHeight = (WORD)bmp.bmHeight;
  hdr->bmWidthBytes = (WORD)bmp.bmWidthBytes;
  hdr->bmPlanes = (BYTE)bmp.bmPlanes;
  hdr->bmBitsPixel = (BYTE)bmp.bmBitsPixel;

  // try to compress the data using the codec
  CStaticHuffmanCodec codec;
  DWORD compressed;
  compressed = codec.EncodeBuffer((const BYTE *)bmp.bmBits,
                                  buff + sizeof(CDIBHeader),
                                  bmp.bmWidthBytes * bmp.bmHeight);
  if (compressed == 0)
  {
    hdr->Method = DIB_METHOD_STORE;
    compressed = bmp.bmWidthBytes * bmp.bmHeight;
    memcpy(buff + sizeof(CDIBHeader), bmp.bmBits, compressed);
  }

  LONG res = RegSetValueEx(hKey, valueName, 0, REG_BINARY, buff, sizeof(CDIBHeader) + compressed);
  delete(buff);

  return TRUE;
}

BOOL
LoadDIB(HKEY hKey, const char *valueName, HBITMAP *hBitmap)
{
  DWORD gettedType;
  DWORD bufferSize;
  LONG res = SalRegQueryValueEx(hKey, valueName, 0, &gettedType, NULL, &bufferSize);
  if (res != ERROR_SUCCESS || gettedType != REG_BINARY)
    return FALSE;

  BYTE *buff = (BYTE*)malloc(bufferSize + 4);  // +4 because CStaticHuffmanCodec::DecodeBuffer() reads four bytes past the buffer (it doesn't use the values but reading beyond the allocated buffer sometimes caused exceptions)
  if (buff == NULL)
  {
    TRACE_E(LOW_MEMORY);
    return FALSE;
  }
  *(DWORD *)(buff + bufferSize) = 0;  // clear the buffer overflow so it does not contain random values
  DWORD bufferSize2 = bufferSize;
  res = SalRegQueryValueEx(hKey, valueName, 0, &gettedType, buff, &bufferSize2);
  if (res != ERROR_SUCCESS || bufferSize2 != bufferSize)
  {
    free(buff);
    return FALSE;
  }
  CDIBHeader *hdr = (CDIBHeader*)buff;
  if (hdr->Method != DIB_METHOD_STORE && hdr->Method != DIB_METHOD_HUFFMAN)
  {
    TRACE_E("LoadDIB: unknown CDIBHeader Method");
    free(buff);
    return FALSE;
  }

  BITMAPINFO *bi = (BITMAPINFO*) calloc(sizeof(BITMAPINFOHEADER) + 256 * sizeof(RGBQUAD), 1);
  if (bi == NULL)
  {
    TRACE_E(LOW_MEMORY);
    free(buff);
    return FALSE;
  }

  bi->bmiHeader.biSize = sizeof(bi->bmiHeader);
  bi->bmiHeader.biWidth = hdr->bmWidth;
  bi->bmiHeader.biHeight = -hdr->bmHeight;  // top-down
  bi->bmiHeader.biPlanes = hdr->bmPlanes;
  bi->bmiHeader.biBitCount = hdr->bmBitsPixel;
  bi->bmiHeader.biCompression = BI_RGB;
  bi->bmiHeader.biClrUsed = 256;
  memcpy(bi->bmiColors, ColorTable, 256 * sizeof(RGBQUAD));

  void *lpBits = NULL;
  HBITMAP hBmp = HANDLES(CreateDIBSection(NULL, bi, DIB_RGB_COLORS, &lpBits, NULL, 0));
  free(bi);
  if (hBmp == NULL)
  {
    TRACE_E("CreateDIBSection failed");
    free(buff);
    return FALSE;
  }

  if (hdr->Method == DIB_METHOD_STORE)
    memcpy(lpBits, buff + sizeof(CDIBHeader), hdr->bmWidthBytes * hdr->bmHeight);
  else
  {
    // DIB_METHOD_HUFFMAN
    CStaticHuffmanCodec codec;
    DWORD uncompressed;
    uncompressed = codec.DecodeBuffer((const BYTE *)buff + sizeof(CDIBHeader),
                                      bufferSize2 - sizeof(CDIBHeader),
                                      (BYTE*)lpBits,
                                      hdr->bmWidthBytes * hdr->bmHeight);
    if (uncompressed == 0 ||
        uncompressed != (DWORD)(hdr->bmWidthBytes * hdr->bmHeight))
    {
      TRACE_E("Error in decompression of DIB (Huffman)");
      free(buff);
      DeleteObject(hBmp);
      return FALSE;
    }
  }
  free(buff);
  *hBitmap = hBmp;

  return TRUE;
}
*/
/*
#define ROP_DSna 0x00220326
HICON GetIconFromDIB(HBITMAP hBitmap, int index)
{
  // create a B&W mask and a color bitmap according to the display
  HDC hDC = HANDLES(GetDC(NULL));
  HBITMAP hMask = HANDLES(CreateBitmap(16, 16, 1, 1, NULL));
  HBITMAP hColor = HANDLES(CreateCompatibleBitmap(hDC, 16, 16));
  HANDLES(ReleaseDC(NULL, hDC));

  hDC = HANDLES(CreateCompatibleDC(NULL));
  SelectObject(hDC, hColor);

  // borrow hDCMask to copy the source bitmap into hDC
  HDC hDCMask = HANDLES(CreateCompatibleDC(NULL));
  SelectObject(hDCMask, hBitmap);
  BitBlt(hDC, 0, 0, 16, 16, hDCMask, 0, 0, SRCCOPY);

  // select the mask into hDCMask
  SelectObject(hDCMask, hMask);

  // purple is the transparent color
  SetBkColor(hDC, RGB(255, 0, 255));

  BitBlt(hDCMask, 0, 0, 16, 16, hDC, 0, 0, SRCCOPY);
  BitBlt(hDC, 0, 0, 16, 16, hDCMask, 0, 0, ROP_DSna);

  HANDLES(DeleteDC(hDC));
  HANDLES(DeleteDC(hDCMask));

  ICONINFO ii;
  ii.fIcon    = TRUE;
  ii.xHotspot = 0;
  ii.yHotspot = 0;
  ii.hbmColor = hColor;
  ii.hbmMask  = hMask;
  HICON hIcon = HANDLES(CreateIconIndirect(&ii));

  HANDLES(DeleteObject(hColor));
  HANDLES(DeleteObject(hMask));

  return hIcon;
}
*/
/* this version did not work on older Windows (before W2K), icons had transparent areas
HICON GetIconFromDIB(HBITMAP hBitmap, int index)
{
  // the color bitmap must be compatible with the display
  HDC hDC = HANDLES(GetDC(NULL));
  HBITMAP hMask = HANDLES(CreateBitmap(16, 16, 1, 1, NULL)); // the mask must be B&W
  HBITMAP hColor = HANDLES(CreateCompatibleBitmap(hDC, 16, 16));
  HANDLES(ReleaseDC(NULL, hDC));

  HDC hSrcDC = HANDLES(CreateCompatibleDC(NULL));
  HBITMAP hOldSrcBmp = (HBITMAP)SelectObject(hSrcDC, hBitmap);

  HDC hDstDC = HANDLES(CreateCompatibleDC(NULL));
  HBITMAP hOldDstBmp = (HBITMAP)SelectObject(hDstDC, hMask);

  // mask: purple becomes white, others black
  SetBkColor(hSrcDC, RGB(255, 0, 255));
  BitBlt(hDstDC, 0, 0, 16, 16, hSrcDC, 0, 0, SRCCOPY);

  // color part: copy colors
  SelectObject(hDstDC, hColor);
  BitBlt(hDstDC, 0, 0, 16, 16, hSrcDC, 0, 0, SRCCOPY);
  // the masked part must be blackened
  SelectObject(hSrcDC, hMask);
  BitBlt(hDstDC, 0, 0, 16, 16, hSrcDC, 0, 0, 0x00220326); // "DSna" Ternary Raster Operations

  SelectObject(hDstDC, hOldDstBmp);
  HANDLES(DeleteDC(hDstDC));

  SelectObject(hSrcDC, hOldSrcBmp);
  HANDLES(DeleteDC(hSrcDC));

  ICONINFO ii;
  ii.fIcon = TRUE;
  ii.xHotspot = 0;
  ii.yHotspot = 0;
  ii.hbmMask = hMask;
  ii.hbmColor = hColor;
  HICON hIcon = HANDLES(CreateIconIndirect(&ii));
  HANDLES(DeleteObject(hMask));
  HANDLES(DeleteObject(hColor));
  return hIcon;
}

*/

//
// ****************************************************************************
// CPlugins
//

namespace
{
class CPluginsDataLock
{
    CPlugins& Owner;
public:
    explicit CPluginsDataLock(CPlugins& owner) : Owner(owner) { Owner.EnterDataCS(); }
    ~CPluginsDataLock() { Owner.LeaveDataCS(); }
};

void DisposePluginRecord(CPluginData* record)
{
    if (record->CanDestroyActionOwner())
    {
        delete record;
        return;
    }
    // A shutdown/rollback can detach an owner while another UI thread is still
    // in its action callback. Keep the entire SDK owner as well as the DLL alive.
    // This deliberately has no CRT destructor: process exit releases mappings
    // after terminating other threads, unlike global C++ destruction.
    TRACE_E("Plugin owner retained until process exit because action callbacks are still active.");
    try
    {
        static auto* retained = new std::vector<CPluginData*>;
        retained->push_back(record);
    }
    catch (...)
    {
        // Losing a diagnostic root on OOM must not unmap code or free the owner
        // that an outstanding callback still uses. The OS still owns its mapping.
    }
}
}

void CPlugins::DestroyPluginRecords(bool notify)
{
    std::vector<CPluginData*> records;
    {
        CPluginsDataLock lock(*this);
        if (!Data.Count)
            return;
        records.assign(Data.GetData(), Data.GetData() + Data.Count);
        Data.DetachMembers();
    }
    if (notify)
        sally::commands::NotifyPluginMenuActionsChanged();
    // Plugin Release and DLL detach may reenter host code. Never hold DataCS
    // across either callback, including registry-load rollback and shutdown.
    for (auto record : records)
        DisposePluginRecord(record);
}

void CPlugins::DeletePluginRecord(int index)
{
    CPluginData* record = nullptr;
    {
        CPluginsDataLock lock(*this);
        if (index < 0 || index >= Data.Count)
            return;
        record = Data[index];
        Data.Detach(index);
    }
    sally::commands::NotifyPluginMenuActionsChanged();
    DisposePluginRecord(record);
}

void CPlugins::ReleaseData()
{
    ServiceQueue.Attach(0);
    DestroyPluginRecords(false); // main-window teardown has already completed
    Order.clear();
}

void CPlugins::Clear()
{
    DestroyPluginRecords();
    DefaultConfiguration = FALSE;
    sally::commands::NotifyPluginMenuActionsChanged();
}

CPlugins::~CPlugins()
{
    int i;
    Order.clear();

    // LastPlgCmdPlugin is now std::string (auto-destruct)
    for (i = 0; i < Data.Count; i++)
    {
        if (Data[i]->GetLoaded())
        {
            TRACE_EW(L"Plugin " << Data[i]->Name << L" is still loaded!");
        }
    }
    DestroyPluginRecords(false);
    HANDLES(DeleteCriticalSection(&DataCS));
}

BOOL CPlugins::IsPluginFS(const wchar_t* fsName, int& index, int& fsNameIndex)
{
    index = -1;
    fsNameIndex = -1;
    int i;
    for (i = 0; i < Data.Count; i++)
    {
        CPluginData* p = Data[i];
        if (p->SupportFS)
        {
            int j;
            for (j = 0; j < (int)p->FSNames.size(); j++)
            {
                if (StrICmpW(p->FSNames[j].c_str(), fsName) == 0)
                {
                    index = i;
                    fsNameIndex = j;
                    return TRUE;
                }
            }
        }
    }
    return FALSE;
}

BOOL CPlugins::AreFSNamesFromSamePlugin(const wchar_t* fsName1, const wchar_t* fsName2, int& fsName2Index)
{
    fsName2Index = -1;
    int i;
    for (i = 0; i < Data.Count; i++)
    {
        CPluginData* p = Data[i];
        if (p->SupportFS)
        {
            int j;
            for (j = 0; j < (int)p->FSNames.size(); j++)
            {
                if (StrICmpW(p->FSNames[j].c_str(), fsName1) == 0) // fsName1 found
                {
                    int k;
                    for (k = 0; k < (int)p->FSNames.size(); k++)
                    {
                        if (StrICmpW(p->FSNames[k].c_str(), fsName2) == 0)
                        {
                            fsName2Index = k;
                            return TRUE; // fsName2 found in the same plugin
                        }
                    }
                    return FALSE;
                }
            }
        }
    }
    return FALSE;
}

BOOL CPlugins::FindLastCommand(int* pluginIndex, int* menuItemIndex, BOOL rebuildDynMenu, HWND parent)
{
    // we must know the path to the plugin that owned the last command
    if (!LastPlgCmdPlugin.empty())
    {
        int i;
        for (i = 0; i < Data.Count; i++)
        {
            CPluginData* p = Data[i];
            // locate the plugin
            if (StrICmpW(p->DLLName.c_str(), LastPlgCmdPlugin.c_str()) == 0)
            {
                if (p->GetLoaded()) // if the plugin isn't loaded we pretend we didn't find anything
                {
                    // last-cmd from dynamic menu: rebuild required so we show the item from the
                    // updated menu version (otherwise after opening a submenu and rebuilding the menu, the last-cmd item could disappear)
                    if (!rebuildDynMenu || !p->SupportDynMenuExt || p->BuildMenu(parent, FALSE))
                    {
                        // find LastPlgCmdID in the plugin menu
                        int j;
                        for (j = 0; j < p->MenuItems.Count; j++)
                        {
                            CPluginMenuItem* menuItem = p->MenuItems[j];
                            if (menuItem->ID == LastPlgCmdID)
                            {
                                *pluginIndex = i;
                                *menuItemIndex = j;
                                return TRUE;
                            }
                        }
                    }
                }
                break; // no further match of DLLName is possible
            }
        }
        // command was not found, clear Last Command item to avoid "resurrection" of old commands after reloading the plugin or re-adding an item to the dynamic menu
        LastPlgCmdPlugin.clear();
    }
    return FALSE;
}

BOOL CPlugins::OnLastCommand(CFilesWindow* panel, HWND parent)
{
    int pluginIndex;
    int menuItemIndex;
    if (FindLastCommand(&pluginIndex, &menuItemIndex, FALSE, parent)) // returns FALSE if the plugin isn't loaded
    {
        // OnLastCommand can be triggered via Ctrl+I so the menu may not be shown
        // and the state cache might not be computed
        CalculateStateCache();

        CPluginData* pluginData = Data[pluginIndex];

        MENU_ITEM_INFO dummy;
        if (pluginData->GetMenuItemStateType(pluginIndex, menuItemIndex, &dummy))
        {
            BOOL unselect;
            if (pluginData->ExecuteMenuItem2(panel, parent, pluginIndex, LastPlgCmdID, unselect))
            {
                return unselect; // processed, stop
            }
        }
    }
    return FALSE;
}

BOOL CPlugins::ExecuteCommand(int pluginIndex, int menuItemIndex, CFilesWindow* panel, HWND parent)
{
    CalculateStateCache();

    CPluginData* pluginData = Data[pluginIndex];

    if (pluginData->InitDLL(parent)) // to call GetMenuItemStateType(), PluginIfaceForMenuExt must be initialized
    {
        MENU_ITEM_INFO dummy;
        if (pluginData->GetMenuItemStateType(pluginIndex, menuItemIndex, &dummy))
        {
            int id = pluginData->MenuItems[menuItemIndex]->ID;
            BOOL unselect;
            if (pluginData->ExecuteMenuItem2(panel, parent, pluginIndex, id, unselect))
            {
                return unselect; // processed, stop
            }
        }
    }
    return FALSE;
}

void CPlugins::InitMenuItems(HWND parent, CMenuPopup* root)
{
    // build individual submenus for plugins

    // clear SUIDs and allow potential BuildMenu() calls in all menus
    int i;
    for (i = 0; i < Data.Count; i++)
    {
        Data[i]->ClearSUID();
        Data[i]->DynMenuWasAlreadyBuild = FALSE;
    }

    LastSUID = CM_PLUGINCMD_MIN; // we initialize the counter used for generating SUIDs

    // clear previous items or determine the original count of items in the root menu
    int count = root->GetItemCount();
    if (RootMenuItemsCount == -1)
        RootMenuItemsCount = count;
    if (count > RootMenuItemsCount)
        if (!root->RemoveItemsRange(RootMenuItemsCount, count - 1))
            return; // error

    // add submenus for plugins that have any items and clear their SUIDs
    // (new numbers will be assigned)
    count = RootMenuItemsCount;
    UpdatePluginsOrder(Configuration.KeepPluginsSorted);
    for (i = 0; i < (int)Order.size(); i++)
    {
        int orderIndex = Order[i].Index;
        CPluginData* p = Data[orderIndex];
        p->SubMenu = NULL;                                  // this plugin has no submenu yet
        if (p->SupportDynMenuExt || p->MenuItems.Count > 0) // dynamic menu or it has some items
        {
            // due to SkillLevel reduction the submenu might be empty; skip empty submenus
            BOOL containVisibleItem = p->SupportDynMenuExt;
            if (!containVisibleItem)
            {
                int j;
                for (j = 0; j < p->MenuItems.Count; j++)
                {
                    if (p->MenuItems[j]->SkillLevel & CfgSkillLevelToMenu(Configuration.SkillLevel))
                    {
                        containVisibleItem = TRUE;
                        break;
                    }
                    else
                    {
                        if (p->MenuItems[j]->Type == pmitStartSubmenu)
                        { // if this is a submenu we must skip all its items and submenus
                            int level = 1;
                            for (j++; j < p->MenuItems.Count; j++)
                            {
                                CPluginMenuItemType type = p->MenuItems[j]->Type;
                                if (type == pmitStartSubmenu)
                                    level++;
                                else
                                {
                                    if (type == pmitEndSubmenu && --level == 0)
                                        break; // end of submenu reached
                                }
                            }
                        }
                    }
                }
            }
            if (containVisibleItem)
            {
                MENU_ITEM_INFO mi;
                if (count == RootMenuItemsCount && RootMenuItemsCount != 0)
                { // first submenu -> a separator must be added
                    mi.Mask = MENU_MASK_TYPE;
                    mi.Type = MENU_TYPE_SEPARATOR;
                    root->InsertItem(count++, TRUE, &mi);
                }

                // insert an empty submenu for the plugin
                mi.Mask = MENU_MASK_TYPE | MENU_MASK_SUBMENU | MENU_MASK_STRING |
                          MENU_MASK_IMAGEINDEX | MENU_MASK_ID;
                mi.Type = MENU_TYPE_STRING;

                const std::wstring pluginName = EscapeMenuAmpersands(p->Name);

                mi.String = const_cast<wchar_t*>(pluginName.c_str());
                mi.ImageIndex = (p->PluginSubmenuIconIndex != -1) ? orderIndex : -1;
                mi.SubMenu = new CMenuPopup();
                p->SubMenu = (CMenuPopup*)mi.SubMenu; // assign this submenu to this plugin
                mi.ID = CML_PLUGINS_SUBMENU;
                root->InsertItem(count++, TRUE, &mi);
            }
        }
    }

    // compute a new CPluginsStateCache::ActualStateMask and other variables (if worthwhile)
    // later CPluginData::GetMaskForMenuItems will determine the mask from them
    CalculateStateCache();

    // set the Last Command item
    std::wstring lastCmdStr;
    MENU_ITEM_INFO lcmii;
    lcmii.Type = MENU_TYPE_STRING;
    lcmii.Mask = MENU_MASK_TYPE | MENU_MASK_STRING | MENU_MASK_STATE | MENU_MASK_FLAGS;
    lcmii.Flags = MENU_FLAG_NOHOTKEY; // prevent AssignHotKeys from adding a hot key to this item
    BOOL setToDefaultItem = TRUE;
    int pluginIndex;
    int menuItemIndex;
    if (FindLastCommand(&pluginIndex, &menuItemIndex, TRUE, parent))
    {
        CPluginData* pluginData = Data[pluginIndex];
        CPluginMenuItem* menuItem = pluginData->MenuItems[menuItemIndex];
        if (!menuItem->Name.empty()) // display the item even if it doesn't match the current skill level
        {
            lcmii.State = 0;
            pluginData->GetMenuItemStateType(pluginIndex, menuItemIndex, &lcmii);

            std::wstring pluginName = pluginData->Name;
            const size_t open = pluginName.find(L'('); // drop text in parentheses from plugin name ("WinSCP (SFTP/SCP Client)" -> "WinSCP")
            if (open != std::wstring::npos)
            {
                const size_t close = pluginName.find(L')', open + 1);
                if (close != std::wstring::npos)
                {
                    const size_t eraseFrom = open > 0 && pluginName[open - 1] == L' ' ? open - 1 : open;
                    pluginName.erase(eraseFrom, close + 1 - eraseFrom);
                }
            }
            lastCmdStr = EscapeMenuAmpersands(pluginName) + L": ";
            std::wstring commandName = menuItem->Name;
            if ((menuItem->HotKey & HOTKEY_HINT) != 0)
            {
                const size_t hint = commandName.find(L'\t');
                if (hint != std::wstring::npos)
                    commandName.erase(hint);
            }
            commandName = EscapeMenuAmpersands(RemoveMenuAmpersands(commandName));
            lastCmdStr += commandName;

            // append the hot key from the original string
            const wchar_t* hotKey = LoadStrW(IDS_MENU_PLG_LASTCMD);
            while (*hotKey != 0 && *hotKey != L'\t')
                hotKey++;
            lastCmdStr += hotKey;
            setToDefaultItem = FALSE;
        }
    }
    if (setToDefaultItem)
    {
        // the old command isn't available, insert a disabled default item there
        lcmii.State = MENU_STATE_GRAYED;
        lastCmdStr = LoadStrW(IDS_MENU_PLG_LASTCMD);
    }
    lcmii.String = const_cast<wchar_t*>(lastCmdStr.c_str());
    root->SetItemInfo(CM_LAST_PLUGIN_CMD, FALSE, &lcmii);
}

BOOL CPlugins::InitPluginsBar(CToolBar* bar)
{
    UpdatePluginsOrder(Configuration.KeepPluginsSorted);
    TLBI_ITEM_INFO2 tii;
    int i;
    for (i = 0; i < (int)Order.size(); i++)
    {
        int orderIndex = Order[i].Index;
        CPluginData* plugin = Plugins.Get(orderIndex);
        if (plugin == NULL || plugin->MenuItems.Count == 0 && !plugin->SupportDynMenuExt || !GetShowInBar(orderIndex))
            continue;

        tii.Mask = TLBI_MASK_STYLE | TLBI_MASK_IMAGEINDEX | TLBI_MASK_ID;
        tii.Style = TLBI_STYLE_WHOLEDROPDOWN | TLBI_STYLE_DROPDOWN;
        tii.ImageIndex = orderIndex;
        tii.ID = CM_PLUGINCMD_MIN + orderIndex; // mainwnd3 receives this as WM_USER_TBDROPDOWN
        bar->InsertItem2(0xFFFFFFFF, TRUE, &tii);
    }
    return TRUE;
}

BOOL CPlugins::InitPluginMenuItemsForBar(HWND parent, int index, CMenuPopup* menu)
{
    CPluginData* plugin = Plugins.Get(index);
    if (plugin == NULL)
    {
        TRACE_E("Plugin does not exist, index=" << index);
        return FALSE;
    }
    // clear SUIDs and allow potential BuildMenu() calls in all menus
    int i;
    for (i = 0; i < Data.Count; i++)
    {
        Data[i]->ClearSUID();
        Data[i]->DynMenuWasAlreadyBuild = FALSE;
    }

    LastSUID = CM_PLUGINCMD_MIN; // initialize the counter used for generating SUIDs
    CalculateStateCache();
    if (menu->GetPopupID() != CML_PLUGINS_SUBMENU)
        TRACE_E("CPlugins::InitPluginMenuItemsForBar() internal warning: wrong menu ID in, imagelists will not be destroyed!");
    plugin->InitMenuItems(parent, index, menu);
    menu->SetImageList(plugin->CreateImageList(TRUE), TRUE); // the imagelist is destroyed in CMainWindow::WindowProc / WM_USER_UNINITMENUPOPUP (menu must have ID CML_PLUGINS_SUBMENU)
    menu->SetHotImageList(plugin->CreateImageList(FALSE), TRUE);
    plugin->ReleasePluginDynMenuIcons(); // icons are in the menu image lists and this object is no longer needed (everything is obtained again when the menu shows next time)
    return TRUE;
}

void CPlugins::CalculateStateCache()
{
    StateCache.Clean();
    StateCache.ActualStateMask = MENU_EVENT_TRUE;
    //  if (count > RootMenuItemsCount)
    //  {
    // MENU_EVENT_THIS_PLUGIN_XXX and MENU_EVENT_TARGET_THIS_PLUGIN_XXX are set for
    // each plugin separately in CPluginData::InitMenuItems

    // MENU_EVENT_DISK, ActiveUnpackerIndex, ActivePackerIndex, ActiveFSIndex
    if (MainWindow->GetActivePanel()->Is(ptDisk))
        StateCache.ActualStateMask |= MENU_EVENT_DISK;
    else
    {
        if (MainWindow->GetActivePanel()->Is(ptZIPArchive))
        {
            int format = PackerFormatConfig.PackIsArchive(MainWindow->GetActivePanel()->GetZIPArchive());
            if (format != 0) // not an error
            {
                format--;
                int index = PackerFormatConfig.GetUnpackerIndex(format);
                if (index < 0)
                    StateCache.ActiveUnpackerIndex = -index - 1; // it's a plugin
                if (PackerFormatConfig.GetUsePacker(format))
                {
                    index = PackerFormatConfig.GetPackerIndex(format);
                    if (index < 0)
                        StateCache.ActivePackerIndex = -index - 1; // it's a plugin
                }
            }
        }
        else
        {
            if (MainWindow->GetActivePanel()->Is(ptPluginFS))
            {
                CPluginFSInterfaceEncapsulation* fs = MainWindow->GetActivePanel()->GetPluginFS();
                if (fs->NotEmpty()) // should be "always true"
                {                   // according to the interface, we find the plug-in index in the active panel
                    StateCache.ActiveFSIndex = Plugins.GetIndex(fs->GetPluginInterface());
                }
            }
        }
    }

    // MENU_EVENT_TARGET_DISK, NonactiveUnpackerIndex, NonactivePackerIndex, NonactiveFSIndex
    if (MainWindow->GetNonActivePanel()->Is(ptDisk))
        StateCache.ActualStateMask |= MENU_EVENT_TARGET_DISK;
    else
    {
        if (MainWindow->GetNonActivePanel()->Is(ptZIPArchive))
        {
            int format = PackerFormatConfig.PackIsArchive(MainWindow->GetNonActivePanel()->GetZIPArchive());
            if (format != 0) // not an error
            {
                format--;
                int index = PackerFormatConfig.GetUnpackerIndex(format);
                if (index < 0)
                    StateCache.NonactiveUnpackerIndex = -index - 1; // it's a plugin
                if (PackerFormatConfig.GetUsePacker(format))
                {
                    index = PackerFormatConfig.GetPackerIndex(format);
                    if (index < 0)
                        StateCache.NonactivePackerIndex = -index - 1; // it's a plugin
                }
            }
        }
        else
        {
            if (MainWindow->GetNonActivePanel()->Is(ptPluginFS))
            {
                CPluginFSInterfaceEncapsulation* fs = MainWindow->GetNonActivePanel()->GetPluginFS();
                if (fs->NotEmpty()) // should be "always true"
                {                   // according to the interface, we find the plug-in index in the non-active panel
                    StateCache.NonactiveFSIndex = Plugins.GetIndex(fs->GetPluginInterface());
                }
            }
        }
    }

    // A tree provides its path, with no flat file/folder selection contract.
    if (MainWindow->GetActivePanel()->Tabs.ActiveTab().Role == sally::tabs::TabRole::Tree) return;

    // MENU_EVENT_SUBDIR
    BOOL upDir = (MainWindow->GetActivePanel()->Dirs->Count != 0 &&
                  wcscmp(MainWindow->GetActivePanel()->Dirs->At(0).Name, L"..") == 0);
    if (upDir)
        StateCache.ActualStateMask |= MENU_EVENT_SUBDIR;

    // MENU_EVENT_FILE_FOCUSED, MENU_EVENT_DIR_FOCUSED and MENU_EVENT_UPDIR_FOCUSED
    // + computation of FileUnpackerIndex and FilePackerIndex
    int caret = MainWindow->GetActivePanel()->GetCaretIndex();
    if (caret >= 0)
    {
        if (caret == 0 && upDir)
            StateCache.ActualStateMask |= MENU_EVENT_UPDIR_FOCUSED;
        else
        {
            if (caret < MainWindow->GetActivePanel()->Dirs->Count)
                StateCache.ActualStateMask |= MENU_EVENT_DIR_FOCUSED;
            else
            {
                if (caret < MainWindow->GetActivePanel()->Dirs->Count +
                                MainWindow->GetActivePanel()->Files->Count)
                {
                    StateCache.ActualStateMask |= MENU_EVENT_FILE_FOCUSED;

                    CFileData* file = &MainWindow->GetActivePanel()->Files->At(caret -
                                                                               MainWindow->GetActivePanel()->Dirs->Count);

                    int format = PackerFormatConfig.PackIsArchive(file->Name);
                    if (format != 0) // not an error
                    {
                        format--;
                        int index = PackerFormatConfig.GetUnpackerIndex(format);
                        if (index < 0)
                            StateCache.FileUnpackerIndex = -index - 1; // it's a plugin
                        if (PackerFormatConfig.GetUsePacker(format))
                        {
                            index = PackerFormatConfig.GetPackerIndex(format);
                            if (index < 0)
                                StateCache.FilePackerIndex = -index - 1; // it's a plugin
                        }
                    }
                }
            }
        }
    }

    // MENU_EVENT_FILES_SELECTED a MENU_EVENT_DIRS_SELECTED
    int count = MainWindow->GetActivePanel()->GetSelCount();
    if (count > 0)
    {
        int* buf = (int*)malloc(sizeof(int) * count);
        if (buf != NULL)
        {
            if (MainWindow->GetActivePanel()->GetSelItems(count, buf) == count)
            {
                while (count-- > 0)
                {
                    if (buf[count] > 0 || buf[count] == 0 && !upDir)
                    {
                        if (buf[count] < MainWindow->GetActivePanel()->Dirs->Count)
                            StateCache.ActualStateMask |= MENU_EVENT_DIRS_SELECTED;
                        else
                            StateCache.ActualStateMask |= MENU_EVENT_FILES_SELECTED;
                    }
                }
            }
            free(buf);
        }
        else
            TRACE_E(LOW_MEMORY);
    }
    //  }
}

void CPlugins::InitSubMenuItems(HWND parent, CMenuPopup* submenu)
{
    // we check whether they are not entering any of the plug-in's submenus
    int i;
    for (i = 0; i < Data.Count; i++)
    {
        CPluginData* p = Data[i];
        if (p->SubMenu == submenu) // plugin submenu initialization
        {
            if (submenu->GetPopupID() != CML_PLUGINS_SUBMENU)
                TRACE_E("CPlugins::InitSubMenuItems() internal warning: wrong menu ID in, imagelists will not be destroyed!");
            p->InitMenuItems(parent, i, p->SubMenu);
            submenu->SetImageList(p->CreateImageList(TRUE), TRUE); // the imagelist is destroyed in CMainWindow::WindowProc / WM_USER_UNINITMENUPOPUP (menu must have ID CML_PLUGINS_SUBMENU)
            submenu->SetHotImageList(p->CreateImageList(FALSE), TRUE);
            break;
        }
    }
}

BOOL CPlugins::ExecuteMenuItem(CFilesWindow* panel, HWND parent, int suid)
{
    BOOL unselect;
    int i;
    for (i = 0; i < Data.Count; i++)
    {
        CPluginData* pluginData = Data[i];
        if (pluginData->ExecuteMenuItem(panel, parent, i, suid, unselect))
            return unselect; // processed, stop
    }
    return FALSE;
}

BOOL CPlugins::HelpForMenuItem(HWND parent, int suid)
{
    BOOL helpDisplayed;
    int i;
    for (i = 0; i < Data.Count; i++)
    {
        CPluginData* pluginData = Data[i];
        if (pluginData->HelpForMenuItem(parent, i, suid, helpDisplayed))
            return helpDisplayed; // processed, stop
    }
    return FALSE;
}

HIMAGELIST
CPlugins::CreateIconsList(BOOL gray)
{
    int iconSize = GetIconSizeForSystemDPI(ICONSIZE_16);
    HIMAGELIST hIL = ImageList_Create(iconSize, iconSize, GetImageListColorFlags() | ILC_MASK, 0, 1);
    if (hIL != NULL)
    {
        HICON hDefIcon = SalLoadIcon(HInstance, IDI_PLUGIN, iconSize);
        int i;
        for (i = 0; i < Data.Count; i++)
        {
            CPluginData* p = Data[i];
            if (p->PluginIcons != NULL && p->PluginIconIndex != -1)
            {
                CIconList* iconList = gray ? p->PluginIconsGray : p->PluginIcons;
                if (p->PluginIconsGray == NULL)
                    iconList = p->PluginIcons;
                HICON hIcon = iconList->GetIcon(p->PluginIconIndex, TRUE);
                ImageList_AddIcon(hIL, hIcon);
                HANDLES(DestroyIcon(hIcon));
            }
            else
                ImageList_AddIcon(hIL, hDefIcon);
        }
        HANDLES(DestroyIcon(hDefIcon));
    }
    return hIL;
}

void CPlugins::AddNamesToListView(HWND hListView, BOOL setOnly, int* numOfLoaded)
{
    CALL_STACK_MESSAGE3("CPlugins::AddNamesToListView(0x%p, %d)", hListView, setOnly);

    // prepare the Order array
    UpdatePluginsOrder(Configuration.KeepPluginsSorted);

    if (!setOnly)
        ListView_DeleteAllItems(hListView);

    int loaded = 0;
    int i;
    for (i = 0; i < (int)Order.size(); i++)
    {
        int orderIndex = Order[i].Index;
        CPluginData* plugin = Data[orderIndex];
        if (plugin->GetLoaded())
            loaded++;
        if (!setOnly)
        {
            LVITEMW lvi;
            lvi.mask = LVIF_TEXT;
            lvi.iItem = i;
            lvi.iSubItem = 0;
            wchar_t buffEmpty[] = L"";
            lvi.pszText = buffEmpty;
            ListView_InsertItemW(hListView, &lvi);
        }
        // icon
        LVITEM lvi;
        lvi.mask = LVIF_IMAGE;
        lvi.iItem = i;
        lvi.iSubItem = 0;
        lvi.iImage = orderIndex;
        ListView_SetItem(hListView, &lvi);
        // plugin name
        ListView_SetItemTextW(hListView, i, 0, const_cast<wchar_t*>(plugin->Name.c_str()));
        // loaded
        ListView_SetItemTextW(hListView, i, 1,
                              const_cast<wchar_t*>(LoadStrW(plugin->GetLoaded() ? IDS_PLUGINS_LOADED_YES : IDS_PLUGINS_LOADED_NO)));
        // version
        ListView_SetItemTextW(hListView, i, 2, const_cast<wchar_t*>(plugin->Version.c_str()));
        // location
        ListView_SetItemTextW(hListView, i, 3, const_cast<wchar_t*>(plugin->DLLName.c_str()));
    }
    *numOfLoaded = loaded;
}

void CPlugins::AddThumbLoaderPlugins(TIndirectArray<CPluginData>& thumbLoaderPlugins)
{
    CALL_STACK_MESSAGE1("CPlugins::AddThumbLoaderPlugins()");
    if (MainWindow != NULL && !MainWindow->DoNotLoadAnyPlugins)
    {
        int i;
        for (i = 0; i < Data.Count; i++)
        {
            CPluginData* data = Data[i];
            if (data->ThumbnailMasks.GetMasksString()[0] != 0 && // provides thumbnails
                !data->ThumbnailMasksDisabled)                   // not being unloaded/removed
            {
                thumbLoaderPlugins.Add(data);
                if (!thumbLoaderPlugins.IsGood())
                {
                    // thumbLoaderPlugins.ResetState();  // array state reset outside this method (used to detect errors)
                    break;
                }
            }
        }
    }
}

BOOL CPlugins::AddNamesToMenu(CMenuPopup* menu, DWORD firstID, int maxCount, BOOL configurableOnly)
{
    CALL_STACK_MESSAGE5("CPlugins::AddNamesToMenu(0x%p, %u, %d, %d)", menu, firstID, maxCount, configurableOnly);
    UpdatePluginsOrder(Configuration.KeepPluginsSorted);
    int count = min((int)Order.size(), maxCount);
    MENU_ITEM_INFO mii;
    mii.Mask = MENU_MASK_TYPE | MENU_MASK_ID | MENU_MASK_STRING | MENU_MASK_IMAGEINDEX;
    mii.Type = MENU_TYPE_STRING;
    int i;
    for (i = 0; i < count; i++)
    {
        int orderIndex = Order[i].Index;
        CPluginData* data = Data[orderIndex];
        if (!configurableOnly || data->SupportConfiguration)
        {
            mii.ID = firstID + orderIndex;

            const std::wstring pluginName = EscapeMenuAmpersands(data->Name);

            mii.String = const_cast<wchar_t*>(pluginName.c_str());
            mii.ImageIndex = (data->PluginIconIndex != -1) ? orderIndex : -1;
            menu->InsertItem(0xFFFFFFFF, TRUE, &mii);
        }
    }
    if (menu->GetItemCount() == 0)
    {
        mii.Mask = MENU_MASK_TYPE | MENU_MASK_STATE | MENU_MASK_STRING;
        mii.Type = MENU_TYPE_STRING;
        mii.State = MENU_STATE_GRAYED;
        mii.String = LoadStrW(configurableOnly ? IDS_EMPTYPLUGINSMENU2 : IDS_EMPTYPLUGINSMENU1);
        menu->InsertItem(0xFFFFFFFF, TRUE, &mii);
        return FALSE; // suppress hot key assignment
    }
    return TRUE; // we want hot keys for added items
}

BOOL CPlugins::AddItemsToChangeDrvMenu(CDrivesList* drvList, int& currentFSIndex,
                                       CPluginInterfaceForFSAbstract* ifaceForFS,
                                       BOOL getGrayIcons)
{
    CDriveData drv;
    drv.DriveType = drvtPluginCmd;
    drv.Param = 0;
    drv.Accessible = FALSE;
    drv.Shared = FALSE;
    drv.PluginFS = NULL; // just to be sure

    UpdatePluginsOrder(Configuration.KeepPluginsSorted);
    int i;
    for (i = 0; i < (int)Order.size(); i++)
    {
        int orderIndex = Order[i].Index;
        CPluginData* p = Data[orderIndex];
        if (p->SupportFS && !p->ChDrvMenuFSItemName.empty() && p->ChDrvMenuFSItemVisible)
        {
            drv.DriveText = DupStr(p->ChDrvMenuFSItemName.c_str());
            if (drv.DriveText == NULL)
                return FALSE;
            if (p->PluginIcons != NULL && p->ChDrvMenuFSItemIconIndex != -1)
            {
                drv.HIcon = p->PluginIcons->GetIcon(p->ChDrvMenuFSItemIconIndex, TRUE);
                if (getGrayIcons && p->PluginIconsGray != NULL)
                    drv.HGrayIcon = p->PluginIconsGray->GetIcon(p->ChDrvMenuFSItemIconIndex, TRUE);
                else
                    drv.HGrayIcon = NULL;
                drv.DestroyIcon = TRUE;
            }
            else
            {
                drv.HIcon = SalLoadIcon(HInstance, IDI_PLUGINFS, GetIconSizePx(ICONSIZE_16));
                drv.HGrayIcon = NULL;
                drv.DestroyIcon = TRUE;
            }
            drv.DLLName = p->DLLName.c_str();
            int index;
            drvList->AddDrive(drv, index);
            if (currentFSIndex == -1 && ifaceForFS != NULL &&
                p->GetPluginInterfaceForFS()->GetInterface() == ifaceForFS)
            {
                currentFSIndex = index;
            }
        }
    }
    return TRUE;
}

void CPlugins::OnPluginAbout(HWND hParent, int index)
{
    CPluginData* p = Get(index);
    if (p != NULL)
        p->About(hParent);
    else
        TRACE_E("Unexpected situation in CPlugins::OnPluginAbout.");
}

void CPlugins::OnPluginConfiguration(HWND hParent, int index)
{
    CPluginData* p = Get(index);
    if (p != NULL)
    {
        if (p->SupportConfiguration)
            p->Configuration(hParent);
    }
    else
        TRACE_E("Unexpected situation in CPlugins::OnPluginConfiguration.");
}

BOOL LoadFSNames(HKEY itemKey, std::vector<std::wstring>* fsNames)
{
    std::wstring value;
    if (GetStringValueW(itemKey, SALAMANDER_PLUGINS_FSNAME, value))
    {
        fsNames->clear();
        size_t start = 0;
        while (start < value.size())
        {
            const size_t end = value.find(L':', start);
            if (end == std::wstring::npos)
            {
                fsNames->push_back(value.substr(start));
                break;
            }
            if (end > start)
                fsNames->push_back(value.substr(start, end - start));
            start = end + 1;
        }
        return TRUE;
    }
    else
        return FALSE;
}

void SaveFSNames(HKEY itemKey, std::vector<std::wstring>* fsNames)
{
    // One REG_SZ holding the fs-names separated by ':'. Building it with a
    // std::wstring retires the fixed 1000-char buffer along with its truncation
    // branch and the byte-vs-character bookkeeping that branch had to get right.
    std::wstring buf;
    for (size_t i = 0; i < fsNames->size(); i++)
    {
        if (i != 0)
            buf.push_back(L':');
        buf += (*fsNames)[i];
    }
    SetValueW(itemKey, SALAMANDER_PLUGINS_FSNAME, REG_SZ, buf.c_str(), -1);
}

void CPlugins::Load(HWND parent, HKEY regKey)
{
    CALL_STACK_MESSAGE1("CPlugins::Load(,)");
    DestroyPluginRecords();
    DefaultConfiguration = FALSE;
    if (regKey != NULL)
    {
        std::wstring pluginsDir;
        GetPluginsDirectory(pluginsDir);

        HKEY itemKey;
        wchar_t buf[30];
        int i = 1;
        wcscpy_s(buf, L"1");
        BOOL view, edit, pack, unpack, config, loadsave, viewer, fs, loadOnStart, dynMenuExt;
        std::wstring name;
        std::wstring dllName;
        std::wstring version;
        std::wstring copyright;
        std::wstring extensions;
        std::wstring description;
        std::wstring regKeyName;
        std::vector<std::wstring> fsNames;
        std::wstring fsCmdName;
        std::wstring pluginHomePageURL;
        std::wstring thumbnailMasks;
        CIconList* pluginIcons;
        int pluginIconIndex;
        int pluginSubmenuIconIndex;
        BOOL showSubmenuPluginsBar;
        while (OpenKey(regKey, buf, itemKey))
        {
            BOOL err = TRUE;
            BOOL ok = FALSE;
            loadOnStart = FALSE;
            thumbnailMasks.clear();
            pluginHomePageURL.clear();
            pluginIcons = NULL;
            pluginIconIndex = -1;
            pluginSubmenuIconIndex = -1;
            showSubmenuPluginsBar = TRUE;
            if (Configuration.ConfigVersion < 7) // old version (functions stored separately as BOOLs)
            {
                ok = GetStringValueW(itemKey, SALAMANDER_PLUGINS_NAME, name) &&
                     GetStringValueW(itemKey, SALAMANDER_PLUGINS_DLLNAME, dllName) &&
                     GetStringValueW(itemKey, SALAMANDER_PLUGINS_VERSION, version) &&
                     GetStringValueW(itemKey, SALAMANDER_PLUGINS_COPYRIGHT, copyright) &&
                     GetStringValueW(itemKey, SALAMANDER_PLUGINS_EXTENSIONS, extensions) &&
                     GetStringValueW(itemKey, SALAMANDER_PLUGINS_DESCRIPTION, description) &&
                     GetStringValueW(itemKey, SALAMANDER_PLUGINS_REGKEYNAME, regKeyName) &&
                     LoadFSNames(itemKey, &fsNames) &&
                     GetValueW(itemKey, SALAMANDER_PLUGINS_PANELVIEW, REG_DWORD, &view, sizeof(DWORD)) &&
                     GetValueW(itemKey, SALAMANDER_PLUGINS_PANELEDIT, REG_DWORD, &edit, sizeof(DWORD)) &&
                     GetValueW(itemKey, SALAMANDER_PLUGINS_CUSTPACK, REG_DWORD, &pack, sizeof(DWORD)) &&
                     GetValueW(itemKey, SALAMANDER_PLUGINS_CUSTUNPACK, REG_DWORD, &unpack, sizeof(DWORD)) &&
                     GetValueW(itemKey, SALAMANDER_PLUGINS_CONFIG, REG_DWORD, &config, sizeof(DWORD)) &&
                     GetValueW(itemKey, SALAMANDER_PLUGINS_LOADSAVE, REG_DWORD, &loadsave, sizeof(DWORD)) &&
                     GetValueW(itemKey, SALAMANDER_PLUGINS_VIEWER, REG_DWORD, &viewer, sizeof(DWORD)) &&
                     GetValueW(itemKey, SALAMANDER_PLUGINS_FS, REG_DWORD, &fs, sizeof(DWORD));
                dynMenuExt = FALSE;
            }
            else // new version (fstores functions in a single DWORD using bit fields)
            {
                DWORD functions = 0;
                ok = GetStringValueW(itemKey, SALAMANDER_PLUGINS_NAME, name) &&
                     GetStringValueW(itemKey, SALAMANDER_PLUGINS_DLLNAME, dllName) &&
                     GetStringValueW(itemKey, SALAMANDER_PLUGINS_VERSION, version) &&
                     GetStringValueW(itemKey, SALAMANDER_PLUGINS_COPYRIGHT, copyright) &&
                     GetStringValueW(itemKey, SALAMANDER_PLUGINS_EXTENSIONS, extensions) &&
                     GetStringValueW(itemKey, SALAMANDER_PLUGINS_DESCRIPTION, description) &&
                     GetStringValueW(itemKey, SALAMANDER_PLUGINS_REGKEYNAME, regKeyName) &&
                     LoadFSNames(itemKey, &fsNames) &&
                     GetValueW(itemKey, SALAMANDER_PLUGINS_FUNCTIONS, REG_DWORD, &functions, sizeof(DWORD));

                view = (functions & FUNCTION_PANELARCHIVERVIEW) != 0;
                edit = (functions & FUNCTION_PANELARCHIVEREDIT) != 0;
                pack = (functions & FUNCTION_CUSTOMARCHIVERPACK) != 0;
                unpack = (functions & FUNCTION_CUSTOMARCHIVERUNPACK) != 0;
                config = (functions & FUNCTION_CONFIGURATION) != 0;
                loadsave = (functions & FUNCTION_LOADSAVECONFIGURATION) != 0;
                viewer = (functions & FUNCTION_VIEWER) != 0;
                fs = (functions & FUNCTION_FILESYSTEM) != 0;
                dynMenuExt = (functions & FUNCTION_DYNAMICMENUEXT) != 0;

                DWORD loadOnStartDWORD;
                if (GetValueW(itemKey, SALAMANDER_PLUGINS_LOADONSTART, REG_DWORD, &loadOnStartDWORD, sizeof(DWORD)))
                {
                    loadOnStart = loadOnStartDWORD != 0;
                }

                // these values don't have to be loaded (they may be missing in the configuration)
                GetStringValueW(itemKey, SALAMANDER_PLUGINS_HOMEPAGE, pluginHomePageURL);
                GetStringValueW(itemKey, SALAMANDER_PLUGINS_THUMBMASKS, thumbnailMasks);
                GetValueW(itemKey, SALAMANDER_PLUGINS_PLGICONINDEX, REG_DWORD, &pluginIconIndex, sizeof(DWORD));
                GetValueW(itemKey, SALAMANDER_PLUGINS_PLGSUBMENUICONINDEX, REG_DWORD, &pluginSubmenuIconIndex, sizeof(DWORD));
                if (!GetValueW(itemKey, SALAMANDER_PLUGINS_SUBMENUINPLUGINSBAR, REG_DWORD, &showSubmenuPluginsBar, sizeof(DWORD)))
                {
                    if (Configuration.ConfigVersion < 25)
                        showSubmenuPluginsBar = PluginVisibleInBar(dllName.c_str());
                }

                LoadIconList(itemKey, SALAMANDER_PLUGINS_PLGICONLIST, &pluginIcons);
            }
            if (ok)
            {
                std::wstring normalizedDLLName = dllName;
                if (dllName.length() > pluginsDir.length() &&
                    StrNICmpW(dllName.c_str(), pluginsDir.c_str(), static_cast<int>(pluginsDir.length())) == 0 &&
                    dllName[pluginsDir.length()] == L'\\')
                    normalizedDLLName.erase(0, pluginsDir.length() + 1);
                int dummyIndex;
                if (Plugins.FindDLL(normalizedDLLName.c_str(), dummyIndex))
                {
                    err = FALSE; // although it's an error, we try to recover
                }
                else
                {
                    if (AddPlugin(name.c_str(), normalizedDLLName.c_str(), view, edit, pack, unpack, config, loadsave, viewer, fs,
                                  dynMenuExt, version.c_str(), copyright.c_str(), description.c_str(), regKeyName.c_str(), extensions.c_str(), &fsNames,
                                  loadOnStart, pluginHomePageURL.empty() ? NULL : pluginHomePageURL.c_str()))
                    {
                        err = FALSE;
                        CPluginData* p = Get(Data.Count - 1);

                        if (p->PluginIcons != NULL)
                            delete p->PluginIcons; // just to be safe (the constructor currently creates an empty bitmap)
                        p->PluginIcons = pluginIcons;
                        if (p->PluginIconsGray != NULL)
                        {
                            delete p->PluginIconsGray; // just to be safe (the constructor currently creates an empty bitmap)
                            p->PluginIconsGray = NULL;
                        }
                        if (pluginIcons != NULL)
                        {
                            p->PluginIconsGray = new CIconList();
                            if (!p->PluginIconsGray->CreateAsCopy(pluginIcons, TRUE))
                            {
                                delete p->PluginIconsGray;
                                p->PluginIconsGray = NULL;
                            }
                        }

                        pluginIcons = NULL; // the bitmap no longer needs to be deallocated

                        // we assign the icons here because doing it in AddPlugin() makes no sense (values must be changed
                        // during the first plugin load and since we don’t have the bitmap with icons before that anyway)
                        p->PluginIconIndex = pluginIconIndex;
                        p->PluginSubmenuIconIndex = pluginSubmenuIconIndex;
                        p->ShowSubmenuInPluginsBar = showSubmenuPluginsBar;

                        if (!thumbnailMasks.empty())
                        {
                            p->ThumbnailMasks.SetMasksString(thumbnailMasks.c_str());
                            int err2;
                            if (!p->ThumbnailMasks.PrepareMasks(err2)) // error
                            {
                                p->ThumbnailMasks.SetMasksString(L"");
                            }
                        }

                        if (gRegistry->GetString(itemKey, SALAMANDER_PLUGINS_FSCMDNAME, fsCmdName).success)
                        {
                            p->ChDrvMenuFSItemName = fsCmdName;
                            if (!p->ChDrvMenuFSItemName.empty())
                            {
                                // ChDrvMenuFSItemIconIndex isn't stored when it is -1 (handles old configuration conversion as well)
                                if (!GetValueW(itemKey, SALAMANDER_PLUGINS_FSCMDICON, REG_DWORD,
                                              &(p->ChDrvMenuFSItemIconIndex), sizeof(DWORD)))
                                {
                                    p->ChDrvMenuFSItemIconIndex = -1;
                                }
                            }
                        }

                        if (!GetValueW(itemKey, SALAMANDER_PLUGINS_FSCMDVISIBLE, REG_DWORD, &p->ChDrvMenuFSItemVisible, sizeof(DWORD)))
                            p->ChDrvMenuFSItemVisible = TRUE;

                        if (!GetValueW(itemKey, SALAMANDER_PLUGINS_ISNETHOOD, REG_DWORD, &p->PluginIsNethood, sizeof(DWORD)))
                            p->PluginIsNethood = FALSE;

                        if (!GetValueW(itemKey, SALAMANDER_PLUGINS_USESPASSWDMAN, REG_DWORD, &p->PluginUsesPasswordManager, sizeof(DWORD)))
                            p->PluginUsesPasswordManager = FALSE;

                        HKEY menuKey;
                        if (p != NULL && OpenKeyW(itemKey, SALAMANDER_PLUGINS_MENU, menuKey))
                        {
                            HKEY menuItemKey;
                            wchar_t buf2[30];
                            int i2 = 1;
                            wcscpy_s(buf2, L"1");
                            while (OpenKey(menuKey, buf2, menuItemKey))
                            {
                                DWORD state, id, skillLevel, iconIndex, type, hotKey;
                                BOOL stateLoaded, idLoaded;
                                idLoaded = GetValueW(menuItemKey, SALAMANDER_PLUGINS_MENUITEMID, REG_DWORD, &id, sizeof(DWORD));
                                stateLoaded = GetValueW(menuItemKey, SALAMANDER_PLUGINS_MENUITEMSTATE, REG_DWORD, &state, sizeof(DWORD));

                                // SkillLevel is saved only if it differs from MENU_SKILLLEVEL_ALL
                                // saving registry space and ensures the conversion of old configurations
                                if (!GetValueW(menuItemKey, SALAMANDER_PLUGINS_MENUITEMSKILLLEVEL, REG_DWORD, &skillLevel, sizeof(DWORD)))
                                    skillLevel = MENU_SKILLLEVEL_ALL;

                                // IconIndex is stored only if it differs from -1 (no icon)
                                // saving registry space and ensures the conversion of old configurations;
                                // for dynamic menus the icon isn't saved, therefore its index isn't saved either
                                if (dynMenuExt ||
                                    !GetValueW(menuItemKey, SALAMANDER_PLUGINS_MENUITEMICONINDEX, REG_DWORD, &iconIndex, sizeof(DWORD)))
                                    iconIndex = -1;

                                // Type is stored only if it differs from pmitItemOrSeparator
                                // saving registry space and ensures the conversion of old configurations
                                if (!GetValueW(menuItemKey, SALAMANDER_PLUGINS_MENUITEMTYPE, REG_DWORD, &type, sizeof(DWORD)))
                                    type = pmitItemOrSeparator;

                                // HotKey is stored only if it differs from 0
                                // saving registry space and ensures the conversion of old configurations
                                if (!GetValueW(menuItemKey, SALAMANDER_PLUGINS_MENUITEMHOTKEY, REG_DWORD, &hotKey, sizeof(DWORD)))
                                    hotKey = 0;

                                std::wstring menuItemName;
                                if (GetStringValueW(menuItemKey, SALAMANDER_PLUGINS_MENUITEMNAME, menuItemName) &&
                                    stateLoaded && idLoaded &&
                                    (type == pmitItemOrSeparator || type == pmitStartSubmenu))
                                { // regular or start-submenu menu item
                                    p->AddMenuItem(iconIndex, menuItemName.c_str(), hotKey, id, state == -1, HIWORD(state), LOWORD(state),
                                                   skillLevel, (CPluginMenuItemType)type, false);
                                }
                                else // separator or end-submenu
                                {
                                    if (type == pmitItemOrSeparator)
                                    {
                                        p->AddMenuItem(-1, NULL, 0, idLoaded ? id : 0, stateLoaded && state == -1, 0, 0,
                                                       skillLevel, (CPluginMenuItemType)type, false);
                                    }
                                    else
                                    {
                                        p->AddMenuItem(-1, NULL, 0, 0, FALSE, 0, 0, MENU_SKILLLEVEL_ALL, pmitEndSubmenu, false);
                                    }
                                }

                                CloseKey(menuItemKey);
                                _itow_s(++i2, buf2, _countof(buf2), 10);
                            }
                            CloseKey(menuKey);
                        }
                        p->HotKeysEnsureIntegrity();
                    }
                }
            }
            CloseKey(itemKey);

            // release the bitmap if we didn't assign it
            if (pluginIcons != NULL)
                delete pluginIcons;

            if (err) // error, we can`t afford that ...
            {
                DestroyPluginRecords();
                break;
            }

            _itow_s(++i, buf, _countof(buf), 10);
        }
    }
    else // default values
    {
        if (!AddPlugin(L"ZIP", L"zip\\zip.dll",
                       TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, FALSE, FALSE, FALSE, L"1.32",
                       L"Copyright \u00A9 2000-2023 Open Salamander Authors",
                       L"ZIP archives support for Open Salamander.",
                       L"ZIP", L"zip;pk3;jar", NULL, FALSE, NULL) ||
            !AddPlugin(L"TAR", L"tar\\tar.dll",
                       TRUE, FALSE, FALSE, TRUE, FALSE, TRUE, TRUE, FALSE, FALSE, L"3.3",
                       L"Copyright \u00A9 1999-2023 Open Salamander Authors",
                       L"Unix archives readonly support for Open Salamander.",
                       L"TAR", L"tar;tgz;taz;tbz;gz;bz;bz2;z;rpm;cpio", NULL, FALSE, NULL) ||
            !AddPlugin(L"PAK", L"pak\\pak.dll",
                       TRUE, TRUE, TRUE, TRUE, FALSE, FALSE, FALSE, FALSE, FALSE, L"1.68",
                       L"Copyright \u00A9 1999-2023 Open Salamander Authors",
                       L"This plug-ing adds support for Quake PAK archives.",
                       L"PAK", L"pak", NULL, FALSE, NULL) ||
            !AddPlugin(L"Web Viewer", L"webviewer\\webviewer.dll",
                       FALSE, FALSE, FALSE, FALSE, FALSE, TRUE, TRUE, FALSE, FALSE,
                       L"1.1", L"Copyright \u00A9 1999-2023 Open Salamander Authors",
                       L"Web Viewer for Open Salamander.",
                       L"WEBVIEWER", L"", NULL, FALSE, NULL))
        {
            DestroyPluginRecords();
        }
        else
            DefaultConfiguration = TRUE;
    }
}

void CPlugins::LoadOrder(HWND parent, HKEY regKey)
{
    if (regKey != NULL)
    {
        std::wstring dllName;
        DWORD showInBar;
        HKEY itemKey;
        wchar_t buf[30];
        int i = 1;
        wcscpy_s(buf, L"1");
        while (OpenKey(regKey, buf, itemKey))
        {
            if (!GetValueW(itemKey, SALAMANDER_PLUGINSORDER_SHOW, REG_DWORD, &showInBar, sizeof(DWORD)))
                showInBar = TRUE;
            if (GetStringValueW(itemKey, SALAMANDER_PLUGINS_DLLNAME, dllName))
            {
                AddPluginToOrder(dllName.c_str(), showInBar);
            }
            _itow_s(++i, buf, _countof(buf), 10);
            CloseKey(itemKey);
        }
    }
}

void CPlugins::Save(HWND parent, HKEY regKey, HKEY regKeyConfig, HKEY regKeyOrder)
{
    CALL_STACK_MESSAGE1("CPlugins::Save(, ,)");
    if (regKey != NULL)
    {
        ClearKey(regKey);
        HKEY itemKey;
        wchar_t buf[30];
        int i;
        for (i = 0; i < Data.Count; i++)
        {
            _itow_s(i + 1, buf, _countof(buf), 10);
            if (CreateKey(regKey, buf, itemKey))
            {
                CPluginData* p = Data[i];

                SetValueW(itemKey, SALAMANDER_PLUGINS_NAME, REG_SZ, p->Name.c_str(), -1);
                SetValueW(itemKey, SALAMANDER_PLUGINS_DLLNAME, REG_SZ, p->DLLName.c_str(), -1);
                SetValueW(itemKey, SALAMANDER_PLUGINS_VERSION, REG_SZ, p->Version.c_str(), -1);
                SetValueW(itemKey, SALAMANDER_PLUGINS_COPYRIGHT, REG_SZ, p->Copyright.c_str(), -1);
                SetValueW(itemKey, SALAMANDER_PLUGINS_EXTENSIONS, REG_SZ, p->Extensions.c_str(), -1);
                SetValueW(itemKey, SALAMANDER_PLUGINS_DESCRIPTION, REG_SZ, p->Description.c_str(), -1);
                SetValueW(itemKey, SALAMANDER_PLUGINS_REGKEYNAME, REG_SZ, p->RegKeyName.c_str(), -1);
                SaveFSNames(itemKey, &p->FSNames);

                DWORD functions = 0;
                functions |= p->SupportPanelView ? FUNCTION_PANELARCHIVERVIEW : 0;
                functions |= p->SupportPanelEdit ? FUNCTION_PANELARCHIVEREDIT : 0;
                functions |= p->SupportCustomPack ? FUNCTION_CUSTOMARCHIVERPACK : 0;
                functions |= p->SupportCustomUnpack ? FUNCTION_CUSTOMARCHIVERUNPACK : 0;
                functions |= p->SupportConfiguration ? FUNCTION_CONFIGURATION : 0;
                functions |= p->SupportLoadSave ? FUNCTION_LOADSAVECONFIGURATION : 0;
                functions |= p->SupportViewer ? FUNCTION_VIEWER : 0;
                functions |= p->SupportFS ? FUNCTION_FILESYSTEM : 0;
                functions |= p->SupportDynMenuExt ? FUNCTION_DYNAMICMENUEXT : 0;

                SetValueW(itemKey, SALAMANDER_PLUGINS_FUNCTIONS, REG_DWORD, &functions, sizeof(DWORD));

                if (p->LoadOnStart) // will store only TRUE to save space in the registry
                {
                    DWORD loadOnStartDWORD = TRUE;
                    SetValueW(itemKey, SALAMANDER_PLUGINS_LOADONSTART, REG_DWORD, &loadOnStartDWORD, sizeof(DWORD));
                }

                if (!p->ChDrvMenuFSItemName.empty()) // we have an FS command for the change-drive menu
                {
                    SetValueW(itemKey, SALAMANDER_PLUGINS_FSCMDNAME, REG_SZ, p->ChDrvMenuFSItemName.c_str(), -1);

                    // ChDrvMenuFSItemIconIndex isn't saved when it is -1 (handles old configuration conversion)
                    if (p->ChDrvMenuFSItemIconIndex != -1)
                    {
                        SetValueW(itemKey, SALAMANDER_PLUGINS_FSCMDICON, REG_DWORD,
                                 &(p->ChDrvMenuFSItemIconIndex), sizeof(DWORD));
                    }
                }

                if (!p->ChDrvMenuFSItemVisible)
                    SetValueW(itemKey, SALAMANDER_PLUGINS_FSCMDVISIBLE, REG_DWORD, &p->ChDrvMenuFSItemVisible, sizeof(DWORD));

                if (p->PluginIsNethood)
                    SetValueW(itemKey, SALAMANDER_PLUGINS_ISNETHOOD, REG_DWORD, &p->PluginIsNethood, sizeof(DWORD));

                if (p->PluginUsesPasswordManager)
                    SetValueW(itemKey, SALAMANDER_PLUGINS_USESPASSWDMAN, REG_DWORD, &p->PluginUsesPasswordManager, sizeof(DWORD));

                if (!p->PluginHomePageURL.empty() && p->PluginHomePageURL.c_str()[0] != 0) // store it if is not an empty string
                {
                    SetValueW(itemKey, SALAMANDER_PLUGINS_HOMEPAGE, REG_SZ, p->PluginHomePageURL.c_str(), -1);
                }
                if (p->ThumbnailMasks.GetMasksString()[0] != 0) // store it if it is not an empty string
                {
                    SetValueW(itemKey, SALAMANDER_PLUGINS_THUMBMASKS, REG_SZ, p->ThumbnailMasks.GetMasksString(), -1);
                }
                if (p->PluginIcons != NULL) // store only if it exists
                {
                    sally::configuration::RegistryWriteMonitor::Require(
                        SaveIconList(itemKey, SALAMANDER_PLUGINS_PLGICONLIST, p->PluginIcons) != FALSE);
                }
                if (p->PluginIconIndex != -1) // store only if it is not -1
                {
                    SetValueW(itemKey, SALAMANDER_PLUGINS_PLGICONINDEX, REG_DWORD, &(p->PluginIconIndex), sizeof(DWORD));
                }
                if (p->PluginSubmenuIconIndex != -1) // store only if it is not -1
                {
                    SetValueW(itemKey, SALAMANDER_PLUGINS_PLGSUBMENUICONINDEX, REG_DWORD, &(p->PluginSubmenuIconIndex), sizeof(DWORD));
                }
                if (!p->ShowSubmenuInPluginsBar) // store only if it is not TRUE
                {
                    SetValueW(itemKey, SALAMANDER_PLUGINS_SUBMENUINPLUGINSBAR, REG_DWORD, &(p->ShowSubmenuInPluginsBar), sizeof(DWORD));
                }

                HKEY menuKey;
                if (p->MenuItems.Count > 0 && CreateKeyW(itemKey, SALAMANDER_PLUGINS_MENU, menuKey))
                { // store new values
                    HKEY menuItemKey;
                    wchar_t buf2[30];
                    int i2;
                    for (i2 = 0; i2 < p->MenuItems.Count; i2++)
                    {
                        _itow_s(i2 + 1, buf2, _countof(buf2), 10);
                        if (CreateKey(menuKey, buf2, menuItemKey))
                        {
                            CPluginMenuItem* item = p->MenuItems[i2];
                            if (!item->Name.empty() || item->StateMask == -1)
                            {                                                              // we store "state" only if it is an item or a separator with "call-get-state"
                                DWORD state = p->SupportDynMenuExt ? -1 : item->StateMask; // dynamic menu: this hack handles the situation when a plugin with a dynamic menu switches to a static one during loading and fails in the entry point (the dynamic menu contents remain and if it lacks call-get-state items, the menu might appear even without loading the plugin)
                                SetValueW(menuItemKey, SALAMANDER_PLUGINS_MENUITEMSTATE, REG_DWORD,
                                         &state, sizeof(DWORD));
                                SetValueW(menuItemKey, SALAMANDER_PLUGINS_MENUITEMID, REG_DWORD,
                                         &(item->ID), sizeof(DWORD));
                            }
                            if (!item->Name.empty()) // regular item - store the name
                                SetValueW(menuItemKey, SALAMANDER_PLUGINS_MENUITEMNAME, REG_SZ, item->Name.c_str(), -1);

                            // SkillLevel is saved only if it differs from MENU_SKILLLEVEL_ALL
                            // saving registry space and ensuring the conversion of old configurations
                            if (item->SkillLevel != MENU_SKILLLEVEL_ALL)
                            {
                                SetValueW(menuItemKey, SALAMANDER_PLUGINS_MENUITEMSKILLLEVEL, REG_DWORD,
                                         &(item->SkillLevel), sizeof(DWORD));
                            }

                            // IconIndex is stored only if it differs from -1 (no icon)
                            // saving registry space and ensuring the conversion of old configurations;
                            // for dynamic menus the icon is not stored, therefore we don’t save its index either
                            if (!p->SupportDynMenuExt && item->IconIndex != -1)
                            {
                                SetValueW(menuItemKey, SALAMANDER_PLUGINS_MENUITEMICONINDEX, REG_DWORD,
                                         &(item->IconIndex), sizeof(DWORD));
                            }

                            // Type is stored only when it differs from pmitItemOrSeparator
                            // saving registry space and ensuring the conversion of old configurations
                            if (item->Type != pmitItemOrSeparator)
                            {
                                DWORD type = item->Type;
                                SetValueW(menuItemKey, SALAMANDER_PLUGINS_MENUITEMTYPE, REG_DWORD, &type, sizeof(DWORD));
                            }

                            // HotKey is stored only when it differs from zero
                            // saving registry space and ensuring the conversion of old configurations
                            if (item->HotKey != 0)
                            {
                                DWORD hotKey = item->HotKey;
                                SetValueW(menuItemKey, SALAMANDER_PLUGINS_MENUITEMHOTKEY, REG_DWORD, &hotKey, sizeof(DWORD));
                            }

                            CloseKey(menuItemKey);
                        }
                    }
                    CloseKey(menuKey);
                }

                if (p->GetLoaded() && regKeyConfig != NULL)
                    p->Save(parent, regKeyConfig);

                CloseKey(itemKey);
            }
            else
                break;
        }
    }
    if (regKeyOrder != NULL)
    {
        ClearKey(regKeyOrder);
        HKEY itemKey;
        wchar_t buf[30];
        int i;
        for (i = 0; i < (int)Order.size(); i++)
        {
            _itow_s(i + 1, buf, _countof(buf), 10);
            if (CreateKey(regKeyOrder, buf, itemKey))
            {
                CPluginOrder* order = &Order[i];
                SetValueW(itemKey, SALAMANDER_PLUGINS_DLLNAME, REG_SZ, order->DLLName.c_str(), -1);
                CloseKey(itemKey);
            }
        }
    }
}

BOOL CPlugins::Remove(HWND parent, int index, BOOL canDelPluginRegKey)
{
    CALL_STACK_MESSAGE3("CPlugins::Remove(, %d, %d)", index, canDelPluginRegKey);
    if (index >= 0 && index < Data.Count)
    {
        const auto target = Data[index];
        const auto instance = target->ActionInstance;
        if (target->Remove(parent, index, canDelPluginRegKey))
        {
            for (int current = 0; current < Data.Count; ++current)
                if (Data[current]->ActionInstance == instance)
                {
                    DeletePluginRecord(current);
                    break;
                }
            // notify the main window that a plugin was removed
            MainWindow->OnPluginsStateChanged();
            return TRUE;
        }
    }
    return FALSE;
}

BOOL CPlugins::UnloadAll(HWND parent)
{
    CALL_STACK_MESSAGE1("CPlugins::UnloadAll()");
    const auto menuPublication = sally::commands::BatchPluginMenuActions();
    BOOL ret = TRUE;
    int i;
    for (i = 0; i < Data.Count; i++)
    {
        if (Data[i]->GetLoaded())
        {
            if (!Data[i]->Unload(parent, FALSE))
                ret = FALSE;
        }
    }
    return ret;
}

enum CPluginFunctionType
{
    pftPanelView,
    pftPanelEdit,
    pftCustomPack,
    pftCustomUnpack
};

BOOL IsArchiveIndexOK(int i, CPluginFunctionType type)
{
    if (i < 0)
    {
        CPluginData* p = Plugins.Get(-i - 1); // plugin index
        if (p != NULL)                        // plugin exists; check whether it has the requested function
        {
            return type == pftPanelView && p->SupportPanelView ||
                   type == pftPanelEdit && p->SupportPanelEdit ||
                   type == pftCustomPack && p->SupportCustomPack ||
                   type == pftCustomUnpack && p->SupportCustomUnpack;
        }
        else
            return FALSE;
    }
    else
        return i < ArchiverConfig.GetArchiversCount(); // external archiver index
}

int CPlugins::GetIndexJustForConnect(const CPluginData* plugin)
{
    if (plugin != NULL)
    {
        int i;
        for (i = 0; i < Data.Count; i++)
        {
            if (Data[i] == plugin)
                return i;
        }
    }
    return -1;
}

int CPlugins::GetIndex(const CPluginInterfaceAbstract* plugin)
{
    HANDLES(EnterCriticalSection(&DataCS));
    if (plugin != NULL)
    {
        int i;
        for (i = 0; i < Data.Count; i++)
        {
            if (Data[i]->GetPluginInterface()->Contains(plugin))
            {
                HANDLES(LeaveCriticalSection(&DataCS));
                return i;
            }
        }
    }
    HANDLES(LeaveCriticalSection(&DataCS));
    return -1;
}

CPluginData*
CPlugins::GetPluginData(const CPluginInterfaceForFSAbstract* plugin)
{
    if (plugin != NULL)
    {
        int i;
        for (i = 0; i < Data.Count; i++)
        {
            if (Data[i]->GetPluginInterfaceForFS()->Contains(plugin))
                return Data[i];
        }
    }
    return NULL;
}

CPluginData*
CPlugins::GetPluginData(const CPluginInterfaceAbstract* plugin, int* lastIndex)
{
    if (plugin != NULL)
    {
        if (lastIndex != NULL && *lastIndex >= 0 && *lastIndex < Data.Count &&
            Data[*lastIndex]->GetPluginInterface()->Contains(plugin))
        {
            return Data[*lastIndex];
        }
        for (int i = 0; i < Data.Count; i++)
        {
            if (Data[i]->GetPluginInterface()->Contains(plugin))
            {
                if (lastIndex != NULL)
                    *lastIndex = i;
                return Data[i];
            }
        }
    }
    if (lastIndex != NULL)
        *lastIndex = -1;
    return NULL;
}

CPluginData*
CPlugins::GetPluginData(const wchar_t* dllName)
{
    if (dllName != NULL)
    {
        int i;
        for (i = 0; i < Data.Count; i++)
        { // here we compare DLLName pointers (allocated only once -> uniquely identifies the plugin)
            if (Data[i]->DLLName == dllName)
                return Data[i];
        }
    }
    return NULL;
}

CPluginData*
CPlugins::GetPluginDataFromSuffix(const wchar_t* dllSuffix)
{
    CALL_STACK_MESSAGE2("CPlugins::GetPluginDataFromSuffix(%ls)", dllSuffix);
    if (dllSuffix != NULL)
    {
        std::wstring pluginsDirectory;
        const bool havePluginsDirectory = GetPluginsDirectory(pluginsDirectory);

        int sufLen = (int)wcslen(dllSuffix);
        int i;
        for (i = 0; i < Data.Count; i++)
        {
            CPluginData* data = Data[i];
            if (!havePluginsDirectory && !IsAbsolutePluginPath(data->DLLName))
                continue;
            const std::wstring fullDLLName = GetPluginFullPath(pluginsDirectory, data->DLLName);
            const int len = (int)fullDLLName.size();
            if (len >= sufLen && StrNICmpW(fullDLLName.c_str() + len - sufLen, dllSuffix, sufLen) == 0)
            {
                return data; // found
            }
        }
    }
    return NULL; // not found
}

void CPlugins::CheckData()
{
    CALL_STACK_MESSAGE1("CPlugins::CheckData()");
    if (!DefaultConfiguration) // not the default plugin configuration -> we remove all old ZIP+TAR+PAK
    {                          // and convert the old "external" type for "custom pack/unpack"
                               // and mark all data as new
                               // also clean up internal ones and convert external viewers
        int i;
        for (i = 0; i < PackerFormatConfig.GetFormatsCount(); i++)
        {
            if (PackerFormatConfig.GetOldType(i))
            {
                if (PackerFormatConfig.GetUsePacker(i) && PackerFormatConfig.GetPackerIndex(i) < 0 ||
                    PackerFormatConfig.GetUnpackerIndex(i) < 0)
                {
                    PackerFormatConfig.DeleteFormat(i--);
                }
                else
                    PackerFormatConfig.SetOldType(i, FALSE);
            }
        }

        for (i = 0; i < PackerConfig.GetPackersCount(); i++)
        {
            if (PackerConfig.GetPackerOldType(i))
            {
                if (PackerConfig.GetPackerType(i) != 1)
                    PackerConfig.DeletePacker(i--); // not external
                else
                {
                    PackerConfig.SetPackerType(i, CUSTOMPACKER_EXTERNAL);
                    PackerConfig.SetPackerOldType(i, FALSE);
                }
            }
        }

        for (i = 0; i < UnpackerConfig.GetUnpackersCount(); i++)
        {
            if (UnpackerConfig.GetUnpackerOldType(i))
            {
                if (UnpackerConfig.GetUnpackerType(i) != 1)
                    UnpackerConfig.DeleteUnpacker(i--); // not external
                else
                {
                    UnpackerConfig.SetUnpackerType(i, CUSTOMUNPACKER_EXTERNAL);
                    UnpackerConfig.SetUnpackerOldType(i, FALSE);
                }
            }
        }

        CViewerMasks* viewerMasks;
        MainWindow->EnterViewerMasksCS();
        int k;
        for (k = 0; k < 2; k++)
        {
            if (k == 0)
                viewerMasks = MainWindow->ViewerMasks;
            else
                viewerMasks = MainWindow->AltViewerMasks;
            for (i = 0; i < viewerMasks->Count; i++)
            {
                if (viewerMasks->At(i)->OldType)
                {
                    if (viewerMasks->At(i)->ViewerType != 2) // not external
                    {
                        if (viewerMasks->At(i)->ViewerType != 0) // not an internal hex/text viewer
                        {
                            viewerMasks->Delete(i--);
                        }
                        else
                        {
                            viewerMasks->At(i)->OldType = FALSE;
                            viewerMasks->At(i)->ViewerType = VIEWER_INTERNAL;
                        }
                    }
                    else
                    {
                        viewerMasks->At(i)->OldType = FALSE;
                        viewerMasks->At(i)->ViewerType = VIEWER_EXTERNAL;
                    }
                }
            }
        }
        MainWindow->MarkFileChoicesChanged();
        MainWindow->LeaveViewerMasksCS();
    }
    else // default configuration, convert old external+ZIP+TAR+PAK types for "custom pack/unpack"
    {    // and mark all data as new, also convert old types for "file viewer" and mark
        // the data as new

        // PackerFormatConfig.GetPackerIndex(i) remains -1 for ZIP, -2 for TAR, -3 for PAK
        // PackerFormatConfig.GetUnpackerIndex(i) remains -1 for ZIP, -2 for TAR, -3 for PAK
        int i;
        for (i = 0; i < PackerFormatConfig.GetFormatsCount(); i++)
        {
            if (PackerFormatConfig.GetOldType(i))
                PackerFormatConfig.SetOldType(i, FALSE);
        }

        // conversions for "custom pack"
        for (i = 0; i < PackerConfig.GetPackersCount(); i++)
        {
            if (PackerConfig.GetPackerOldType(i)) // convert old values
            {
                PackerConfig.SetPackerOldType(i, FALSE);
                switch (PackerConfig.GetPackerType(i))
                {
                case 0:
                    PackerConfig.SetPackerType(i, -1);
                    break; // ZIP
                case 1:
                    PackerConfig.SetPackerType(i, CUSTOMPACKER_EXTERNAL);
                    break; // external
                case 2:
                    PackerConfig.SetPackerType(i, -2);
                    break; // TAR
                case 3:
                    PackerConfig.SetPackerType(i, -3);
                    break; // PAK
                default:
                    PackerConfig.DeletePacker(i--);
                    break; // error
                }
            }
        }

        // conversions for "custom unpack"
        for (i = 0; i < UnpackerConfig.GetUnpackersCount(); i++)
        {
            if (UnpackerConfig.GetUnpackerOldType(i)) // convert old values
            {
                UnpackerConfig.SetUnpackerOldType(i, FALSE);
                switch (UnpackerConfig.GetUnpackerType(i))
                {
                case 0:
                    UnpackerConfig.SetUnpackerType(i, -1);
                    break; // ZIP
                case 1:
                    UnpackerConfig.SetUnpackerType(i, CUSTOMUNPACKER_EXTERNAL);
                    break; // external
                case 2:
                    UnpackerConfig.SetUnpackerType(i, -2);
                    break; // TAR
                case 3:
                    UnpackerConfig.SetUnpackerType(i, -3);
                    break; // PAK
                default:
                    UnpackerConfig.DeleteUnpacker(i--);
                    break; // error
                }
            }
        }

        CViewerMasks* viewerMasks;
        MainWindow->EnterViewerMasksCS();
        int k;
        for (k = 0; k < 2; k++)
        {
            if (k == 0)
                viewerMasks = MainWindow->ViewerMasks;
            else
                viewerMasks = MainWindow->AltViewerMasks;
            for (i = 0; i < viewerMasks->Count; i++)
            {
                if (viewerMasks->At(i)->OldType) // convert old values
                {
                    viewerMasks->At(i)->OldType = FALSE;
                    switch (viewerMasks->At(i)->ViewerType)
                    {
                    case 0:
                        viewerMasks->At(i)->ViewerType = VIEWER_INTERNAL;
                        break; // internal viewer
                    case 1:
                        viewerMasks->At(i)->ViewerType = -4;
                        break; // IE viewer
                    case 2:
                        viewerMasks->At(i)->ViewerType = VIEWER_EXTERNAL;
                        break; // external
                    default:
                        viewerMasks->Delete(i--);
                        break; // error
                    }
                }
            }
        }
        MainWindow->MarkFileChoicesChanged();
        MainWindow->LeaveViewerMasksCS();
    }

    // check the indices/types of archivers/plugins and delete invalid entries when needed
    int i;
    for (i = 0; i < PackerFormatConfig.GetFormatsCount(); i++)
    {
        if (PackerFormatConfig.GetUsePacker(i))
        {
            if (!IsArchiveIndexOK(PackerFormatConfig.GetPackerIndex(i), pftPanelEdit))
            {
                TRACE_EW(L"Invalid packer index in PackerFormatConfig, ext = " << PackerFormatConfig.GetExt(i)); // when importing configuration from version 2.0, this error is reported because UnCAB released with version 2.0 incorrectly claimed that it could pack archives; (which is nonsense, and this is where the error is corrected) — no further action needed...
                PackerFormatConfig.SetUsePacker(i, FALSE);                                                     // invalid packer index -> "packing is not supported"
            }
        }
        if (!IsArchiveIndexOK(PackerFormatConfig.GetUnpackerIndex(i), pftPanelView))
        {
            TRACE_EW(L"Invalid unpacker index in PackerFormatConfig, ext = " << PackerFormatConfig.GetExt(i));
            PackerFormatConfig.DeleteFormat(i--);
        }
    }
    PackerFormatConfig.BuildArray();

    for (i = 0; i < PackerConfig.GetPackersCount(); i++)
    {
        int t = PackerConfig.GetPackerType(i);
        if (t > 0 || t < 0 && !IsArchiveIndexOK(t, pftCustomPack))
        {
            TRACE_EW(L"Invalid packer type in PackerConfig, title = " << PackerConfig.GetPackerTitle(i));
            PackerConfig.DeletePacker(i--);
        }
    }

    for (i = 0; i < UnpackerConfig.GetUnpackersCount(); i++)
    {
        int t = UnpackerConfig.GetUnpackerType(i);
        if (t > 0 || t < 0 && !IsArchiveIndexOK(t, pftCustomUnpack))
        {
            TRACE_EW(L"Invalid unpacker type in UnpackerConfig, title = " << UnpackerConfig.GetUnpackerTitle(i));
            UnpackerConfig.DeleteUnpacker(i--);
        }
    }

    CViewerMasks* viewerMasks;
    MainWindow->EnterViewerMasksCS();
    int k;
    for (k = 0; k < 2; k++)
    {
        if (k == 0)
            viewerMasks = MainWindow->ViewerMasks;
        else
            viewerMasks = MainWindow->AltViewerMasks;
        for (i = 0; i < viewerMasks->Count; i++)
        {
            int t = viewerMasks->At(i)->ViewerType;
            if (t != VIEWER_EXTERNAL &&                 // not external
                t != VIEWER_INTERNAL &&                 // not internal
                (t > 0 || Plugins.Get(-t - 1) == NULL)) // not a plugin either
            {
                TRACE_EW(L"Invalid viewer-type in (Alt)ViewerMasks, masks = " << (viewerMasks->At(i)->Masks != NULL ? viewerMasks->At(i)->Masks->GetMasksString() : L"NULL"));
                viewerMasks->Delete(i--);
            }
        }
    }
    MainWindow->MarkFileChoicesChanged();
    MainWindow->LeaveViewerMasksCS();
}

BOOL CPlugins::AddPlugin(HWND parent, const wchar_t* fileName)
{
    CALL_STACK_MESSAGE2("CPlugins::AddPlugin(, %ls)", fileName);
    // A retired plugin left on disk is never registered (and so never loaded) again.
    if (fileName != NULL && sally::plugins_ver::IsRetiredPluginDll(fileName))
        return FALSE;
    static wchar_t emptyBuffer[] = L"";
    if (AddPlugin(emptyBuffer, fileName, FALSE, FALSE, FALSE, FALSE, FALSE, FALSE, FALSE, FALSE, FALSE,
                  emptyBuffer, emptyBuffer, emptyBuffer, emptyBuffer, emptyBuffer, NULL, FALSE, NULL))
    {
        LoadInfoBase |= LOADINFO_INSTALL;
        const auto added = Data[Data.Count - 1];
        const auto instance = added->ActionInstance;
        BOOL ret = added->InitDLL(parent);
        LoadInfoBase &= ~LOADINFO_INSTALL;

        if (!ret)
        {
            // An initialization callback may have removed/replaced records.
            // Roll back the exact owner, never whichever item is now last.
            for (int index = 0; index < Data.Count; ++index)
                if (Data[index]->ActionInstance == instance)
                {
                    DeletePluginRecord(index);
                    break;
                }
        }
        else
        {
            // notify the main window that a plugin was added
            MainWindow->OnPluginsStateChanged();
            return TRUE;
        }
    }
    return FALSE;
}

std::wstring CPlugins::GetUniqueRegKeyName(const wchar_t* regKeyName)
{
    CALL_STACK_MESSAGE2("CPlugins::GetUniqueRegKeyName(%ls)", regKeyName);
    const std::wstring baseName = regKeyName != NULL ? regKeyName : L"";
    std::wstring uniqueKeyName = baseName;
    int number = 2;
    if (!baseName.empty())
    {
        int i;
        for (i = 0; i < Data.Count; i++)
        {
            if (StrICmpW(uniqueKeyName.c_str(), Data[i]->RegKeyName.c_str()) == 0) // not unique
            {
                uniqueKeyName = baseName + L" (" + std::to_wstring(number++) + L")";
                i = -1; // compare again
            }
        }
    }
    return uniqueKeyName;
}

std::wstring CPlugins::GetUniqueFSName(const wchar_t* fsName,
                                       std::vector<std::wstring>* uniqueFSNames,
                                       std::vector<std::wstring>* oldFSNames)
{
    CALL_STACK_MESSAGE2("CPlugins::GetUniqueFSName(%ls, ,)", fsName);
    int number = 2;
    std::wstring baseName = fsName != NULL ? fsName : L"";
    if (baseName.length() < 2)
    {
        TRACE_EW(L"File system name is too short (" << baseName << L")");
        baseName = L"fs";
    }
    for (wchar_t& ch : baseName)
    {
        if ((ch < L'a' || ch > L'z') && (ch < L'A' || ch > L'Z') &&
            (ch < L'0' || ch > L'9') && ch != L'_' && ch != L'+' && ch != L'-')
        {
            TRACE_EW(L"File system name '" << baseName << L"' contains illegal character: '" << ch << L"'");
            ch = L'_';
        }
    }
    std::wstring uniqueFSName = baseName;

    BOOL oldFSNameUsed = FALSE;
    if (oldFSNames != NULL)
    {
        for (int i = 0; i < (int)oldFSNames->size(); i++)
        {
            const wchar_t* s = (*oldFSNames)[i].c_str();
            const size_t len = wcslen(s);
            if (len >= baseName.length() &&
                StrNICmpW(s, baseName.c_str(), static_cast<int>(baseName.length())) == 0)
            { // match except for a possible suffix; check if suffix is numeric (numbers are added when searching for a unique name)
                const wchar_t* num = s + baseName.length();
                while (*num != 0 && *num >= L'0' && *num <= L'9')
                    num++;
                if (*num == 0) // numeric suffix -> this old fs-name can be used for the sought fs-name
                {
                    uniqueFSName = s;
                    oldFSNameUsed = TRUE;
                    oldFSNames->erase(oldFSNames->begin() + i); // remove the used fs-name from the array
                    break;
                }
            }
        }
    }

    for (int i = 0; i < Data.Count; i++)
    {
        if (i == 0 && uniqueFSNames != NULL)
        {
            int j;
            for (j = 0; j < (int)uniqueFSNames->size(); j++)
            {
                if (StrICmpW(uniqueFSName.c_str(), (*uniqueFSNames)[j].c_str()) == 0) // not unique
                {
                    if (!oldFSNameUsed)
                        uniqueFSName = baseName + std::to_wstring(number++);
                    else                                                // old name is no longer unique, search for another unique name
                    {
                        oldFSNameUsed = FALSE;
                        uniqueFSName = baseName;
                    }
                    i = -1; // compare again
                    break;
                }
            }
            if (i == -1)
                continue;
        }

        CPluginData* plugin = Data[i];
        int j;
        for (j = 0; j < (int)plugin->FSNames.size(); j++)
        {
            if (StrICmpW(uniqueFSName.c_str(), plugin->FSNames[j].c_str()) == 0) // not unique
            {
                if (!oldFSNameUsed)
                    uniqueFSName = baseName + std::to_wstring(number++);
                else                                                // old name is no longer unique, search for another unique name
                {
                    oldFSNameUsed = FALSE;
                    uniqueFSName = baseName;
                }
                i = -1; // compare again
                break;
            }
        }
    }
    return uniqueFSName;
}

BOOL CPlugins::AddPlugin(const wchar_t* name, const wchar_t* dllName, BOOL supportPanelView,
                         BOOL supportPanelEdit, BOOL supportCustomPack, BOOL supportCustomUnpack,
                         BOOL supportConfiguration, BOOL supportLoadSave, BOOL supportViewer,
                         BOOL supportFS, BOOL supportDynMenuExt, const wchar_t* version,
                         const wchar_t* copyright, const wchar_t* description, const wchar_t* regKeyName,
                         const wchar_t* extensions, std::vector<std::wstring>* fsNames, BOOL loadOnStart,
                         const wchar_t* pluginHomePageURL)
{
    // %ls, not %s: CALL_STACK_MESSAGE's format is narrow by design (callstk is floor),
    // so a widened argument on %s is runtime garbage with no diagnostic. [P1.5c]
    CALL_STACK_MESSAGE19("CPlugins::AddPlugin(%ls, %ls, %d, %d, %d, %d, %d, %d, %d, %d, %d, %ls, %ls, %ls, %ls, %ls, , %d, %ls)",
                         name, dllName, supportPanelView, supportPanelEdit, supportCustomPack,
                         supportCustomUnpack, supportConfiguration, supportLoadSave, supportViewer,
                         supportFS, supportDynMenuExt, version, copyright, description, regKeyName, extensions,
                         loadOnStart, pluginHomePageURL);
    BOOL ret = FALSE;

    const std::wstring uniqueKeyName = supportLoadSave ? GetUniqueRegKeyName(regKeyName) : L"";
    std::vector<std::wstring>* uniqueFSNames = NULL;
    if (supportFS && fsNames != NULL)
    {
        uniqueFSNames = new std::vector<std::wstring>();
        if (uniqueFSNames != NULL)
        {
            int i;
            for (i = 0; i < (int)fsNames->size(); i++)
            {
                uniqueFSNames->push_back(GetUniqueFSName((*fsNames)[i].c_str(), uniqueFSNames, NULL));
            }
        }
        else
            TRACE_E(LOW_MEMORY);
    }

    if (!supportFS || fsNames == NULL || uniqueFSNames != NULL)
    {
        CPluginData* item = new CPluginData(name, dllName, supportPanelView,
                                            supportPanelEdit, supportCustomPack, supportCustomUnpack,
                                            supportConfiguration, supportLoadSave, supportViewer, supportFS,
                                            supportDynMenuExt, version, copyright, description,
                                            uniqueKeyName.c_str(), extensions, uniqueFSNames, loadOnStart,
                                            pluginHomePageURL);
        if (item != NULL)
        {
            HANDLES(EnterCriticalSection(&DataCS));
            Data.Add(item);
            HANDLES(LeaveCriticalSection(&DataCS));
            if (!Data.IsGood())
                Data.ResetState();
            else
            {
                ret = TRUE;
                item = NULL;
            }
        }
        if (item != NULL)
            DisposePluginRecord(item);
    }
    if (uniqueFSNames != NULL)
        delete uniqueFSNames;
    return ret;
}

void CPlugins::FindViewEdit(const wchar_t* extensions, int exclude, BOOL& viewFound, int& view,
                            BOOL& editFound, int& edit)
{
    CALL_STACK_MESSAGE3("CPlugins::FindViewEdit(%ls, %d, , , , )", extensions, exclude);
    viewFound = editFound = FALSE;
    const std::vector<std::wstring> extArray = SplitPluginExtensions(extensions);

    int i;
    for (i = 0; i < Data.Count; i++)
    {
        if (i == exclude)
            continue; // this index cannot be the result

        CPluginData* p = Data[i];
        const std::vector<std::wstring> pluginExtensions = SplitPluginExtensions(p->Extensions);
        for (const std::wstring& pluginExtension : pluginExtensions)
        {
            bool found = false;
            for (const std::wstring& extension : extArray)
            {
                if (StrICmpW(pluginExtension.c_str(), extension.c_str()) == 0) // the sets of extensions have a non-empty intersection
                {
                    if (p->SupportPanelView && !viewFound)
                    {
                        view = -i - 1;
                        viewFound = TRUE;
                    }
                    if (p->SupportPanelEdit && !editFound)
                    {
                        edit = -i - 1;
                        editFound = TRUE;
                    }
                    found = true;
                    break;
                }
            }
            if (found)
                break; // already found, no point in continuing with L'i'
        }
        if (viewFound && editFound)
            break;
    }

    if (!viewFound || !editFound)
    {
        // NOTE: if you change the order of external archivers, you must also update the order
        // in the externalArchivers array in CPlugins::FindViewEdit method
        struct
        {
            const wchar_t* ext;
            int index;
        } externalArchivers[] =
            {
                {L"J", 0},
                {L"RAR", 1},
                // {L"ARJ", 2},
                {L"LZH", 3},
                {L"UC2", 4},
                // {L"J", 5},
                // {L"RAR", 6},
                {L"ZIP", 7},
                {L"PK3", 7},
                {L"JAR", 7},
                // {L"ZIP;PK3;JAR", 8},
                {L"ARJ", 9},
                {L"ACE", 10},
                // {L"ACE", 11},
                {NULL, 0}};

        i = 0;
        while (externalArchivers[i].ext != NULL)
        {
            size_t j;
            for (j = 0; j < extArray.size(); j++)
            {
                if (StrICmpW(externalArchivers[i].ext, extArray[j].c_str()) == 0) // ext. archiver found
                {
                    if (!viewFound)
                    {
                        view = externalArchivers[i].index;
                        viewFound = TRUE;
                    }
                    if (!editFound)
                    {
                        edit = externalArchivers[i].index;
                        editFound = TRUE;
                    }
                    break;
                }
            }
            if (viewFound && editFound)
                break;
            i++;
        }
    }
}

BOOL CPlugins::FindDLL(const wchar_t* dllName, int& index)
{
    int i;
    for (i = 0; i < Data.Count; i++)
    {
        if (StrICmpW(Data[i]->DLLName.c_str(), dllName) == 0)
        {
            index = i;
            return TRUE;
        }
    }
    return FALSE;
}

int CPlugins::GetCustomPackerIndex(int count)
{
    CALL_STACK_MESSAGE2("CPlugins::GetCustomPackerIndex(%d)", count);
    if (count < 0)
        return -1;
    int i;
    for (i = 0; i < Data.Count; i++)
    {
        if (Data[i]->SupportCustomPack && count-- == 0)
            return i;
    }
    return -1;
}

int CPlugins::GetCustomPackerCount(int index)
{
    CALL_STACK_MESSAGE2("CPlugins::GetCustomPackerCount(%d)", index);
    if (index < 0 || index >= Data.Count)
        return -1;
    int count = 0;
    int i;
    for (i = 0; i < index; i++)
    {
        if (Data[i]->SupportCustomPack)
            count++;
    }
    return count;
}

int CPlugins::GetCustomUnpackerIndex(int count)
{
    CALL_STACK_MESSAGE2("CPlugins::GetCustomUnpackerIndex(%d)", count);
    if (count < 0)
        return -1;
    int i;
    for (i = 0; i < Data.Count; i++)
    {
        if (Data[i]->SupportCustomUnpack && count-- == 0)
            return i;
    }
    return -1;
}

int CPlugins::GetCustomUnpackerCount(int index)
{
    CALL_STACK_MESSAGE2("CPlugins::GetCustomUnpackerCount(%d)", index);
    if (index < 0 || index >= Data.Count)
        return -1;
    int count = 0;
    int i;
    for (i = 0; i < index; i++)
    {
        if (Data[i]->SupportCustomUnpack)
            count++;
    }
    return count;
}

int CPlugins::GetPanelViewIndex(int count)
{
    CALL_STACK_MESSAGE2("CPlugins::GetPanelViewIndex(%d)", count);
    if (count < 0)
        return -1;
    int i;
    for (i = 0; i < Data.Count; i++)
    {
        if (Data[i]->SupportPanelView && count-- == 0)
            return i;
    }
    return -1;
}

int CPlugins::GetPanelViewCount(int index)
{
    CALL_STACK_MESSAGE2("CPlugins::GetPanelViewCount(%d)", index);
    if (index < 0 || index >= Data.Count)
        return -1;
    int count = 0;
    int i;
    for (i = 0; i < index; i++)
    {
        if (Data[i]->SupportPanelView)
            count++;
    }
    return count;
}

int CPlugins::GetPanelEditIndex(int count)
{
    CALL_STACK_MESSAGE2("CPlugins::GetPanelEditIndex(%d)", count);
    if (count < 0)
        return -1;
    int i;
    for (i = 0; i < Data.Count; i++)
    {
        if (Data[i]->SupportPanelEdit && count-- == 0)
            return i;
    }
    return -1;
}

int CPlugins::GetPanelEditCount(int index)
{
    CALL_STACK_MESSAGE2("CPlugins::GetPanelEditCount(%d)", index);
    if (index < 0 || index >= Data.Count)
        return -1;
    int count = 0;
    int i;
    for (i = 0; i < index; i++)
    {
        if (Data[i]->SupportPanelEdit)
            count++;
    }
    return count;
}

int CPlugins::GetViewerIndex(int count)
{
    CALL_STACK_MESSAGE2("CPlugins::GetViewerIndex(%d)", count);
    if (count < 0)
        return -1;
    int i;
    for (i = 0; i < Data.Count; i++)
    {
        if (Data[i]->SupportViewer && count-- == 0)
            return i;
    }
    return -1;
}

int CPlugins::GetViewerCount(int index)
{
    CALL_STACK_MESSAGE2("CPlugins::GetViewerCount(%d)", index);
    if (index < 0 || index >= Data.Count)
        return -1;
    int count = 0;
    int i;
    for (i = 0; i < index; i++)
    {
        if (Data[i]->SupportViewer)
            count++;
    }
    return count;
}

// helper function for CPlugins::AutoInstallStdPluginsDir
void SearchForPlugins(const std::wstring& directory, std::vector<std::wstring>& foundFiles)
{
    // data.cFileName arrives WIDE from FindFirstFileW. This used to narrow it
    // through WideCharToMultiByte, build a narrow path, then AnsiToWide it back to call the wide
    // API - a full round trip through the code page for a name that was already correct.
    const std::wstring searchMask = directory + L"\\*";
    // SalFindFirstFileHW accepts a UTF-16 path and returns WIN32_FIND_DATAW.
    WIN32_FIND_DATAW data;
    HANDLE find = SalFindFirstFileHW(searchMask.c_str(), &data);
    if (find != INVALID_HANDLE_VALUE)
    {
        do
        {
            if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) // it's a file
            {
                const wchar_t* str = wcsrchr(data.cFileName, L'.');
                if (str != NULL && StrICmpW(str, L".dll") == 0)
                { // DLL extension, check if it exports SalamanderPluginEntry
                    const std::wstring file = directory + L"\\" + data.cFileName;
                    if (!DllExportsSalamanderEntry(file.c_str()))
                    {
                        TRACE_IW(L"SearchForPlugins: skipping non-plugin DLL: " << file);
                        continue;
                    }
                    foundFiles.push_back(file);
                }
            }
            else // it's a directory
            {
                if (data.cFileName[0] != 0 && wcscmp(data.cFileName, L".") != 0 &&
                    wcscmp(data.cFileName, L"..") != 0)
                { // not "." or "..", search the subdirectory...
                    SearchForPlugins(directory + L"\\" + data.cFileName, foundFiles);
                }
            }
        } while (SalLPFindNextFile(find, &data));
        SalLPFindClose(find);
    }
}

BOOL SearchForAddedPlugins(const std::wstring& pluginsDirectory,
                           std::vector<std::wstring>& foundFiles)
{ // returns TRUE if plugins from 'foundFiles' should be installed and all plugins loaded
    const std::wstring pluginsVerPath = pluginsDirectory + L"\\plugins.ver";
    HANDLE file = gFileSystem->CreateFile(pluginsVerPath.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                                          FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    HANDLES_ADD_EX(__otQuiet, file != INVALID_HANDLE_VALUE, __htFile, __hoCreateFile, file, GetLastError(), TRUE);
    if (file != INVALID_HANDLE_VALUE)
    {
        // CMake writes plugins.ver as UTF-8. Keep it byte-owned until each complete path field
        // reaches the one strict catalog decoder below.
        std::string contents;
        char chunk[4096];
        for (;;)
        {
            DWORD read = 0;
            if (!gFileSystem->ReadFromHandle(file, chunk, sizeof(chunk), &read).success)
            {
                HANDLES_REMOVE(file, __htFile, "IFileSystem::CloseHandle");
                gFileSystem->CloseFileHandle(file);
                return FALSE;
            }
            if (read == 0)
                break;
            contents.append(chunk, read);
        }
        HANDLES_REMOVE(file, __htFile, "IFileSystem::CloseHandle");
        gFileSystem->CloseFileHandle(file);

        BOOL isPluginVerNew = FALSE;
        int lastPluginVer = 0;
        bool firstRow = true;
        size_t cursor = 0;
        while (cursor < contents.size())
        {
            while (cursor < contents.size() &&
                   (contents[cursor] == '\r' || contents[cursor] == '\n'))
                ++cursor;
            const size_t start = cursor;
            while (cursor < contents.size() &&
                   contents[cursor] != '\r' && contents[cursor] != '\n')
                ++cursor;
            if (start < cursor)
            {
                const std::string row = contents.substr(start, cursor - start);
                const size_t separator = row.find(':');
                const int ver = atoi(row.substr(0, separator).c_str());
                const std::string nameBytes = separator != std::string::npos && separator + 1 < row.size()
                                                  ? row.substr(separator + 1)
                                                  : std::string();
                std::wstring name;
                if (!nameBytes.empty() && !sally::plugin_catalog::DecodePath(nameBytes, name))
                    name.clear();

                // (ver + name) - contents of the currently read line
                if (firstRow) // first line of the file
                {
                    firstRow = FALSE;
                    if (ver <= Configuration.LastPluginVer)
                        break; // we already processed this plugins.ver
                    else       // newer version, we must process the whole file
                    {
                        lastPluginVer = Configuration.LastPluginVer;
                        Configuration.LastPluginVer = ver; // remember the number of this plugins.ver file
                        isPluginVerNew = TRUE;             // at minimum, we will need to load all plugins
                    }
                }
                else // other lines of the file
                {
                    // newly listed, and not removed by the user
                    if (sally::plugins_ver::ShouldOffer(ver, lastPluginVer, name,
                                                        Configuration.RemovedBundledPlugins))
                    {
                        name = GetPluginFullPath(pluginsDirectory, name);
                        DWORD attrs = gFileSystem->GetFileAttributes(name.c_str());
                        if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0)
                        { // the name exists and it's a file
                            foundFiles.push_back(name);
                        }
                    }
                }
            }
        }
        return isPluginVerNew;
    }
    else
    {
        TRACE_I("Unable to open file plugins.ver");
        return FALSE; // nothing new
    }
}

BOOL CPlugins::ReadPluginsVer(HWND parent, BOOL importFromOldConfig)
{
    CALL_STACK_MESSAGE2("CPlugins::ReadPluginsVer(, %d)", importFromOldConfig);

    BOOL ret = FALSE;

    std::wstring pluginsDirectory;
    if (!GetPluginsDirectory(pluginsDirectory))
    {
        TRACE_E("Unexpected situation in CPlugins::ReadPluginsVer().");
        return ret; // should not happen
    }

    LoadInfoBase |= LOADINFO_NEWPLUGINSVER;

    // we will search for added plugins listed in the plugins.ver file
    std::vector<std::wstring> foundFiles;
    if (SearchForAddedPlugins(pluginsDirectory, foundFiles))
    {
        ret = TRUE;
        // first uninstall plugins that no longer have a .dll file (are no longer supported)
        RemoveNoLongerExistingPlugins(!importFromOldConfig); // we must not delete the plugin key from the registry when importing from a previous Salamander version

        CWaitWindow analysing(parent, 0, FALSE, ooStatic, TRUE);
        std::wstring textProgress = FormatStrW(L"%s\n%s", LoadStrW(IDS_AUTOINSTALLPLUGINS), LoadStrW(IDS_AUTOINSTALLPLUGINS_INIT));
        analysing.SetText(textProgress.c_str());
        analysing.Create();

        // for progress compute the number of existing plugins that will be loaded later
        int toLoadCount = GetNumOfPluginsToLoad();

        // set the total progress
        analysing.SetProgressMax((int)foundFiles.size() + toLoadCount);
        int progress = 0;

        for (const std::wstring& file : foundFiles)
        {
            const std::wstring directoryPrefix = pluginsDirectory + L"\\";
            const std::wstring pluginName = file.size() > directoryPrefix.size() &&
                                                    StrNICmpW(file.c_str(), directoryPrefix.c_str(), (int)directoryPrefix.size()) == 0
                                                ? file.substr(directoryPrefix.size())
                                                : file;
            int index;
            if (!Plugins.FindDLL(pluginName.c_str(), index))
            {
                textProgress = FormatStrW(L"%s\n%s", LoadStrW(IDS_AUTOINSTALLPLUGINS), pluginName.c_str());
                analysing.SetText(textProgress.c_str());

                Plugins.AddPlugin(parent, pluginName.c_str()); // whatever we add will already be loaded (loading verifies it is a plugin)
            }
            analysing.SetProgressPos(++progress);
        }

        // load all plugins so they can restore their data in Salamander...
        for (int i = 0; i < Data.Count; i++)
        {
            if (!Data[i]->GetLoaded())
            {
                textProgress = FormatStrW(L"%s\n%s", LoadStrW(IDS_AUTOINSTALLPLUGINS), Data[i]->DLLName.c_str());
                analysing.SetText(textProgress.c_str());

                Data[i]->InitDLL(parent, TRUE, FALSE); // suppress the excessive repeated blinking of the cursor

                UpdateWindow(MainWindow->HWindow); // let windows redraw after message boxes
                analysing.SetProgressPos(++progress);
            }
        }

        DestroyWindow(analysing.HWindow);
    }

    LoadInfoBase &= ~LOADINFO_NEWPLUGINSVER;

    return ret;
}

void CPlugins::ClearHistory(HWND parent)
{
    CALL_STACK_MESSAGE1("CPlugins::ClearHistory()");

    // load all plugins and call their ClearHistory method;
    // keep them loaded so that even with "save on exit" turned off the cleaning can be done
    // Save configuration -> cleanup in Registry; during loading we will report errors so the
    // user knows about potential problems while clearing plugin history
    int i;
    for (i = 0; i < Data.Count; i++)
    {
        Data[i]->ClearHistory(parent);
    }
}

BOOL CPlugins::TestAll(HWND parent)
{
    CALL_STACK_MESSAGE1("CPlugins::TestAll()");

    BOOL ret = FALSE;
    BOOL err = FALSE;

    CWaitWindow analysing(parent, 0, FALSE, ooStatic, TRUE);
    std::wstring textProgress = FormatStrW(L"%s\n", LoadStrW(IDS_LOADINGPLUGINS));
    analysing.SetText(textProgress.c_str());
    analysing.Create();

    // for progress compute the number of plugins that will be loaded
    int toLoadCount = GetNumOfPluginsToLoad();
    analysing.SetProgressMax(toLoadCount);

    int progress = 0;
    for (int i = 0; i < Data.Count; i++)
    {
        BOOL wasLoaded = Data[i]->GetLoaded();
        if (!wasLoaded)
        {
            textProgress = FormatStrW(L"%s\n%s", LoadStrW(IDS_LOADINGPLUGINS), Data[i]->DLLName.c_str());
            analysing.SetText(textProgress.c_str());
        }
        if (!Data[i]->InitDLL(parent, FALSE, FALSE))
            err = TRUE;
        else
        {
            if (!wasLoaded)
            {
                ret = TRUE;
                UpdateWindow(MainWindow->HWindow); // let windows redraw after message boxes
                analysing.SetProgressPos(++progress);
            }
        }
    }

    DestroyWindow(analysing.HWindow);

    if (!err)
    {
        gPrompter->ShowInfo(LoadStrW(IDS_INFOTITLE), LoadStrW(IDS_PLUGINTESTALLOK));
    }
    return ret;
}

void CPlugins::LoadAll(HWND parent)
{
    CALL_STACK_MESSAGE1("CPlugins::LoadAll()");

    // for progress compute the number of plugins that will be loaded
    int toLoadCount = GetNumOfPluginsToLoad();
    if (toLoadCount > 0)
    {
        CWaitWindow analysing(parent, 0, FALSE, ooStatic, TRUE);
        std::wstring textProgress = FormatStrW(L"%s\n", LoadStrW(IDS_LOADINGPLUGINS));
        analysing.SetText(textProgress.c_str());
        analysing.Create();

        analysing.SetProgressMax(toLoadCount);

        int progress = 0;
        for (int i = 0; i < Data.Count; i++)
        {
            if (!Data[i]->GetLoaded())
            {
                textProgress = FormatStrW(L"%s\n%s", LoadStrW(IDS_LOADINGPLUGINS), Data[i]->DLLName.c_str());
                analysing.SetText(textProgress.c_str());

                Data[i]->InitDLL(parent, TRUE);

                UpdateWindow(MainWindow->HWindow); // let windows redraw after message boxes
                analysing.SetProgressPos(++progress);
            }
        }

        DestroyWindow(analysing.HWindow);
    }
}

void CPlugins::HandleLoadOnStartFlag(HWND parent)
{
    CALL_STACK_MESSAGE1("CPlugins::HandleLoadOnStartFlag()");

    LoadInfoBase |= LOADINFO_LOADONSTART;

    // load all plugins with the load-on-start flag...
    int i;
    for (i = 0; i < Data.Count; i++)
    {
        if (!Data[i]->GetLoaded() && Data[i]->LoadOnStart)
        {
            Data[i]->InitDLL(parent, TRUE);
        }
    }

    LoadInfoBase &= ~LOADINFO_LOADONSTART;
}

bool CPlugins::PostServiceRequest(std::shared_ptr<sally::commands::PluginServiceQueue> queue,
    std::uint64_t instance, std::shared_ptr<sally::commands::PluginActionLifetime> lifetime, int command, bool immediate, std::shared_ptr<const sally::commands::Origin> origin,
    std::uint64_t expectedConnection, std::uint64_t expectedGeneration)
{
    // Both owners are copied on entry. Forced shutdown may retain the SDK owner
    // while the global plugin registry is already being destroyed.
    if (!lifetime || !queue) return false;
    using Life = sally::commands::PluginActionLifetime;
    const auto identity = lifetime->Read();
    if (identity.Status != Life::Phase::Serving ||
        (expectedConnection && (identity.Connection != expectedConnection || identity.Generation != expectedGeneration))) return false;
    try
    {
        const auto post = queue->Prepare({instance, identity.Connection, identity.Generation, command, immediate, std::move(origin)});
        if (!post) return false;
        // Close the prepare/quiesce race without locking lifetime across a post.
        const auto current = lifetime->Read();
        if (current.Status != Life::Phase::Serving || current.Connection != identity.Connection ||
            current.Generation != identity.Generation ||
            !PostMessageW(reinterpret_cast<HWND>(post->Destination),
                immediate ? WM_USER_POSTMENUEXTCMD : WM_USER_POSTCMDORUNLOADPLUGIN, post->Ticket, 0))
        {
            queue->Cancel(post->Ticket);
            return false;
        }
        return true;
    }
    catch (...)
    {
        TRACE_E("Unable to queue SDK plugin service request.");
        return false;
    }
}

CPluginData* CPlugins::TakeServiceRequest(std::uintptr_t ticket, HWND destination, bool immediate,
    sally::commands::PluginServiceQueue::Request& request, sally::commands::PluginActionLifetime::Lease& lease)
{
    const auto pending = ServiceQueue.Take(ticket, reinterpret_cast<std::uintptr_t>(destination), immediate);
    if (!pending) return nullptr;
    for (int i = 0; i < Data.Count; ++i)
    {
        const auto owner = Data[i];
        if (owner->ActionInstance != pending->Instance || !owner->GetLoaded()) continue;
        lease = owner->ActionLifetime->Acquire(GetCurrentThreadId(), pending->Connection, pending->Generation);
        if (!lease) return nullptr;
        request = *pending;
        return owner;
    }
    return nullptr;
}

void CPlugins::GetCmdAndUnloadMarkedPlugins(HWND parent, int* cmd, CPluginData** data,
    std::shared_ptr<const sally::commands::Origin>* origin)
{
    CALL_STACK_MESSAGE1("CPlugins::GetCmdAndUnloadMarkedPlugins(, ,)");

    // rebuild the menu and unload all plugins that requested it...
    BeginStopRefresh();
    int i;
    for (i = 0; i < Data.Count; i++)
    {
        CPluginData* p = Data[i];
        if (!p->ValidateServiceRequests()) continue;
        if (p->ShouldRebuildMenu)
        {
            p->ShouldRebuildMenu = FALSE;
            if (p->GetLoaded()) // if the user manually unloaded the plugin in the meantime, discard the rebuild request
            {
                if (p->SupportDynMenuExt)
                {
                    p->BuildMenu(parent, TRUE);
                    p->ReleasePluginDynMenuIcons(); // nobody needs this object (everything will be retrieved again when the menu shows next time)
                }
                else
                    TRACE_I("CSalamanderGeneral::GetCmdAndUnloadMarkedPlugins(): call ignored because plugin has not dynamic menu (see FUNCTION_DYNAMICMENUEXT)");
            }
        }
        if (!p->ValidateServiceRequests()) continue;
        if (p->ShouldUnload && (p->Commands.empty() || p->Commands.front().Command == -1)) // no commands requested or an error occurred
        {
            p->ShouldUnload = FALSE;
            if (p->GetLoaded())
                p->Unload(parent, FALSE); // save-config without asking + unload
        }
    }
    EndStopRefresh();

    // find the first Salamander/menu command requested by plugins
    if (origin) origin->reset();
    *cmd = -1;    // -1 == "not found"
    *data = NULL; // NULL == "not found"
    for (i = 0; i < Data.Count; i++)
    {
        CPluginData* p = Data[i];
        if (p->ValidateServiceRequests() && !p->Commands.empty())
        {
            *cmd = p->Commands.front().Command;
            if (origin) *origin = std::move(p->Commands.front().MainOrigin);
            p->Commands.pop_front();
            *data = p;
            break; // let the command execute
        }
    }
}

void CPlugins::OpenPackOrUnpackDlgForMarkedPlugins(CPluginData** data, int* pluginIndex)
{
    CALL_STACK_MESSAGE1("CPlugins::OpenPackOrUnpackDlgForMarkedPlugins()");

    int i;
    for (i = 0; i < Data.Count; i++)
    {
        CPluginData* p = Data[i];
        if (p->OpenPackDlg || p->OpenUnpackDlg)
        {
            *pluginIndex = i;
            *data = p;
            return;
        }
    }
    *pluginIndex = -1;
    *data = NULL; // not found
}

void CPlugins::RemoveNoLongerExistingPlugins(BOOL canDelPluginRegKey, BOOL loadAllPlugins,
                                             wchar_t* notLoadedPluginNames, int notLoadedPluginNamesSize,
                                             int maxNotLoadedPluginNames, int* numOfSkippedNotLoadedPluginNames,
                                             HWND parent)
{
    std::wstring pluginsDirectory;
    if (!GetPluginsDirectory(pluginsDirectory))
    {
        TRACE_E("Unexpected situation in CPlugins::RemoveNoLongerExistingPlugins().");
        return; // should not happen
    }

    if (notLoadedPluginNames != NULL && notLoadedPluginNamesSize > 0)
        *notLoadedPluginNames = 0;
    if (numOfSkippedNotLoadedPluginNames != NULL)
        *numOfSkippedNotLoadedPluginNames = 0;

    CWaitWindow analysing(parent, 0, FALSE, ooStatic, TRUE);
    std::wstring textProgress;
    if (loadAllPlugins)
    {
        textProgress = FormatStrW(L"%s\n%s", LoadStrW(IDS_AUTOINSTALLPLUGINS), LoadStrW(IDS_AUTOINSTALLPLUGINS_INIT));
        analysing.SetText(textProgress.c_str());
        analysing.Create();
    }

    // uninstall plugins that no longer have a .dll file (they are no longer supported)
    int numOfNotLoaded = 0;
    int i;
    for (i = 0; i < Data.Count; i++)
    {
        if (!Data[i]->GetLoaded()) // applies only to unloaded plugins
        {
            const std::wstring fullName = GetPluginFullPath(pluginsDirectory, Data[i]->DLLName);

            // DLLName is wide; the old AnsiToWide() here was a round trip
            // over a name that had never been narrow.
            DWORD attr = gFileSystem->GetFileAttributes(fullName.c_str());
            DWORD err = GetLastError();
            if (attr == INVALID_FILE_ATTRIBUTES &&
                (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND || err == ERROR_BAD_PATHNAME))
            {
                std::wstring pluginName;
                if (notLoadedPluginNames != NULL && !Data[i]->RegKeyName.empty())
                    pluginName = Data[i]->Name; // if it has a registry key, store its name
                if (Remove(parent, i, canDelPluginRegKey))
                {
                    i--;
                    if (!pluginName.empty())
                    {
                        numOfNotLoaded++;
                        if (numOfNotLoaded <= maxNotLoadedPluginNames &&
                            (int)wcslen(notLoadedPluginNames) + 2 /*", "*/ + (int)pluginName.size() + 1 /*null*/ <= notLoadedPluginNamesSize)
                        {
                            if (*notLoadedPluginNames != 0)
                                wcscat(notLoadedPluginNames, L", ");
                            wcscat(notLoadedPluginNames, pluginName.c_str());
                        }
                        else
                        {
                            if (numOfSkippedNotLoadedPluginNames != NULL)
                                (*numOfSkippedNotLoadedPluginNames)++;
                        }
                    }
                }
            }
        }
    }

    if (loadAllPlugins) // load all plugins; we care which ones fail to load (their configuration won't transfer from the old version)
    {
        LoadInfoBase |= LOADINFO_NEWSALAMANDERVER;

        // for progress compute the number of plugins that will be loaded
        int toLoadCount = GetNumOfPluginsToLoad();
        analysing.SetProgressMax(toLoadCount);

        int progress = 0;
        for (i = 0; i < Data.Count; i++)
        {
            if (!Data[i]->GetLoaded())
            {
                textProgress = FormatStrW(L"%s\n%s", LoadStrW(IDS_AUTOINSTALLPLUGINS), Data[i]->DLLName.c_str());
                analysing.SetText(textProgress.c_str());

                if (!Data[i]->InitDLL(parent, TRUE, FALSE)) // suppress the excessive repeated blinking of the cursor
                {
                    if (notLoadedPluginNames != NULL && !Data[i]->RegKeyName.empty())
                    { // if it has a registry key, store its name
                        numOfNotLoaded++;
                        if (numOfNotLoaded <= maxNotLoadedPluginNames &&
                            (int)wcslen(notLoadedPluginNames) + 2 /*", "*/ + (int)Data[i]->Name.size() + 1 /*null*/ <= notLoadedPluginNamesSize)
                        {
                            if (*notLoadedPluginNames != 0)
                                wcscat(notLoadedPluginNames, L", ");
                            wcscat(notLoadedPluginNames, Data[i]->Name.c_str());
                        }
                        else
                        {
                            if (numOfSkippedNotLoadedPluginNames != NULL)
                                (*numOfSkippedNotLoadedPluginNames)++;
                        }
                    }
                }

                UpdateWindow(MainWindow->HWindow); // let windows redraw after message boxes
                analysing.SetProgressPos(++progress);
            }
        }

        LoadInfoBase &= ~LOADINFO_NEWSALAMANDERVER;

        DestroyWindow(analysing.HWindow);
    }
}

void CPlugins::AutoInstallStdPluginsDir(HWND parent)
{
    CALL_STACK_MESSAGE1("CPlugins::AutoInstallStdPluginsDir()");

    std::wstring pluginsDirectory;
    if (!GetPluginsDirectory(pluginsDirectory))
    {
        TRACE_E("Unexpected situation in CPlugins::AutoInstallStdPluginsDir().");
        return; // should not happen
    }

    CWaitWindow analysing(parent, 0, FALSE, ooStatic, TRUE);
    std::wstring textProgress = FormatStrW(L"%s\n%s", LoadStrW(IDS_AUTOINSTALLPLUGINS), LoadStrW(IDS_AUTOINSTALLPLUGINS_INIT));
    analysing.SetText(textProgress.c_str());
    analysing.Create();

    // first uninstall plugins that no longer have a .dll file (are no longer supported)
    RemoveNoLongerExistingPlugins(FALSE); // we must not delete the plugin key from the registry when importing from a previous Salamander version

    LoadInfoBase |= LOADINFO_NEWSALAMANDERVER;

    // search for *.dll in the "plugins" directory and its subdirectories
    std::vector<std::wstring> foundFiles;
    SearchForPlugins(pluginsDirectory, foundFiles);

    // for progress compute the number of existing plugins that will be loaded later
    int toLoadCount = GetNumOfPluginsToLoad();

    // set the total progress
    analysing.SetProgressMax((int)foundFiles.size() + toLoadCount);
    int progress = 0;

    for (const std::wstring& file : foundFiles)
    {
        const std::wstring directoryPrefix = pluginsDirectory + L"\\";
        const std::wstring pluginName = file.size() > directoryPrefix.size() &&
                                                StrNICmpW(file.c_str(), directoryPrefix.c_str(), (int)directoryPrefix.size()) == 0
                                            ? file.substr(directoryPrefix.size())
                                            : file;
        int index;
        if (!Plugins.FindDLL(pluginName.c_str(), index))
        {
            textProgress = FormatStrW(L"%s\n%s", LoadStrW(IDS_AUTOINSTALLPLUGINS), pluginName.c_str());
            analysing.SetText(textProgress.c_str());

            if (Plugins.AddPlugin(parent, pluginName.c_str())) // whatever we add, will already be loaded (loading verifies it is a plugin)
            {
                CPluginData* p = Plugins.Get(Plugins.GetCount() - 1);
                if (StrICmpW(p->DLLName.c_str(), L"nethood\\nethood.dll") == 0)
                {
                    int index2 = AddPluginToOrder(p->DLLName.c_str(), TRUE);
                    Plugins.ChangePluginsOrder(index2, 0);
                }
            }
        }
        analysing.SetProgressPos(++progress);
    }

    // load all plugins so they can restore their data in Salamander...
    for (int i = 0; i < Data.Count; i++)
    {
        if (!Data[i]->GetLoaded())
        {
            textProgress = FormatStrW(L"%s\n%s", LoadStrW(IDS_AUTOINSTALLPLUGINS), Data[i]->DLLName.c_str());
            analysing.SetText(textProgress.c_str());

            Data[i]->InitDLL(parent, TRUE, FALSE); // suppress the excessive repeated blinking of the cursor

            UpdateWindow(MainWindow->HWindow); // redraw windows after message boxes
            analysing.SetProgressPos(++progress);
        }
    }

    LoadInfoBase &= ~LOADINFO_NEWSALAMANDERVER;

    DestroyWindow(analysing.HWindow);
}

BOOL CPlugins::EnumInstalledModules(int* index, std::wstring& module, std::wstring& version)
{
    CALL_STACK_MESSAGE1("CPlugins::EnumInstalledModules()");
    module.clear();
    version.clear();
    if (*index == 0)
    {
        // obtain the full name of sally.exe
        if (gPathService == nullptr ||
            !gPathService->GetModuleFileName(HInstance, module).success)
            return FALSE;
        // obtain the version
        const wchar_t* s = SALAMANDER_TEXT_VERSIONW();
        while (*s != 0 && (*s < L'0' || *s > L'9'))
            s++;
        version = s;
        (*index)++;
        return TRUE;
    }
    else
    {
        if (*index > 0 && *index - 1 < Data.Count)
        {
            CPluginData* data = Data[*index - 1];
            // obtain the full name of the DLL
            if (IsAbsolutePluginPath(data->DLLName))
                module = data->DLLName;
            else
            {
                std::wstring pluginsDirectory;
                if (!GetPluginsDirectory(pluginsDirectory))
                    return FALSE;
                module = GetPluginFullPath(pluginsDirectory, data->DLLName);
            }
            // obtain the version
            version = data->Version;
            (*index)++;
            return TRUE;
        }
    }
    return FALSE;
}

void CPlugins::Event(int event, DWORD param)
{
    CALL_STACK_MESSAGE2("CPlugins::Event(%d,)", event);
    int i;
    for (i = 0; i < Data.Count; i++)
        Data[i]->Event(event, param);
}

void CPlugins::AcceptChangeOnPathNotification(const wchar_t* path, BOOL includingSubdirs)
{
    CALL_STACK_MESSAGE3("CPlugins::AcceptChangeOnPathNotification(%ls, %d)", path, includingSubdirs);
    int i;
    for (i = 0; i < Data.Count; i++)
        Data[i]->AcceptChangeOnPathNotification(path, includingSubdirs);
}

BOOL CPlugins::FindHotKey(WORD hotKey, BOOL ignoreSkillLevels, const CPluginData* ignorePlugin, int* pluginIndex, int* menuItemIndex)
{
    CALL_STACK_MESSAGE3("CPlugins::FindHotKey(%u, %d, , )", hotKey, ignoreSkillLevels);
    if (MainWindow && MainWindow->NamedActions)
        return MainWindow->NamedActions->FindPluginHotKey(hotKey, ignoreSkillLevels != FALSE,
            ignorePlugin ? ignorePlugin->ActionInstance : 0, pluginIndex, menuItemIndex);
    if (hotKey == 0)
        return FALSE;
    int i;
    for (i = 0; i < Data.Count; i++)
    {
        CPluginData* p = Data[i];
        if (p != ignorePlugin && p->MenuItems.Count > 0) // has some items
        {
            int j;
            for (j = 0; j < p->MenuItems.Count; j++)
            {
                // do we respect SkillLevel reduction?
                if (ignoreSkillLevels || (p->MenuItems[j]->SkillLevel & CfgSkillLevelToMenu(Configuration.SkillLevel)))
                {
                    if (HOTKEY_GET(p->MenuItems[j]->HotKey) == hotKey)
                    {
                        *pluginIndex = i;
                        *menuItemIndex = j;
                        return TRUE;
                    }
                }
            }
        }
    }
    return FALSE;
}

void CPlugins::RemoveHotKey(WORD hotKey, const CPluginData* ignorePlugin)
{
    CALL_STACK_MESSAGE2("CPlugins::RemoveHotKey(%u, )", hotKey);
    if (hotKey == 0)
        return;
    int i;
    for (i = 0; i < Data.Count; i++)
    {
        CPluginData* p = Data[i];
        if (p != ignorePlugin && p->MenuItems.Count > 0) // has some items
        {
            int j;
            for (j = 0; j < p->MenuItems.Count; j++)
            {
                if (HOTKEY_GET(p->MenuItems[j]->HotKey) == hotKey)
                {
                    p->MenuItems[j]->HotKey = (p->MenuItems[j]->HotKey & ~HOTKEY_MASK) | HOTKEY_DIRTY; // do not let Connect() override this change
                }
            }
        }
    }
}

// bit 24: Specifies whether the key is an extended key, such as the right-hand ALT and CTRL keys that
// appear on an enhanced 101- or 102-key keyboard. The value is 1 if it is an extended key; otherwise, it is 0.
#define F_EXT 0x01000000

BOOL CPlugins::QueryHotKey(WPARAM wParam, LPARAM lParam, int* pluginIndex, int* menuItemIndex)
{
    CALL_STACK_MESSAGE3("CPlugins::QueryHotKey(0x%IX, 0x%IX, , )", wParam, lParam);
    // WM_KEYDOWN carries virtual-key codes, including uppercase VK_A..VK_Z.
    // Character case conversion corrupts keypad/OEM keys (VK_DIVIDE is 0x6f,
    // which CharUpper treats as the letter 'o').
    BYTE vk = static_cast<BYTE>(wParam);
    if (vk == 0)
        return FALSE; // hotkeys with vk == 0 are disabled for plugins
    BOOL controlPressed = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    BOOL shiftPressed = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    BOOL altPressed = (GetKeyState(VK_MENU) & 0x8000) != 0;
    BYTE mods = 0;
    if (controlPressed)
        mods |= HOTKEYF_CONTROL;
    if (shiftPressed)
        mods |= HOTKEYF_SHIFT;
    if (altPressed)
        mods |= HOTKEYF_ALT;
    if (lParam & F_EXT)
        mods |= HOTKEYF_EXT;
    WORD hotKey = (WORD)((WORD)vk | (WORD)mods << 8);

    return FindHotKey(hotKey, FALSE, NULL, pluginIndex, menuItemIndex);
}

BOOL CPlugins::HandleKeyDown(WPARAM wParam, LPARAM lParam, CFilesWindow* activePanel, HWND hParent)
{
    CALL_STACK_MESSAGE3("CPlugins::HandleKeyDown(0x%IX, 0x%IX, , )", wParam, lParam);
    if (MainWindow && MainWindow->NamedActions)
        return FALSE; // the main contextual resolver is the sole runtime owner

    int pluginIndex;
    int menuItemIndex;
    if (QueryHotKey(wParam, lParam, &pluginIndex, &menuItemIndex))
    {
        // we found a command with our hotkey

        // we do not want WM_SYSCHAR to reach the menu opened for example by Automation on Alt+Shift+A
        // because it would trigger command bound to 'A' -- so I pump the message queue
        // note: originally I thought the solution would be to call HandleKeyDown() from WM_CHAR and WM_SYSCHAR,
        // but for combinations like Ctrl+Shift+Alt+letter neither WM_CHAR nor WM_SYSCHAR arrive,
        // therefore WM_KEYDOWN and WM_SYSKEYDOWN must be used, which then subsequently send WM_CHAR and WM_SYSCHAR
        MSG msg;
        PeekMessageW(&msg, hParent, WM_SYSCHAR, WM_SYSCHAR, PM_REMOVE);
        PeekMessageW(&msg, hParent, WM_CHAR, WM_CHAR, PM_REMOVE);

        // lower the thread priority to "normal" so the operation doesn't burden the machine too much
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_NORMAL);

        if (ExecuteCommand(pluginIndex, menuItemIndex, activePanel, hParent))
        {
            activePanel->SetSel(FALSE, -1, TRUE);                        // explicit redraw
            PostMessage(activePanel->HWindow, WM_USER_SELCHANGED, 0, 0); // sel-change notify
        }

        // raise thread priority again, the operation has finished
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);

        // refreshing the content of non-automatic panels is up to the plugins

        UpdateWindow(hParent);

        return TRUE;
    }
    return FALSE;
}

void CPlugins::SetLastPlgCmd(const wchar_t* dllName, int id)
{
    CALL_STACK_MESSAGE3("CPlugins::SetLastPlgCmd(%ls, %d)", dllName, id);
    LastPlgCmdPlugin = dllName ? dllName : L""; // if allocation fails, LastPlgCmdPlugin will be NULL and the menu will show the default item
    LastPlgCmdID = id;
}

int CPlugins::GetPluginSaveCount()
{
    CALL_STACK_MESSAGE1("CPlugins::GetPluginSaveCount()");
    int loadedCount = 0;
    if (::Configuration.AutoSave)
    {
        int i;
        for (i = 0; i < Data.Count; i++)
            if (Data[i]->GetLoaded() && Data[i]->SupportLoadSave)
                loadedCount++;
    }
    return loadedCount;
}

BOOL CPlugins::GetFirstNethoodPluginFSName(std::wstring* fsName, CPluginData** nethoodPlugin)
{
    int i;
    for (i = 0; i < Data.Count; i++)
    {
        CPluginData* p = Data[i];
        if (p->PluginIsNethood && p->SupportFS && !p->FSNames.empty())
        {
            if (fsName != NULL)
                *fsName = p->FSNames[0];
            if (nethoodPlugin != NULL)
                *nethoodPlugin = p;
            return TRUE;
        }
    }
    return FALSE;
}

// *********************************************************************************************

BOOL CPlugins::PasswordManagerEvent(HWND parent, int event)
{
    CALL_STACK_MESSAGE2("CPlugins::PasswordManagerEvent(, %d)", event);
    BOOL success = TRUE;
    for (int i = 0; i < Data.Count; ++i)
    {
        CPluginData* p = Data[i];
        if (!p->PluginUsesPasswordManager) continue;
        if (!p->InitDLL(parent, FALSE, TRUE, FALSE)) success = FALSE;
        else p->PasswordManagerEvent(parent, event);
    }
    return success;
}

int CPlugins::GetNumOfPluginsToLoad()
{
    int toLoadCount = 0;
    for (int i = 0; i < Data.Count; i++)
    {
        if (!Data[i]->GetLoaded())
        {
            toLoadCount++;
        }
    }
    return toLoadCount;
}

void CPlugins::ReleasePluginDynMenuIcons()
{
    int i;
    for (i = 0; i < Data.Count; i++)
        Data[i]->ReleasePluginDynMenuIcons();
}

#ifdef _DEBUG
#undef memcpy
void* _sal_safe_memcpy(void* dest, const void* src, size_t count)
{
    if ((char*)dest + count > src && (char*)src + count > dest)
    {
        TRACE_E("_sal_safe_memcpy: source and destination of memcpy overlap!");
    }
    return memcpy(dest, src, count);
}
#endif // _DEBUG

// WARNING: _sal_safe_memcpy must be placed at the end of the module!!!
