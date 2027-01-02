// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"

#include <string>

namespace sally::qt
{
class QtFileErrorDialog final : public QtDialogHost
{
public:
    QtFileErrorDialog(const CLanguageCatalog& catalog, const std::wstring& caption, const std::wstring& file,
                      const std::wstring& error, wchar_t separator, const QtControlPainter& painter, QWidget* owner);

    QtFileErrorDialog(const CLanguageCatalog& catalog, bool folder, const std::wstring& source, const std::wstring& target,
                      const std::wstring& error, wchar_t separator, const QtControlPainter& painter, QWidget* owner);

    struct SystemOrHidden
    {
    };
    QtFileErrorDialog(SystemOrHidden, const CLanguageCatalog& catalog, const std::wstring& caption, const std::wstring& file,
                      const std::wstring& question, wchar_t separator, const QtControlPainter& painter, QWidget* owner);

    struct Ignorable
    {
    };
    QtFileErrorDialog(Ignorable, const CLanguageCatalog& catalog, const std::wstring& caption, const std::wstring& file,
                      const std::wstring& error, wchar_t separator, const QtControlPainter& painter, QWidget* owner);

    struct DirTime
    {
    };
    QtFileErrorDialog(DirTime, const CLanguageCatalog& catalog, const std::wstring& folder, const std::wstring& error,
                      wchar_t separator, const QtControlPainter& painter, QWidget* owner);
    struct LinkTarget
    {
    };
    QtFileErrorDialog(LinkTarget, const CLanguageCatalog& catalog, const std::wstring& link, const std::wstring& details,
                      wchar_t separator, const QtControlPainter& painter, QWidget* owner);
    struct Buttons
    {
        std::uint32_t templateId;
    };
    QtFileErrorDialog(Buttons buttons, const CLanguageCatalog& catalog, const std::wstring& caption, const std::wstring& file,
                      const std::wstring& error, wchar_t separator, const QtControlPainter& painter, QWidget* owner);
    struct StreamsLost
    {
        bool isFile;
        bool isMove;
    };
    QtFileErrorDialog(StreamsLost kind, const CLanguageCatalog& catalog, const std::wstring& file, const std::wstring& streams,
                      wchar_t separator, const QtControlPainter& painter, QWidget* owner);
    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    static const SalLangDialog* MoveTemplate(const CLanguageCatalog& catalog, bool folder);

protected:
    void Command(std::uint32_t id) override;
};
}
