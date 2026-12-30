// SPDX-License-Identifier: GPL-3.0-or-later

#include "common/gnomeclipboard.h"

#ifdef QT_DBUS_LIB

#include <QDBusArgument>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusVariant>
#include <QMetaType>

namespace {

const auto gnomeClipboardService = QStringLiteral("com.github.hluk.copyq.GnomeClipboard");
const auto gnomeClipboardPath = QStringLiteral("/com/github/hluk/copyq/GnomeClipboard");
const auto gnomeClipboardInterface = QStringLiteral("com.github.hluk.CopyQ.GnomeClipboard1");
const auto gnomeClipboardClientPath = QStringLiteral("/com/github/hluk/copyq/GnomeClipboardClient");

QVariantMap variantToMap(const QVariant &value)
{
    if (value.canConvert<QVariantMap>())
        return value.toMap();

    if (value.userType() == qMetaTypeId<QDBusArgument>()) {
        const auto argument = value.value<QDBusArgument>();
        if (argument.currentType() == QDBusArgument::MapType) {
            QVariantMap map;
            argument.beginMap();
            while (!argument.atEnd()) {
                QString key;
                QVariant entryValue;
                argument.beginMapEntry();
                argument >> key >> entryValue;
                argument.endMapEntry();
                map.insert(key, unwrapDbusValue(entryValue));
            }
            argument.endMap();
            return map;
        }
    }

    return {};
}

} // namespace

Q_LOGGING_CATEGORY(logClipboardGnome, "copyq.clipboard.gnome")

QVariant unwrapDbusValue(QVariant value)
{
    if (value.canConvert<QDBusVariant>())
        value = value.value<QDBusVariant>().variant();

    if (value.userType() == QMetaType::QByteArray)
        return value;

    if (value.canConvert<QByteArray>()) {
        const auto bytes = value.toByteArray();
        if (!bytes.isNull())
            return bytes;
    }

    if (value.userType() == qMetaTypeId<QDBusArgument>()) {
        const auto argument = value.value<QDBusArgument>();
        if (argument.currentType() == QDBusArgument::VariantType) {
            QVariant nested;
            argument >> nested;
            return unwrapDbusValue(nested);
        }
        if (argument.currentType() == QDBusArgument::ArrayType) {
            QByteArray bytes;
            argument.beginArray();
            while (!argument.atEnd()) {
                QVariant element;
                argument >> element;
                bytes.append(static_cast<char>(element.toUInt()));
            }
            argument.endArray();
            return bytes;
        }
    }

    return value;
}

GnomeClipboardExtensionClient::GnomeClipboardExtensionClient(QObject *parent)
    : GnomeClipboardExtensionClient(parent, true)
{
}

GnomeClipboardExtensionClient::GnomeClipboardExtensionClient(QObject *parent, bool registerObject)
    : QObject(parent)
    , m_connection(QDBusConnection::sessionBus())
    , m_serviceWatcher(
            gnomeClipboardService, m_connection,
            QDBusServiceWatcher::WatchForRegistration
            | QDBusServiceWatcher::WatchForUnregistration,
            this)
{
    if (!m_connection.isConnected()) {
        if (registerObject) {
            qCWarning(logClipboardGnome)
                << "Failed to register GNOME clipboard client: DBus is not available";
        }
        return;
    }

    if (registerObject) {
        m_registeredObject = m_connection.registerObject(
            gnomeClipboardClientPath, this, QDBusConnection::ExportScriptableSlots);
        if (!m_registeredObject) {
            const auto error = m_connection.lastError();
            qCInfo(logClipboardGnome)
                << "Failed to register GNOME clipboard client:"
                << error.name() << "-" << error.message();
        }

        connect(&m_serviceWatcher, &QDBusServiceWatcher::serviceRegistered,
                this, &GnomeClipboardExtensionClient::onServiceRegistered);
        connect(&m_serviceWatcher, &QDBusServiceWatcher::serviceUnregistered,
                this, &GnomeClipboardExtensionClient::onServiceUnregistered);
    }

    if (m_connection.interface()) {
        const QDBusReply<bool> registered =
            m_connection.interface()->isServiceRegistered(gnomeClipboardService);
        m_serviceWatcherReady = registered.isValid() && registered.value();
        if (!registered.isValid())
            m_serviceWatcherError = registered.error().message();
    } else {
        m_serviceWatcherError = QStringLiteral("D-Bus interface is not available");
    }
}

GnomeClipboardExtensionClient::~GnomeClipboardExtensionClient()
{
    unregisterClient();
    if (m_registeredObject)
        m_connection.unregisterObject(gnomeClipboardClientPath);
}

bool GnomeClipboardExtensionClient::isConnected() const
{
    return m_registeredObject && m_connection.isConnected() && m_serviceWatcherReady;
}

void GnomeClipboardExtensionClient::registerClipboardTypes(int clipboardTypes)
{
    m_clipboardTypes = clipboardTypes;
    if (m_serviceWatcherReady)
        registerClient();
}

void GnomeClipboardExtensionClient::unregisterClipboardTypes()
{
    unregisterClient();
}

QStringList GnomeClipboardExtensionClient::fetchClipboardFormats(ClipboardMode mode) const
{
    QString error;
    const auto formats = fetchClipboardFormats(mode, &error, -1);
    if (!error.isEmpty()) {
        qCWarning(logClipboardGnome)
            << "Failed to fetch clipboard formats from GNOME extension:" << error;
    }
    return formats;
}

QStringList GnomeClipboardExtensionClient::fetchClipboardFormats(
    ClipboardMode mode, QString *errorMessage, int timeoutMs) const
{
    if (errorMessage)
        errorMessage->clear();
    if (!m_serviceWatcherReady)
        return {};

    auto message = QDBusMessage::createMethodCall(
        gnomeClipboardService, gnomeClipboardPath, gnomeClipboardInterface,
        QStringLiteral("GetClipboardFormats"));
    message << gnomeClipboardType(mode);
    const QDBusMessage reply = m_connection.call(message, QDBus::Block, timeoutMs);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("%1 - %2")
                .arg(reply.errorName(), reply.errorMessage());
        }
        return {};
    }

    const auto arguments = reply.arguments();
    if (arguments.isEmpty() || !arguments.first().canConvert<QStringList>()) {
        if (errorMessage)
            *errorMessage = QStringLiteral("invalid reply");
        return {};
    }
    return arguments.first().toStringList();
}

QVariantMap GnomeClipboardExtensionClient::fetchClipboardData(
    ClipboardMode mode, const QStringList &formats) const
{
    if (!m_serviceWatcherReady)
        return {};

    auto message = QDBusMessage::createMethodCall(
        gnomeClipboardService, gnomeClipboardPath, gnomeClipboardInterface,
        QStringLiteral("GetClipboardData"));
    message << gnomeClipboardType(mode) << formats;
    const QDBusMessage reply = m_connection.call(message);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        qCWarning(logClipboardGnome)
            << "Failed to fetch clipboard data from GNOME extension:"
            << reply.errorName() << "-" << reply.errorMessage();
        return {};
    }

    const auto arguments = reply.arguments();
    if (arguments.isEmpty()) {
        qCWarning(logClipboardGnome)
            << "Failed to fetch clipboard data from GNOME extension: empty reply";
        return {};
    }

    auto data = variantToMap(arguments.first());
    for (auto it = data.begin(); it != data.end(); ++it)
        it.value() = unwrapDbusValue(it.value());
    return data;
}

void GnomeClipboardExtensionClient::setClipboardData(
    ClipboardMode mode, const QString &format, const QVariant &value)
{
    if (!m_serviceWatcherReady)
        return;

    auto message = QDBusMessage::createMethodCall(
        gnomeClipboardService, gnomeClipboardPath, gnomeClipboardInterface,
        QStringLiteral("SetClipboardData"));
    message << gnomeClipboardType(mode) << format << QVariant::fromValue(QDBusVariant(value));
    QDBusReply<void> reply = m_connection.call(message);
    if (!reply.isValid()) {
        qCWarning(logClipboardGnome)
            << "Failed to set clipboard data through GNOME extension:"
            << format << reply.error().name() << "-" << reply.error().message();
    }
}

QString GnomeClipboardExtensionClient::diagnosticStatus()
{
    GnomeClipboardExtensionClient client(nullptr, false);
    if (!client.m_connection.isConnected())
        return QStringLiteral("unavailable (no D-Bus session bus)");
    if (!client.m_serviceWatcherError.isEmpty()) {
        return QStringLiteral("availability unknown (%1)")
            .arg(client.m_serviceWatcherError);
    }
    if (!client.m_serviceWatcherReady)
        return QStringLiteral("not available (service is not running)");

    QString error;
    client.fetchClipboardFormats(ClipboardMode::Clipboard, &error, 1000);
    if (!error.isEmpty())
        return QStringLiteral("available but not working (%1)").arg(error);
    return QStringLiteral("available and working");
}

void GnomeClipboardExtensionClient::registerClient()
{
    auto message = QDBusMessage::createMethodCall(
        gnomeClipboardService, gnomeClipboardPath, gnomeClipboardInterface,
        QStringLiteral("RegisterClipboardClient"));
    message << m_clipboardTypes;
    QDBusReply<void> reply = m_connection.call(message);
    if (!reply.isValid()) {
        m_registeredWithExtension = false;
        qCWarning(logClipboardGnome)
            << "Failed to register with GNOME extension service:"
            << reply.error().name() << "-" << reply.error().message();
    } else {
        m_registeredWithExtension = true;
        qCDebug(logClipboardGnome)
            << "Registered with GNOME extension service, clipboardTypes:"
            << m_clipboardTypes;
    }
}

void GnomeClipboardExtensionClient::unregisterClient()
{
    if (!m_registeredWithExtension)
        return;

    auto message = QDBusMessage::createMethodCall(
        gnomeClipboardService, gnomeClipboardPath, gnomeClipboardInterface,
        QStringLiteral("UnregisterClipboardClient"));
    QDBusReply<void> reply = m_connection.call(message);
    if (!reply.isValid()) {
        qCWarning(logClipboardGnome)
            << "Failed to unregister from GNOME extension service:"
            << reply.error().message();
    } else {
        m_registeredWithExtension = false;
    }
}

void GnomeClipboardExtensionClient::onServiceRegistered(const QString &name)
{
    if (name == gnomeClipboardService) {
        m_serviceWatcherReady = true;
        m_serviceWatcherError.clear();
        registerClient();
    }
}

void GnomeClipboardExtensionClient::onServiceUnregistered(const QString &name)
{
    if (name == gnomeClipboardService) {
        m_serviceWatcherReady = false;
        m_registeredWithExtension = false;
    }
}

#endif
