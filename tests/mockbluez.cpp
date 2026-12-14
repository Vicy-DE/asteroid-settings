/*
 * SPDX-FileCopyrightText: 2026 Vicy-DE <maier_victor@web.de>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "mockbluez.h"

#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusVariant>

namespace {
const QString AdapterInterface = QStringLiteral("org.bluez.Adapter1");
const QString DeviceInterface = QStringLiteral("org.bluez.Device1");
const QString PropertiesInterface = QStringLiteral("org.freedesktop.DBus.Properties");
const QString ObjectManagerInterface = QStringLiteral("org.freedesktop.DBus.ObjectManager");
}

MockBluez::MockBluez(const QDBusConnection &bus, QObject *parent)
    : QDBusVirtualObject(parent)
    , m_bus(bus)
{
    qDBusRegisterMetaType<InterfaceList>();
    qDBusRegisterMetaType<ManagedObjectList>();
}

QString MockBluez::introspect(const QString &path) const
{
    Q_UNUSED(path)
    return QString();
}

void MockBluez::reset()
{
    calls.clear();
    discoveryFilter.clear();
    delayStartDiscovery = false;
    failPair.clear();
    failConnect.clear();
    m_objects.clear();
    m_pendingStart = QDBusMessage();
}

void MockBluez::addObject(const QString &path, const InterfaceList &interfaces, bool announce)
{
    m_objects.insert(path, interfaces);
    if (announce) {
        QDBusMessage signal = QDBusMessage::createSignal(QStringLiteral("/"), ObjectManagerInterface,
                                                         QStringLiteral("InterfacesAdded"));
        signal << QVariant::fromValue(QDBusObjectPath(path)) << QVariant::fromValue(interfaces);
        m_bus.send(signal);
    }
}

void MockBluez::removeObject(const QString &path)
{
    const InterfaceList interfaces = m_objects.take(path);
    QDBusMessage signal = QDBusMessage::createSignal(QStringLiteral("/"), ObjectManagerInterface,
                                                     QStringLiteral("InterfacesRemoved"));
    signal << QVariant::fromValue(QDBusObjectPath(path)) << QStringList(interfaces.keys());
    m_bus.send(signal);
}

void MockBluez::setProperty(const QString &path, const QString &interface, const QString &name,
                            const QVariant &value)
{
    m_objects[path][interface][name] = value;
    QDBusMessage signal = QDBusMessage::createSignal(path, PropertiesInterface, QStringLiteral("PropertiesChanged"));
    signal << interface << QVariantMap { { name, value } } << QStringList();
    m_bus.send(signal);
}

QVariant MockBluez::property(const QString &path, const QString &interface, const QString &name) const
{
    return m_objects.value(path).value(interface).value(name);
}

void MockBluez::finishStartDiscovery()
{
    setProperty(QStringLiteral("/org/bluez/hci0"), AdapterInterface, QStringLiteral("Discovering"), true);
    reply(m_pendingStart);
    m_pendingStart = QDBusMessage();
}

void MockBluez::reply(const QDBusMessage &message, const QVariantList &arguments)
{
    QDBusMessage reply = message.createReply(arguments);
    m_bus.send(reply);
}

bool MockBluez::handleMessage(const QDBusMessage &message, const QDBusConnection &connection)
{
    Q_UNUSED(connection)
    const QString path = message.path();
    const QString interface = message.interface();
    const QString member = message.member();
    const QVariantList args = message.arguments();
    calls << member + QLatin1Char(' ') + path;

    if (interface == ObjectManagerInterface && member == QLatin1String("GetManagedObjects")) {
        ManagedObjectList objects;
        for (auto it = m_objects.cbegin(); it != m_objects.cend(); ++it)
            objects.insert(QDBusObjectPath(it.key()), it.value());
        reply(message, { QVariant::fromValue(objects) });
        return true;
    }

    if (interface == PropertiesInterface && member == QLatin1String("Set")) {
        setProperty(path, args.value(0).toString(), args.value(1).toString(),
                    args.value(2).value<QDBusVariant>().variant());
        reply(message);
        return true;
    }

    if (interface == AdapterInterface) {
        if (member == QLatin1String("SetDiscoveryFilter")) {
            discoveryFilter = qdbus_cast<QVariantMap>(args.value(0));
        } else if (member == QLatin1String("StartDiscovery")) {
            if (delayStartDiscovery) {
                m_pendingStart = message;
                return true;
            }
            setProperty(path, AdapterInterface, QStringLiteral("Discovering"), true);
        } else if (member == QLatin1String("StopDiscovery")) {
            setProperty(path, AdapterInterface, QStringLiteral("Discovering"), false);
        } else if (member == QLatin1String("RemoveDevice")) {
            removeObject(args.value(0).value<QDBusObjectPath>().path());
        } else {
            return false;
        }
        reply(message);
        return true;
    }

    if (interface == DeviceInterface) {
        if (member == QLatin1String("Pair")) {
            if (failPair.contains(path)) {
                m_bus.send(message.createErrorReply(QStringLiteral("org.bluez.Error.AuthenticationFailed"),
                                                    QStringLiteral("Authentication Failed")));
                return true;
            }
            setProperty(path, DeviceInterface, QStringLiteral("Paired"), true);
            reply(message);
            return true;
        }
        if (member == QLatin1String("Connect")) {
            if (failConnect.contains(path)) {
                m_bus.send(message.createErrorReply(QStringLiteral("org.bluez.Error.Failed"),
                                                    QStringLiteral("Page Timeout")));
                return true;
            }
            setProperty(path, DeviceInterface, QStringLiteral("Connected"), true);
            reply(message);
            return true;
        }
        if (member == QLatin1String("ConnectProfile")) {
            addObject(path + QStringLiteral("/sep1/fd0"), { { QStringLiteral("org.bluez.MediaTransport1"), {
                { QStringLiteral("UUID"), QStringLiteral("0000110a-0000-1000-8000-00805f9b34fb") },
                { QStringLiteral("Device"), QVariant::fromValue(QDBusObjectPath(path)) } } } });
            reply(message);
            return true;
        }
        if (member == QLatin1String("Disconnect")) {
            setProperty(path, DeviceInterface, QStringLiteral("Connected"), false);
            reply(message);
            return true;
        }
    }

    return false;
}
