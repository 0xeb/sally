// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "wmobile_fileops_core.h"

#include <windows.h>

namespace wmobile
{

unsigned long BlockingDeleteAttributes()
{
    return FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_READONLY;
}

bool DeleteOneItem(DeviceFileOps& ops,
                   const wchar_t* path,
                   unsigned long attributes,
                   bool isDirectory)
{
    if (path == nullptr || *path == 0)
        return false;

    if (attributes & BlockingDeleteAttributes())
    {
        ops.SetAttributesOnDevice(path, FILE_ATTRIBUTE_ARCHIVE);
    }

    return isDirectory ? ops.RemoveDirectoryOnDevice(path) : ops.DeleteFileOnDevice(path);
}

}
