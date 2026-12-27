// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtDesktopPortal.h"

#include <QDBusArgument>
#include <QDBusMetaType>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QRandomGenerator>

#include <utility>

namespace sally::qt
{
struct PortalShortcut
{
    QString id;
    QVariantMap properties;
};
QDBusArgument& operator<<(QDBusArgument& to, const PortalShortcut& shortcut)
{
    to.beginStructure();
    to << shortcut.id << shortcut.properties;
    to.endStructure();
    return to;
}
const QDBusArgument& operator>>(const QDBusArgument& from, PortalShortcut& shortcut)
{
    from.beginStructure();
    from >> shortcut.id >> shortcut.properties;
    from.endStructure();
    return from;
}

namespace
{
const QString Service = QStringLiteral("org.freedesktop.portal.Desktop");
const QString Path = QStringLiteral("/org/freedesktop/portal/desktop");
const QString Shortcuts = QStringLiteral("org.freedesktop.portal.GlobalShortcuts");

QString Token() { return QStringLiteral("sally%1").arg(QRandomGenerator::global()->generate64(), 0, 36); }
}

bool QtPortalRequest::Run(const QString& portal, const QString& method, QVariantList arguments, QVariantMap options, QVariantMap& results)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return false;
    const QString token = Token();
    options[QStringLiteral("handle_token")] = token;
    const QString sender = bus.baseService().mid(1).replace(QLatin1Char('.'), QLatin1Char('_'));
    QString request = QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, token);
    const QString interface = QStringLiteral("org.freedesktop.portal.Request"), signal = QStringLiteral("Response");
    bus.connect(Service, request, interface, signal, this, SLOT(Response(uint, QVariantMap)));
    QDBusMessage call = QDBusMessage::createMethodCall(Service, Path, portal, method);
    arguments << options;
    call.setArguments(arguments);
    const QDBusMessage answer = bus.call(call, QDBus::Block, 5000);
    const bool taken = answer.type() == QDBusMessage::ReplyMessage && !answer.arguments().isEmpty();
    if (taken)
    {
        if (const QString given = answer.arguments().first().value<QDBusObjectPath>().path(); given != request && !given.isEmpty())
        {
            bus.disconnect(Service, request, interface, signal, this, SLOT(Response(uint, QVariantMap)));
            request = given;
            bus.connect(Service, request, interface, signal, this, SLOT(Response(uint, QVariantMap)));
        }
        QDBusServiceWatcher watcher(Service, bus, QDBusServiceWatcher::WatchForUnregistration);
        connect(&watcher, &QDBusServiceWatcher::serviceUnregistered, &loop_, &QEventLoop::quit);
        if (!answered_)
            loop_.exec();
    }
    bus.disconnect(Service, request, interface, signal, this, SLOT(Response(uint, QVariantMap)));
    results = results_;
    return taken && response_ == 0;
}

void QtPortalRequest::Response(uint response, const QVariantMap& results)
{
    answered_ = true;
    response_ = response;
    results_ = results;
    loop_.quit();
}

bool QtPortalShortcuts::Offered()
{
    QDBusMessage ask = QDBusMessage::createMethodCall(Service, Path, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
    ask.setArguments({Shortcuts, QStringLiteral("version")});
    const QDBusConnection bus = QDBusConnection::sessionBus();
    return bus.isConnected() && bus.call(ask, QDBus::Block, 2000).type() == QDBusMessage::ReplyMessage;
}

bool QtPortalShortcuts::Take(int id, const QString& trigger, const QString& description, std::function<void()> pressed)
{
    Release(id);
    if (const auto known = sessions_.find(trigger); known != sessions_.end())
    {
        if (!known->second.pressed.empty())
            return false;
        known->second.pressed[id] = std::move(pressed);
        return true;
    }
    static const bool registered = [] {
        qDBusRegisterMetaType<PortalShortcut>();
        qDBusRegisterMetaType<QList<PortalShortcut>>();
        return true;
    }();
    (void)registered;
    QVariantMap results;
    if (!QtPortalRequest().Run(Shortcuts, QStringLiteral("CreateSession"), {}, {{QStringLiteral("session_handle_token"), Token()}}, results))
        return false;
    const QVariant handle = results.value(QStringLiteral("session_handle"));
    const QDBusObjectPath session(handle.canConvert<QDBusObjectPath>() && handle.toString().isEmpty() ? handle.value<QDBusObjectPath>().path()
                                                                                                      : handle.toString());
    if (session.path().isEmpty())
        return false;
    const QList<PortalShortcut> asked = {
        {trigger, {{QStringLiteral("description"), description}, {QStringLiteral("preferred_trigger"), trigger}}}};
    bool bound = QtPortalRequest().Run(Shortcuts, QStringLiteral("BindShortcuts"),
                                       {QVariant::fromValue(session), QVariant::fromValue(asked), QString()}, {}, results);
    if (const auto list = results.constFind(QStringLiteral("shortcuts")); bound && list != results.constEnd())
        bound = !qdbus_cast<QList<PortalShortcut>>(*list).isEmpty();
    if (!bound)
    {
        QDBusConnection::sessionBus().send(QDBusMessage::createMethodCall(Service, session.path(), QStringLiteral("org.freedesktop.portal.Session"),
                                                                          QStringLiteral("Close")));
        return false;
    }
    if (!listening_)
    {
        listening_ = true;
        QDBusConnection bus = QDBusConnection::sessionBus();
        bus.connect(Service, Path, Shortcuts, QStringLiteral("Activated"), this, SLOT(Activated(QDBusObjectPath, QString, qulonglong, QVariantMap)));
        bus.connect(Service, QString(), QStringLiteral("org.freedesktop.portal.Session"), QStringLiteral("Closed"), this, SLOT(Closed(QDBusMessage)));
        auto* watcher = new QDBusServiceWatcher(Service, bus, QDBusServiceWatcher::WatchForUnregistration, this);
        connect(watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this] { sessions_.clear(); });
    }
    Session& kept = sessions_[trigger];
    kept.path = session;
    kept.pressed[id] = std::move(pressed);
    return true;
}

void QtPortalShortcuts::Release(int id)
{
    for (auto& [trigger, session] : sessions_)
        session.pressed.erase(id);
}

void QtPortalShortcuts::Closed(const QDBusMessage& message)
{
    for (auto it = sessions_.begin(); it != sessions_.end();)
        it = it->second.path.path() == message.path() ? sessions_.erase(it) : std::next(it);
}

void QtPortalShortcuts::Activated(const QDBusObjectPath& session, const QString& shortcut, qulonglong, const QVariantMap&)
{
    const auto found = sessions_.find(shortcut);
    if (found == sessions_.end() || found->second.path != session)
        return;
    const auto pressed = found->second.pressed;
    for (const auto& [id, run] : pressed)
        run();
}
}

Q_DECLARE_METATYPE(sally::qt::PortalShortcut)

#include "moc_QtDesktopPortal.cpp"
