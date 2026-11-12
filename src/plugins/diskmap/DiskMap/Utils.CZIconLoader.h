// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "TreeMap.FileData.CZFile.h"
#include "System.IconMailbox.h"

#define SHGFI_ADDOVERLAYS 0x000000020 // apply the appropriate overlays

#define SHGFI_ICONMASK (SHGFI_ICON | SHGFI_SELECTED | SHGFI_LARGEICON | SHGFI_SMALLICON | SHGFI_OPENICON | SHGFI_SHELLICONSIZE | SHGFI_ADDOVERLAYS | SHGFI_USEFILEATTRIBUTES)

class CZIconLoader
{
protected:
    std::shared_ptr<diskmap::IconTarget> _target;
    UINT_PTR _ticket = 0;
    UINT _message = 0;
    DWORD _flags;
    std::wstring _filename;
    std::wstring _fallbackFilename;

    static DWORD_PTR WINAPI LoadIconThreadProc(CWorkerThread* mythread, LPVOID lpParam)
    {
        std::unique_ptr<CZIconLoader> self(static_cast<CZIconLoader*>(lpParam));
        HICON hicon = CZIconLoader::LoadIconSync(self->_filename.c_str(), self->_flags);
        if (hicon == NULL && !self->_fallbackFilename.empty())
            hicon = CZIconLoader::LoadIconSync(self->_fallbackFilename.c_str(), self->_flags | SHGFI_USEFILEATTRIBUTES);
        if (self->_target)
        {
            diskmap::IconMailbox::Publish(self->_target, self->_ticket, self->_message, hicon);
            return 0;
        }
        return (DWORD_PTR)hicon;
    }
    CZIconLoader(CZFile* file, DWORD flags)
    {
        file->GetFullName(this->_filename);
        this->_fallbackFilename = file->GetName();
        this->_flags = flags;
    }
    CZIconLoader(wchar_t const* path, DWORD flags)
    {
        this->_filename = path != NULL ? path : L"";
        this->_flags = flags;
    }
    static CWorkerThread* BeginAsyncLoadIcon(CZIconLoader* self, HWND owner, UINT msg, LPVOID lParam)
    {
        CWorkerThread* mythread = new CWorkerThread(
            NULL,
            CZIconLoader::LoadIconThreadProc,
            self,
            owner,
            msg,
            lParam,
            FALSE);
        return mythread;
    }

public:
    ~CZIconLoader() = default;
    static bool BeginOwnedIcon(CZString const* path, DWORD flags, const std::shared_ptr<diskmap::IconTarget>& target, UINT_PTR ticket, UINT message)
    {
        std::unique_ptr<CZIconLoader> loader(new CZIconLoader(path->GetString(), flags));
        loader->_target = target; loader->_ticket = ticket; loader->_message = message;
        std::unique_ptr<CWorkerThread> worker(new CWorkerThread(nullptr, LoadIconThreadProc, loader.get(), nullptr, 0, nullptr, FALSE));
        if (!worker->Started()) return false;
        loader.release();
        worker.release()->SetSelfDelete(TRUE);
        return true;
    }
    static CWorkerThread* BeginAsyncLoadIcon(CZFile* file, DWORD flags, HWND owner, UINT msg)
    {
        CZIconLoader* self = new CZIconLoader(file, flags);
        return CZIconLoader::BeginAsyncLoadIcon(self, owner, msg, file);
    }
    static CWorkerThread* BeginAsyncLoadIcon(CZString const* path, DWORD flags, HWND owner, UINT msg, LPVOID lParam)
    {
        CZIconLoader* self = new CZIconLoader(path->GetString(), flags);
        return CZIconLoader::BeginAsyncLoadIcon(self, owner, msg, lParam);
    }
    static HICON LoadIconSync(CZFile* file, DWORD flags)
    {
        std::wstring path;
        file->GetFullName(path);
        HICON icon = CZIconLoader::LoadIconSync(path.c_str(), flags);
        if (icon == NULL)
            icon = CZIconLoader::LoadIconSync(file->GetName(), flags | SHGFI_USEFILEATTRIBUTES);
        return icon;
    }
    static HICON LoadIconSync(const wchar_t* path, DWORD flags)
    {
        flags |= SHGFI_ICON;     //get the icon
        flags &= SHGFI_ICONMASK; //remove unwanted flags
        SHFILEINFOW shfi;
        if (SHGetFileInfoW(path, 0, &shfi, sizeof(shfi), flags) == 0)
            return NULL;
        return shfi.hIcon;
    }
};
