// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtUpdatePlatform.h"
#include "../platform/QtPlatformServices.h"
#include "common/update/UpdatePackage.h"
#include "common/update/UpdatePlatform.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStringList>

namespace sally::qt
{
std::wstring QtInstallRoot()
{
    QDir dir(QCoreApplication::applicationDirPath());
#if defined(Q_OS_WIN)
    return QDir::toNativeSeparators(dir.absolutePath()).toStdWString();
#elif defined(Q_OS_MACOS)
    if (dir.dirName() != QStringLiteral("MacOS") || !dir.cdUp() || dir.dirName() != QStringLiteral("Contents") || !dir.cdUp() ||
        !dir.dirName().endsWith(QStringLiteral(".app")))
        return std::wstring();
    return dir.absolutePath().toStdWString();
#else
    if (dir.dirName() != QStringLiteral("bin") || !dir.cdUp() || !QFileInfo(dir.filePath(QStringLiteral("sally-qt"))).isFile() ||
        !QFileInfo(dir.filePath(QStringLiteral("lib"))).isDir())
        return std::wstring();
    return dir.absolutePath().toStdWString();
#endif
}

std::wstring QtUpdateWorkFolder()
{
    const std::wstring shared = Sally::Update::UpdateWorkFolder();
    if (shared.empty())
        return std::wstring();
    const std::wstring folder = Sally::Update::JoinPath(shared, L"sally-qt");
    DWORD error = 0;
    if (!Sally::Update::CreateUpdateFolder(folder, error) && error != ERROR_ALREADY_EXISTS)
        return std::wstring();
    const DWORD attributes = Sally::Update::UpdatePathAttributes(folder);
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0 ? folder : std::wstring();
}

bool QtCanWriteFolder(const std::wstring& folder)
{
    const std::wstring probe =
        Sally::Update::JoinPath(folder, L"sally-update-" + std::to_wstring(QCoreApplication::applicationPid()) + L".probe");
    Sally::Update::UpdateFile file;
    DWORD error = 0;
    if (!file.Open(probe, Sally::Update::UpdateFile::Mode::CreateNew, error))
        return false;
    file.Close();
    Sally::Update::DeleteUpdateFile(probe, error);
    return true;
}

bool QtCurlHttpsClient::Get(const std::wstring& url, const wchar_t* headers, unsigned long long maxBytes,
                            const Sally::Update::HttpsSink& sink, Sally::Update::HttpsFailure& failure)
{
    failure = Sally::Update::HttpsFailure();
    if (!Sally::Update::IsHttpsUrl(url))
    {
        failure.Text = L"Only https:// addresses are read.";
        return false;
    }
    QStringList arguments{QStringLiteral("--fail"),         QStringLiteral("--silent"),       QStringLiteral("--show-error"),
                          QStringLiteral("--location"),     QStringLiteral("--proto"),        QStringLiteral("=https"),
                          QStringLiteral("--proto-redir"),  QStringLiteral("=https"),         QStringLiteral("--connect-timeout"),
                          QStringLiteral("30"),             QStringLiteral("--speed-limit"),  QStringLiteral("1"),
                          QStringLiteral("--speed-time"),   QStringLiteral("60"),             QStringLiteral("--user-agent"),
                          QStringLiteral("Sally-Updater")};
    if (maxBytes > 0)
        arguments << QStringLiteral("--max-filesize") << QString::number(maxBytes);
    if (headers != nullptr)
        for (const QString& line : QString::fromWCharArray(headers).split(QRegularExpression(QStringLiteral("[\r\n]+")), Qt::SkipEmptyParts))
            arguments << QStringLiteral("--header") << line;
    arguments << QString::fromStdWString(url);

    QProcess curl;
    curl.setProcessEnvironment(QtPlatformExternalEnvironment());
    curl.start(QStringLiteral("curl"), arguments);
    if (!curl.waitForStarted(30000))
    {
        failure.Text = L"curl could not be started (is it installed?)";
        return false;
    }
    unsigned long long received = 0;
    auto deliver = [&](const QByteArray& chunk) {
        if (chunk.isEmpty())
            return true;
        received += static_cast<unsigned long long>(chunk.size());
        if (maxBytes > 0 && received > maxBytes)
        {
            failure.TooLarge = true;
            failure.Text = L"The answer is larger than expected.";
            return false;
        }
        DWORD error = 0;
        if (!sink(reinterpret_cast<const BYTE*>(chunk.constData()), static_cast<DWORD>(chunk.size()), error))
        {
            failure.Code = error;
            return false;
        }
        return true;
    };
    while (curl.state() != QProcess::NotRunning)
    {
        if (cancel_ != nullptr && cancel_->load())
        {
            curl.kill();
            curl.waitForFinished(5000);
            failure.Cancelled = true;
            failure.Text = L"Cancelled.";
            return false;
        }
        curl.waitForReadyRead(200);
        if (!deliver(curl.readAllStandardOutput()))
        {
            curl.kill();
            curl.waitForFinished(5000);
            return false;
        }
    }
    if (!deliver(curl.readAllStandardOutput()))
        return false;
    if (curl.exitStatus() == QProcess::NormalExit && curl.exitCode() == 0)
        return true;
    const QString error = QString::fromUtf8(curl.readAllStandardError()).trimmed();
    if (curl.exitCode() == 63)
        failure.TooLarge = true;
    const QRegularExpressionMatch status = QRegularExpression(QStringLiteral("error: (\\d{3})")).match(error);
    if (curl.exitCode() == 22 && status.hasMatch())
    {
        failure.Status = status.captured(1).toUInt();
        failure.RateLimited = failure.Status == 429;
    }
    failure.Text = error.isEmpty() ? L"curl ended with " + std::to_wstring(curl.exitCode()) : error.toStdWString();
    return false;
}
}
