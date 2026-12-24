/*
    SPDX-FileCopyrightText: 2026 Méven Car <meven@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QList>
#include <QStringList>
#include <QTemporaryDir>
#include <qqmlregistration.h>

#include <memory>
#include <optional>

class QDBusMessage;
class QDBusServiceWatcher;

/**
 * The KDE Connect devices for a clipboard history entry: the paired reachable ones, the paired
 * unreachable ones, the reachable ones to pair, then the ones that share their clipboard automatically.
 * Empty while the KDE Connect daemon is not running.
 */
class KdeConnectDevices : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // True when a listed device is reachable and does not share its clipboard automatically.
    Q_PROPERTY(bool available READ isAvailable NOTIFY availableChanged)

public:
    enum Role {
        DeviceIdRole = Qt::UserRole + 1,
        PairedRole,
        ReachableRole,
        SharesClipboardRole,
    };
    Q_ENUM(Role)

    explicit KdeConnectDevices(QObject *parent = nullptr);
    ~KdeConnectDevices() override;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool isAvailable() const;

    // Sends a history entry: its text goes to the clipboard of the device, its files and images to the
    // download folder. A device that is not paired is asked to pair first, and gets the entry then.
    Q_INVOKABLE void sendItem(const QString &deviceId, const QString &uuid);

Q_SIGNALS:
    void availableChanged();

private Q_SLOTS:
    void refresh();
    void onPluginsChanged(const QDBusMessage &message);

private:
    struct Device {
        QString id;
        QString name;
        bool paired = false;
        bool reachable = false;
        bool sharesClipboard = false;
    };

    struct Content {
        QString text;
        QStringList fileUrls;
    };

    std::optional<Content> itemContent(const QString &uuid);
    QString imageCopy(const QString &uuid, const QString &imagePath);
    void readClipboardSharing(quint64 serial, QList<Device> devices);
    void setDevices(QList<Device> devices);
    void shareContent(const QString &deviceId, const Content &content);
    void sendPendingContent(const QString &deviceId);

    QDBusServiceWatcher *m_serviceWatcher;
    QList<Device> m_devices;
    // Whether each paired device shares its clipboard automatically, read when it was last reachable.
    QHash<QString, bool> m_sharesClipboard;
    struct PendingContent {
        Content content;
        quint64 serial = 0;
    };
    QHash<QString, PendingContent> m_pendingContents; // by device id, for the devices asked to pair
    quint64 m_pendingSerial = 0; // a pairing timeout only drops the content it was started for
    std::unique_ptr<QTemporaryDir> m_imageDir; // copies of history images, with a file type suffix
    quint64 m_refreshSerial = 0; // the reply of an older refresh is dropped
};
