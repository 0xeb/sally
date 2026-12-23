// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "../QtShellIcons.h"

#include <QMimeDatabase>

namespace sally::qt
{
std::wstring QtPaneFolderTypeName()
{
    const QMimeDatabase mimes;
    return mimes.mimeTypeForName(QStringLiteral("inode/directory")).comment().toStdWString();
}

std::wstring QtPaneFileTypeName(const std::wstring& extension)
{
    if (extension.empty())
        return std::wstring();
    const QMimeDatabase mimes;
    const QMimeType type = mimes.mimeTypeForFile(QStringLiteral("x.") + QString::fromStdWString(extension),
                                                 QMimeDatabase::MatchExtension);
    return type.isValid() && !type.isDefault() ? type.comment().toStdWString() : std::wstring();
}
}
