// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

namespace wmobile
{

class DeviceFileOps
{
public:
    virtual ~DeviceFileOps() = default;

    virtual bool SetAttributesOnDevice(const wchar_t* path, unsigned long attributes) = 0;
    virtual bool DeleteFileOnDevice(const wchar_t* path) = 0;
    virtual bool RemoveDirectoryOnDevice(const wchar_t* path) = 0;
};

unsigned long BlockingDeleteAttributes();

bool DeleteOneItem(DeviceFileOps& ops,
                   const wchar_t* path,
                   unsigned long attributes,
                   bool isDirectory);

}
