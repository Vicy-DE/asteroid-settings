/*
 * SPDX-FileCopyrightText: 2026 Vicy-DE <maier_victor@web.de>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef MOCKBLUEZ_H
#define MOCKBLUEZ_H

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVirtualObject>
#include <QSet>
#include <QStringList>

#include "bluetoothdevicemodel.h"

class MockBluez : public QDBusVirtualObject
{
    Q_OBJECT

public:
    explicit MockBluez(const QDBusConnection &bus, QObject *parent = nullptr);

    QString introspect(const QString &path) const override;
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override;

    void reset();
    void addObject(const QString &path, const InterfaceList &interfaces, bool announce = true);
    void removeObject(const QString &path);
    void setProperty(const QString &path, const QString &interface, const QString &name, const QVariant &value);
    QVariant property(const QString &path, const QString &interface, const QString &name) const;
    void finishStartDiscovery();

    QStringList calls;
    QVariantMap discoveryFilter;
    bool delayStartDiscovery = false;
    QSet<QString> failPair;
    QSet<QString> failConnect;

private:
    void reply(const QDBusMessage &message, const QVariantList &arguments = QVariantList());

    QDBusConnection m_bus;
    QMap<QString, InterfaceList> m_objects;
    QDBusMessage m_pendingStart;
};

#endif // MOCKBLUEZ_H
