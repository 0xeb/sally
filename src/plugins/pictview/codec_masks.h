// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <vector>

namespace pictview
{

std::vector<std::wstring> ParseDecoderExtensions(const std::vector<std::wstring>& extensionLists);

bool MasksCoverExtension(const std::wstring& masks, const std::wstring& extension);

std::vector<std::wstring> ExtensionsBeyondMasks(const std::vector<std::wstring>& extensions, const std::wstring& masks);

std::wstring MasksFromExtensions(const std::vector<std::wstring>& extensions);

std::vector<std::wstring> MaskChunksFromExtensions(const std::vector<std::wstring>& extensions, size_t maxLength);

std::wstring JoinExtensions(const std::vector<std::wstring>& extensions);
std::vector<std::wstring> SplitExtensions(const std::wstring& joined);

std::vector<std::wstring> ExtensionsNotOffered(const std::vector<std::wstring>& installed, const std::vector<std::wstring>& offered);

}
