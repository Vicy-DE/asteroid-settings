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

#ifndef SECONDDISPLAY_H
#define SECONDDISPLAY_H

#include <QDBusServiceWatcher>
#include <QObject>
#include <QVariantMap>

// Talks to asteroid-seconddisplayd, which drives the co-processor of the
// watch (org.asteroid.SecondDisplay on the session bus).
class SecondDisplay : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    Q_PROPERTY(bool hasTimepieceMode READ hasTimepieceMode NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool hasAodOffload READ hasAodOffload NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool aodOffloadEnabled READ aodOffloadEnabled WRITE setAodOffloadEnabled NOTIFY aodOffloadEnabledChanged)
    Q_PROPERTY(bool enteringTimepieceMode READ enteringTimepieceMode NOTIFY enteringTimepieceModeChanged)
    // The co-processor stays set up for timepiece mode until the watch restarts.
    Q_PROPERTY(bool timepiecePrepared READ timepiecePrepared NOTIFY timepiecePreparedChanged)

public:
    explicit SecondDisplay(QObject *parent = nullptr);

    bool available() const;
    bool hasTimepieceMode() const;
    bool hasAodOffload() const;
    bool aodOffloadEnabled() const;
    void setAodOffloadEnabled(bool enabled);
    bool enteringTimepieceMode() const;
    bool timepiecePrepared() const;

    // Hands the clock to the co-processor and powers the watch off.
    Q_INVOKABLE void enterTimepieceMode();

signals:
    void availableChanged();
    void capabilitiesChanged();
    void aodOffloadEnabledChanged();
    void enteringTimepieceModeChanged();
    void timepiecePreparedChanged();
    void timepieceModeFailed();

private slots:
    void onDisplayPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated);

private:
    bool supports(unsigned int capability) const;
    void setAvailable(bool available);
    void fetchProperties();
    void updateDisplay(const QVariantMap &properties);
    void setEnteringTimepieceMode(bool entering);

    QDBusServiceWatcher m_watcher;
    bool m_available = false;
    bool m_enteringTimepieceMode = false;
    QVariantMap m_display;
};

#endif // SECONDDISPLAY_H
