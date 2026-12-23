// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtImportFile.h"

#include "../../registry_names.h"

#include <QFile>
#include <QFileInfo>

namespace
{
QString RegistryExportText(const QString& path, qint64 bytes)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return QString();
    const QByteArray head = file.read(bytes);
    if (head.startsWith("\xFF\xFE"))
        return QString::fromUtf16(reinterpret_cast<const char16_t*>(head.constData() + 2), (head.size() - 2) / 2);
    return QString::fromUtf8(head.startsWith("\xEF\xBB\xBF") ? head.mid(3) : head);
}

bool LooksLikeRegistryExport(const QString& path)
{
    const QString text = RegistryExportText(path, 256);
    return text.startsWith(QStringLiteral("REGEDIT4")) ||
           text.startsWith(QStringLiteral("Windows Registry Editor Version 5.00"));
}
}

namespace sally::qt
{
bool ImportFileExists(const std::wstring& file)
{
    return QFileInfo::exists(QString::fromStdWString(file));
}

std::wstring ImportFileOpenError(const std::wstring& file)
{
    QFile opened(QString::fromStdWString(file));
    opened.open(QIODevice::ReadOnly);
    return opened.errorString().toStdWString();
}

ImportFileCheck CheckImportFile(const std::wstring& file, bool (*wholeFileParses)(const std::wstring&))
{
    const QFileInfo info(QString::fromStdWString(file));
    if (!info.exists())
        return ImportFileCheck::Missing;
    if (info.size() > 10000000)
        return ImportFileCheck::TooBig;
    if (!LooksLikeRegistryExport(QString::fromStdWString(file)))
        return info.size() % 2 != 0 ? ImportFileCheck::InvalidFormat : ImportFileCheck::NotRegistry;
    if (!wholeFileParses(file))
        return ImportFileCheck::InvalidFormat;
    return ImportFileCheck::Ok;
}

bool ImportFileHoldsOurConfiguration(const std::wstring& file, const std::wstring& root)
{
    const QString section = QStringLiteral("[HKEY_CURRENT_USER\\") + QString::fromStdWString(root);
    const QString text = RegistryExportText(QString::fromStdWString(file), 10000001);
    return text.contains(section + QStringLiteral("]"), Qt::CaseInsensitive) ||
           text.contains(section + QStringLiteral("\\"), Qt::CaseInsensitive);
}
}
