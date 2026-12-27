// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "SftpFileSystem.h"
namespace winscp {
SftpPathCodec CreateSftpPathCodec(const std::string& encoding);
}
