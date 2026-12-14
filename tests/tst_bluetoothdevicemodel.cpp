/*
 * SPDX-FileCopyrightText: 2026 Vicy-DE <maier_victor@web.de>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <QDBusConnection>
#include <QDBusObjectPath>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>
#include <memory>

#include "bluetoothdevicemodel.h"
#include "mockbluez.h"

namespace {
const QString Adapter = QStringLiteral("/org/bluez/hci0");
const QString Headphones = Adapter + QStringLiteral("/dev_00_00_00_00_00_01");
const QString Laptop = Adapter + QStringLiteral("/dev_00_00_00_00_00_02");
const QString OldPhone = Adapter + QStringLiteral("/dev_00_00_00_00_00_03");
const QString Phone = Adapter + QStringLiteral("/dev_00_00_00_00_00_04");
const QString Speaker = Adapter + QStringLiteral("/dev_00_00_00_00_00_05");
const QString Unnamed = Adapter + QStringLiteral("/dev_00_00_00_00_00_06");
const QString DeviceInterface = QStringLiteral("org.bluez.Device1");
const QString A2dpSink = QStringLiteral("0000110b-0000-1000-8000-00805f9b34fb");
const QString A2dpSource = QStringLiteral("0000110a-0000-1000-8000-00805f9b34fb");

InterfaceList device(const QString &name, const QString &icon, bool paired, bool connected = false,
                     const QStringList &uuids = QStringList(), bool inRange = false)
{
    QVariantMap properties {
        { QStringLiteral("Alias"), name },
        { QStringLiteral("Icon"), icon },
        { QStringLiteral("Paired"), paired },
        { QStringLiteral("Connected"), connected },
        { QStringLiteral("UUIDs"), uuids },
    };
    if (!name.startsWith(QLatin1String("00-")))
        properties.insert(QStringLiteral("Name"), name);
    if (inRange)
        properties.insert(QStringLiteral("RSSI"), QVariant::fromValue<qint16>(-60));
    return { { DeviceInterface, properties } };
}
}

class TestBluetoothDeviceModel : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void init();
    void cleanup();

    void listsPairedDevices();
    void searchListsNamedDevicesAudioFirst();
    void searchStopsWhenModelIsDestroyed();
    void searchStopsWhenStartReplyComesLate();
    void pairTrustsAndConnects();
    void pairConnectsAudioDevicesOnly();
    void pairFailure();
    void connectFailure();
    void connectAudioOfConnectedDevice();
    void disconnectDevice();
    void forgetDevice();
    void showsAudioDevice();

private:
    QStringList names() const;
    BluetoothDevice *deviceAt(const QString &path) const;

    QTemporaryDir m_dir;
    QProcess m_daemon;
    QString m_address;
    MockBluez *m_mock = nullptr;
    std::unique_ptr<BluetoothDeviceModel> m_model;
};

void TestBluetoothDeviceModel::initTestCase()
{
    const QString daemon = QStandardPaths::findExecutable(QStringLiteral("dbus-daemon"));
    if (daemon.isEmpty())
        QSKIP("dbus-daemon not found");

    QFile config(m_dir.filePath(QStringLiteral("bus.conf")));
    QVERIFY(config.open(QIODevice::WriteOnly));
    config.write(QStringLiteral(
        "<busconfig><type>session</type><listen>unix:path=%1</listen>"
        "<policy context=\"default\"><allow send_destination=\"*\" eavesdrop=\"true\"/>"
        "<allow eavesdrop=\"true\"/><allow own=\"*\"/></policy></busconfig>")
        .arg(m_dir.filePath(QStringLiteral("bus"))).toUtf8());
    config.close();

    m_daemon.start(daemon, { QStringLiteral("--config-file=") + config.fileName(),
                             QStringLiteral("--nofork"), QStringLiteral("--print-address=1") });
    QVERIFY(m_daemon.waitForReadyRead(10000));
    m_address = QString::fromUtf8(m_daemon.readLine()).trimmed();
    QVERIFY(!m_address.isEmpty());

    QDBusConnection service = QDBusConnection::connectToBus(m_address, QStringLiteral("mock"));
    QVERIFY(service.isConnected());
    m_mock = new MockBluez(service, this);
    QVERIFY(service.registerVirtualObject(QStringLiteral("/"), m_mock, QDBusConnection::SubPath));
    QVERIFY(service.registerService(QStringLiteral("org.bluez")));
}

void TestBluetoothDeviceModel::cleanupTestCase()
{
    QDBusConnection::disconnectFromBus(QStringLiteral("client"));
    QDBusConnection::disconnectFromBus(QStringLiteral("mock"));
    m_daemon.terminate();
    m_daemon.waitForFinished();
}

void TestBluetoothDeviceModel::init()
{
    m_mock->reset();
    m_mock->addObject(Adapter, { { QStringLiteral("org.bluez.Adapter1"), {
        { QStringLiteral("Powered"), true }, { QStringLiteral("Discovering"), false } } } }, false);
    m_mock->addObject(Headphones, device(QStringLiteral("Headphones"), QStringLiteral("audio-headphones"), true,
                                         false, { A2dpSink }), false);
    m_mock->addObject(Laptop, device(QStringLiteral("Laptop"), QStringLiteral("computer"), true, true,
                                     { A2dpSink }), false);
    m_mock->addObject(OldPhone, device(QStringLiteral("Old phone"), QStringLiteral("phone"), false), false);

    m_model = std::make_unique<BluetoothDeviceModel>(
        QDBusConnection::connectToBus(m_address, QStringLiteral("client")));
    QTRY_COMPARE(m_model->rowCount(), 2);
}

void TestBluetoothDeviceModel::cleanup()
{
    m_model.reset();
    QTest::qWait(50);
}

QStringList TestBluetoothDeviceModel::names() const
{
    QStringList names;
    for (int row = 0; row < m_model->rowCount(); ++row)
        names << m_model->data(m_model->index(row), BluetoothDeviceModel::NameRole).toString();
    return names;
}

BluetoothDevice *TestBluetoothDeviceModel::deviceAt(const QString &path) const
{
    for (int row = 0; row < m_model->rowCount(); ++row) {
        const QModelIndex index = m_model->index(row);
        if (m_model->data(index, BluetoothDeviceModel::PathRole).toString() == path)
            return qobject_cast<BluetoothDevice *>(m_model->data(index, BluetoothDeviceModel::DeviceRole).value<QObject *>());
    }
    return nullptr;
}

void TestBluetoothDeviceModel::listsPairedDevices()
{
    QCOMPARE(names(), QStringList({ QStringLiteral("Headphones"), QStringLiteral("Laptop") }));
    QCOMPARE(m_model->nearbyCount(), 0);
    QCOMPARE(deviceAt(Headphones)->type(), QStringLiteral("headphones"));
    QCOMPARE(deviceAt(Headphones)->state(), BluetoothDevice::Disconnected);
    QCOMPARE(deviceAt(Laptop)->type(), QStringLiteral("computer"));
    QCOMPARE(deviceAt(Laptop)->state(), BluetoothDevice::Connected);
    QVERIFY(deviceAt(Laptop)->audioCapable());
}

void TestBluetoothDeviceModel::searchListsNamedDevicesAudioFirst()
{
    m_model->startDiscovery();
    QVERIFY(m_model->discovering());
    QTRY_VERIFY(m_mock->calls.contains(QStringLiteral("StartDiscovery ") + Adapter));
    QCOMPARE(m_mock->discoveryFilter.value(QStringLiteral("Transport")).toString(), QStringLiteral("bredr"));

    m_mock->addObject(Phone, device(QStringLiteral("Phone"), QStringLiteral("phone"), false, false, {}, true));
    m_mock->addObject(Speaker, device(QStringLiteral("Speaker"), QStringLiteral("audio-card"), false, false, {}, true));
    m_mock->addObject(Unnamed, device(QStringLiteral("00-00-00-00-00-06"), QString(), false, false, {}, true));
    m_mock->setProperty(OldPhone, DeviceInterface, QStringLiteral("RSSI"), QVariant::fromValue<qint16>(-80));
    QTRY_COMPARE(names(), QStringList({ QStringLiteral("Headphones"), QStringLiteral("Laptop"),
                                        QStringLiteral("Speaker"), QStringLiteral("Phone"),
                                        QStringLiteral("Old phone") }));
    QCOMPARE(m_model->nearbyCount(), 3);
    QCOMPARE(deviceAt(Speaker)->type(), QStringLiteral("speaker"));

    m_mock->setProperty(Unnamed, DeviceInterface, QStringLiteral("Alias"), QStringLiteral("Keyboard"));
    m_mock->setProperty(Unnamed, DeviceInterface, QStringLiteral("Name"), QStringLiteral("Keyboard"));
    QTRY_COMPARE(m_model->nearbyCount(), 4);
    QCOMPARE(names().last(), QStringLiteral("Keyboard"));

    m_model->stopDiscovery();
    QVERIFY(!m_model->discovering());
    QTRY_VERIFY(m_mock->calls.contains(QStringLiteral("StopDiscovery ") + Adapter));

    m_model->startDiscovery();
    QCOMPARE(m_model->nearbyCount(), 0);
}

void TestBluetoothDeviceModel::searchStopsWhenModelIsDestroyed()
{
    m_model->startDiscovery();
    QTRY_VERIFY(m_mock->property(Adapter, QStringLiteral("org.bluez.Adapter1"), QStringLiteral("Discovering")).toBool());
    m_model.reset();
    QTRY_VERIFY(m_mock->calls.contains(QStringLiteral("StopDiscovery ") + Adapter));
}

void TestBluetoothDeviceModel::searchStopsWhenStartReplyComesLate()
{
    m_mock->delayStartDiscovery = true;
    m_model->startDiscovery();
    QTRY_VERIFY(m_mock->calls.contains(QStringLiteral("StartDiscovery ") + Adapter));
    m_model.reset();
    m_mock->finishStartDiscovery();
    QTRY_VERIFY(m_mock->calls.contains(QStringLiteral("StopDiscovery ") + Adapter));
}

void TestBluetoothDeviceModel::pairTrustsAndConnects()
{
    m_model->startDiscovery();
    QTRY_VERIFY(m_mock->calls.contains(QStringLiteral("StartDiscovery ") + Adapter));
    m_mock->addObject(Speaker, device(QStringLiteral("Speaker"), QStringLiteral("audio-card"), false, false, {}, true));
    QTRY_VERIFY(deviceAt(Speaker));

    m_model->pair(Speaker);
    QCOMPARE(deviceAt(Speaker)->state(), BluetoothDevice::Pairing);
    QVERIFY(!m_model->discovering());
    QTRY_COMPARE(deviceAt(Speaker)->state(), BluetoothDevice::Connected);
    QVERIFY(deviceAt(Speaker)->paired());
    QCOMPARE(deviceAt(Speaker)->error(), BluetoothDevice::NoError);
    QVERIFY(m_mock->property(Speaker, DeviceInterface, QStringLiteral("Trusted")).toBool());
    QVERIFY(m_mock->calls.contains(QStringLiteral("StopDiscovery ") + Adapter));
    QCOMPARE(names(), QStringList({ QStringLiteral("Headphones"), QStringLiteral("Laptop"),
                                    QStringLiteral("Speaker") }));
    QCOMPARE(m_model->nearbyCount(), 0);
}

void TestBluetoothDeviceModel::pairConnectsAudioDevicesOnly()
{
    m_model->startDiscovery();
    m_mock->addObject(Phone, device(QStringLiteral("Phone"), QStringLiteral("phone"), false, false, {}, true));
    QTRY_VERIFY(deviceAt(Phone));

    m_model->pair(Phone);
    QTRY_VERIFY(deviceAt(Phone)->paired());
    QTRY_COMPARE(deviceAt(Phone)->state(), BluetoothDevice::Disconnected);
    QCOMPARE(deviceAt(Phone)->error(), BluetoothDevice::NoError);
    QVERIFY(m_mock->property(Phone, DeviceInterface, QStringLiteral("Trusted")).toBool());
    QVERIFY(!m_mock->calls.contains(QStringLiteral("Connect ") + Phone));
}

void TestBluetoothDeviceModel::pairFailure()
{
    m_mock->failPair.insert(OldPhone);
    m_model->startDiscovery();
    m_mock->setProperty(OldPhone, DeviceInterface, QStringLiteral("RSSI"), QVariant::fromValue<qint16>(-70));
    QTRY_VERIFY(deviceAt(OldPhone));

    m_model->pair(OldPhone);
    QTRY_COMPARE(deviceAt(OldPhone)->error(), BluetoothDevice::PairFailed);
    QCOMPARE(deviceAt(OldPhone)->state(), BluetoothDevice::Disconnected);
    QVERIFY(!deviceAt(OldPhone)->paired());
    QVERIFY(!m_mock->calls.contains(QStringLiteral("Connect ") + OldPhone));
}

void TestBluetoothDeviceModel::connectFailure()
{
    m_mock->failConnect.insert(Headphones);
    m_model->connectDevice(Headphones);
    QCOMPARE(deviceAt(Headphones)->state(), BluetoothDevice::Connecting);
    QTRY_COMPARE(deviceAt(Headphones)->error(), BluetoothDevice::ConnectFailed);
    QCOMPARE(deviceAt(Headphones)->state(), BluetoothDevice::Disconnected);

    m_mock->failConnect.clear();
    m_model->connectDevice(Headphones);
    QCOMPARE(deviceAt(Headphones)->error(), BluetoothDevice::NoError);
    QTRY_COMPARE(deviceAt(Headphones)->state(), BluetoothDevice::Connected);
}

void TestBluetoothDeviceModel::connectAudioOfConnectedDevice()
{
    m_model->connectDevice(Laptop);
    QCOMPARE(deviceAt(Laptop)->state(), BluetoothDevice::Connecting);
    QTRY_VERIFY(deviceAt(Laptop)->audio());
    QTRY_COMPARE(deviceAt(Laptop)->state(), BluetoothDevice::Connected);
    QVERIFY(m_mock->calls.contains(QStringLiteral("ConnectProfile ") + Laptop));
    QVERIFY(!m_mock->calls.contains(QStringLiteral("Connect ") + Laptop));
}

void TestBluetoothDeviceModel::disconnectDevice()
{
    m_model->disconnectDevice(Laptop);
    QCOMPARE(deviceAt(Laptop)->state(), BluetoothDevice::Disconnecting);
    QTRY_COMPARE(deviceAt(Laptop)->state(), BluetoothDevice::Disconnected);
    QVERIFY(m_mock->calls.contains(QStringLiteral("Disconnect ") + Laptop));
}

void TestBluetoothDeviceModel::forgetDevice()
{
    QPointer<BluetoothDevice> headphones = deviceAt(Headphones);
    m_model->forget(Headphones);
    QTRY_COMPARE(names(), QStringList({ QStringLiteral("Laptop") }));
    QVERIFY(m_mock->calls.contains(QStringLiteral("RemoveDevice ") + Adapter));
    QVERIFY(headphones.isNull());
}

void TestBluetoothDeviceModel::showsAudioDevice()
{
    const QString transport = Laptop + QStringLiteral("/sep1/fd0");
    const QString sinkTransport = Headphones + QStringLiteral("/sep2/fd1");
    m_mock->addObject(sinkTransport, { { QStringLiteral("org.bluez.MediaTransport1"), {
        { QStringLiteral("UUID"), A2dpSink },
        { QStringLiteral("Device"), QVariant::fromValue(QDBusObjectPath(Headphones)) } } } });
    m_mock->addObject(transport, { { QStringLiteral("org.bluez.MediaTransport1"), {
        { QStringLiteral("UUID"), A2dpSource },
        { QStringLiteral("Device"), QVariant::fromValue(QDBusObjectPath(Laptop)) } } } });
    QTRY_COMPARE(m_model->audioDevice(), QStringLiteral("Laptop"));
    QVERIFY(deviceAt(Laptop)->audio());
    QVERIFY(!deviceAt(Headphones)->audio());

    m_mock->removeObject(transport);
    QTRY_COMPARE(m_model->audioDevice(), QString());
    QVERIFY(!deviceAt(Laptop)->audio());
}

QTEST_GUILESS_MAIN(TestBluetoothDeviceModel)

#include "tst_bluetoothdevicemodel.moc"
