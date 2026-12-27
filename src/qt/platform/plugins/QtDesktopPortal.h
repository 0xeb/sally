// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QEventLoop>
#include <QObject>
#include <QVariantMap>

#include <functional>
#include <map>

namespace sally::qt
{
class QtPortalRequest : public QObject
{
    Q_OBJECT

public:
    bool Run(const QString& portal, const QString& method, QVariantList arguments, QVariantMap options, QVariantMap& results);

private slots:
    void Response(uint response, const QVariantMap& results);

private:
    QEventLoop loop_;
    bool answered_ = false;
    uint response_ = 2;
    QVariantMap results_;
};

class QtPortalShortcuts : public QObject
{
    Q_OBJECT

public:
    static bool Offered();
    bool Take(int id, const QString& trigger, const QString& description, std::function<void()> pressed);
    void Release(int id);

private slots:
    void Activated(const QDBusObjectPath& session, const QString& shortcut, qulonglong timestamp, const QVariantMap& options);
    void Closed(const QDBusMessage& message);

private:
    struct Session
    {
        QDBusObjectPath path;
        std::map<int, std::function<void()>> pressed;
    };
    std::map<QString, Session> sessions_;
    bool listening_ = false;
};
}
