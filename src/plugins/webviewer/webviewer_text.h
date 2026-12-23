// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

bool WebViewerBuildFileUrl(const std::wstring& filePath, std::wstring& url);
bool WebViewerBuildMarkdownBaseHref(const std::wstring& filePath, std::string& baseHref);
bool WebViewerDecodeHtmlUtf8(const std::string& html, std::wstring& wideHtml);

std::wstring WebViewerNavigationErrorHtml(const std::wstring& message, const std::wstring& detail,
                                          const std::wstring& url);

std::wstring WebViewerInitializationErrorText(const std::wstring& message, const std::wstring& detail,
                                             const std::wstring& path);
