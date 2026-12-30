// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "common/clipboardmode.h"

#ifdef QT_DBUS_LIB

#include <QDBusConnection>
#include <QDBusServiceWatcher>
#include <QLoggingCategory>
#include <QObject>
#include <QStringList>
#include <QVariant>
#include <QVariantMap>

Q_DECLARE_LOGGING_CATEGORY(logClipboardGnome)

constexpr int gnomeClipboardTypeClipboard = 0;
constexpr int gnomeClipboardTypePrimary = 1;
constexpr int gnomeClipboardTypeBoth = 2;

inline int gnomeClipboardType(ClipboardMode mode)
{
    return mode == ClipboardMode::Selection ? gnomeClipboardTypePrimary : gnomeClipboardTypeClipboard;
}

QVariant unwrapDbusValue(QVariant value);

class GnomeClipboardExtensionClient final : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "com.github.hluk.CopyQ.GnomeClipboardClient1")
public:
    explicit GnomeClipboardExtensionClient(QObject *parent);
    ~GnomeClipboardExtensionClient() override;

    bool isConnected() const;
    bool isRegisteredWithExtension() const { return m_registeredWithExtension; }

    void registerClipboardTypes(int clipboardTypes);
    void unregisterClipboardTypes();

    QStringList fetchClipboardFormats(ClipboardMode mode) const;
    QVariantMap fetchClipboardData(ClipboardMode mode, const QStringList &formats) const;
    void setClipboardData(ClipboardMode mode, const QString &format, const QVariant &value);

    static QString diagnosticStatus();

signals:
    void clipboardChanged(int clipboardType);

public slots:
    Q_SCRIPTABLE void ClipboardChanged(int clipboardType)
    {
        emit clipboardChanged(clipboardType);
    }

private:
    explicit GnomeClipboardExtensionClient(QObject *parent, bool registerObject);
    QStringList fetchClipboardFormats(ClipboardMode mode, QString *errorMessage, int timeoutMs) const;

    void registerClient();
    void unregisterClient();
    void onServiceRegistered(const QString &name);
    void onServiceUnregistered(const QString &name);

    QDBusConnection m_connection;
    QDBusServiceWatcher m_serviceWatcher;
    int m_clipboardTypes = gnomeClipboardTypeClipboard;
    bool m_registeredObject = false;
    bool m_registeredWithExtension = false;
    bool m_serviceWatcherReady = false;
    QString m_serviceWatcherError;
};

#endif
