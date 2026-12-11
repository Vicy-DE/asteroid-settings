/*
 * Copyright (C) 2026 - Vicy-DE <maier_victor@web.de>
 * Copyright (C) 2026 - Darrel Griët <dgriet@gmail.com>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#include "seconddisplay.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDebug>

static const char *Service = "org.asteroid.SecondDisplay";
static const char *DisplayPath = "/Display";
static const char *DisplayInterface = "org.asteroid.SecondDisplay.Display";
static const char *PropertiesInterface = "org.freedesktop.DBus.Properties";

static const unsigned int TimepieceModeCapability = 1u << 1;
static const unsigned int AodOffloadCapability = 1u << 7;

// Preparing timepiece mode reloads the co-processor firmware, which takes
// longer than the default D-Bus timeout.
static const int TimepieceTimeoutMs = 120000;

SecondDisplay::SecondDisplay(QObject *parent)
    : QObject(parent)
    , m_watcher(Service, QDBusConnection::sessionBus(),
                QDBusServiceWatcher::WatchForRegistration | QDBusServiceWatcher::WatchForUnregistration)
{
    connect(&m_watcher, &QDBusServiceWatcher::serviceRegistered, this, &SecondDisplay::fetchProperties);
    connect(&m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this] { setAvailable(false); });

    QDBusConnection::sessionBus().connect(Service, DisplayPath, PropertiesInterface, "PropertiesChanged", this,
                                          SLOT(onDisplayPropertiesChanged(QString, QVariantMap, QStringList)));

    fetchProperties();
}

void SecondDisplay::fetchProperties()
{
    QDBusMessage getAll = QDBusMessage::createMethodCall(Service, DisplayPath, PropertiesInterface, "GetAll");
    getAll << QString::fromLatin1(DisplayInterface);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(getAll), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *watcher) {
        watcher->deleteLater();
        const QDBusPendingReply<QVariantMap> reply = *watcher;
        if (reply.isError())
            return;
        updateDisplay(reply.value());
        setAvailable(true);
    });
}

void SecondDisplay::setAvailable(bool available)
{
    if (m_available == available)
        return;
    m_available = available;
    if (!available)
        m_display.clear();
    emit availableChanged();
    emit capabilitiesChanged();
    emit aodOffloadEnabledChanged();
    emit timepiecePreparedChanged();
}

void SecondDisplay::updateDisplay(const QVariantMap &properties)
{
    const bool capabilitiesChanged = properties.contains("Capabilities")
        && properties.value("Capabilities") != m_display.value("Capabilities");
    const bool aodOffloadChanged = properties.contains("AodOffloadEnabled")
        && properties.value("AodOffloadEnabled") != m_display.value("AodOffloadEnabled");
    const bool timepiecePreparedChanged = properties.contains("TimepiecePrepared")
        && properties.value("TimepiecePrepared") != m_display.value("TimepiecePrepared");
    m_display.insert(properties);
    if (capabilitiesChanged)
        emit this->capabilitiesChanged();
    if (aodOffloadChanged)
        emit aodOffloadEnabledChanged();
    if (timepiecePreparedChanged)
        emit this->timepiecePreparedChanged();
}

void SecondDisplay::onDisplayPropertiesChanged(const QString &interface, const QVariantMap &changed,
                                               const QStringList &)
{
    if (interface == QLatin1String(DisplayInterface))
        updateDisplay(changed);
}

bool SecondDisplay::available() const
{
    return m_available;
}

bool SecondDisplay::supports(unsigned int capability) const
{
    return m_available && (m_display.value("Capabilities").toUInt() & capability);
}

bool SecondDisplay::hasTimepieceMode() const
{
    return supports(TimepieceModeCapability);
}

bool SecondDisplay::hasAodOffload() const
{
    return supports(AodOffloadCapability);
}

bool SecondDisplay::aodOffloadEnabled() const
{
    return m_display.value("AodOffloadEnabled").toBool();
}

void SecondDisplay::setAodOffloadEnabled(bool enabled)
{
    if (!hasAodOffload() || enabled == aodOffloadEnabled())
        return;
    QDBusMessage set = QDBusMessage::createMethodCall(Service, DisplayPath, PropertiesInterface, "Set");
    set << QString::fromLatin1(DisplayInterface) << QString::fromLatin1("AodOffloadEnabled")
        << QVariant::fromValue(QDBusVariant(enabled));
    // The daemon announces the new value with PropertiesChanged.
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(set), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [](QDBusPendingCallWatcher *watcher) {
        watcher->deleteLater();
        const QDBusPendingReply<> reply = *watcher;
        if (reply.isError())
            qWarning() << "SecondDisplay: setting AodOffloadEnabled failed:" << reply.error().message();
    });
}

bool SecondDisplay::timepiecePrepared() const
{
    return m_display.value("TimepiecePrepared").toBool();
}

bool SecondDisplay::enteringTimepieceMode() const
{
    return m_enteringTimepieceMode;
}

void SecondDisplay::setEnteringTimepieceMode(bool entering)
{
    if (m_enteringTimepieceMode == entering)
        return;
    m_enteringTimepieceMode = entering;
    emit enteringTimepieceModeChanged();
}

void SecondDisplay::enterTimepieceMode()
{
    if (m_enteringTimepieceMode || !hasTimepieceMode() || timepiecePrepared())
        return;
    QDBusMessage message = QDBusMessage::createMethodCall(Service, DisplayPath, DisplayInterface, "EnterTimepieceMode");
    message << true;
    setEnteringTimepieceMode(true);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message, TimepieceTimeoutMs),
                                                this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *watcher) {
        watcher->deleteLater();
        const QDBusPendingReply<bool> reply = *watcher;
        if (!reply.isError() && reply.value())
            return; // The watch is powering off.
        if (reply.isError())
            qWarning() << "SecondDisplay: EnterTimepieceMode failed:" << reply.error().message();
        else
            qWarning() << "SecondDisplay: EnterTimepieceMode failed";
        setEnteringTimepieceMode(false);
        emit timepieceModeFailed();
    });
}
