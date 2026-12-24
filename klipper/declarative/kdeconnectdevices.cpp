/*
    SPDX-FileCopyrightText: 2026 Méven Car <meven@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "kdeconnectdevices.h"

#include "historyitem.h"
#include "historymodel.h"

#include <QCollator>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <chrono>
#include <memory>

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{
const QString s_service = u"org.kde.kdeconnect"_s;
const QString s_daemonPath = u"/modules/kdeconnect"_s;
const QString s_daemonInterface = u"org.kde.kdeconnect.daemon"_s;
const QString s_deviceInterface = u"org.kde.kdeconnect.device"_s;
const QString s_shareInterface = u"org.kde.kdeconnect.device.share"_s;
const QString s_clipboardInterface = u"org.kde.kdeconnect.device.clipboard"_s;
const QString s_sharePlugin = u"kdeconnect_share"_s;
// Longer than the 30 s that KDE Connect gives the other device to accept a pairing request.
constexpr auto s_pairingWait = 60s;

QString devicePath(const QString &deviceId)
{
    return s_daemonPath + u"/devices/" + deviceId;
}

using DeviceNames = QMap<QString, QString>; // name by device id

QDBusPendingCall callDeviceNames(bool onlyReachable, bool onlyPaired)
{
    QDBusMessage message = QDBusMessage::createMethodCall(s_service, s_daemonPath, s_daemonInterface, u"deviceNames"_s);
    message << onlyReachable << onlyPaired;
    // Without KDE Connect running the call fails and the model stays empty.
    message.setAutoStartService(false);
    return QDBusConnection::sessionBus().asyncCall(message);
}
}

KdeConnectDevices::KdeConnectDevices(QObject *parent)
    : QAbstractListModel(parent)
    , m_serviceWatcher(new QDBusServiceWatcher(s_service,
                                               QDBusConnection::sessionBus(),
                                               QDBusServiceWatcher::WatchForRegistration | QDBusServiceWatcher::WatchForUnregistration,
                                               this))
{
    qDBusRegisterMetaType<DeviceNames>();

    connect(m_serviceWatcher, &QDBusServiceWatcher::serviceRegistered, this, &KdeConnectDevices::refresh);
    connect(m_serviceWatcher, &QDBusServiceWatcher::serviceUnregistered, this, [this] {
        m_pendingContents.clear();
        setDevices({});
    });
    // Emitted when a device appears, goes or changes its pairing.
    QDBusConnection::sessionBus().connect(s_service, s_daemonPath, s_daemonInterface, u"deviceListChanged"_s, this, SLOT(refresh()));
    // The empty path matches every device.
    QDBusConnection::sessionBus().connect(s_service, QString(), s_deviceInterface, u"pluginsChanged"_s, this, SLOT(onPluginsChanged(QDBusMessage)));
    QDBusConnection::sessionBus().connect(s_service, QString(), s_clipboardInterface, u"autoShareDisabledChanged"_s, this, SLOT(refresh()));
    refresh();
}

KdeConnectDevices::~KdeConnectDevices() = default;

int KdeConnectDevices::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_devices.size());
}

QVariant KdeConnectDevices::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const Device &device = m_devices.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
        return device.name;
    case DeviceIdRole:
        return device.id;
    case PairedRole:
        return device.paired;
    case ReachableRole:
        return device.reachable;
    case SharesClipboardRole:
        return device.sharesClipboard;
    }
    return {};
}

QHash<int, QByteArray> KdeConnectDevices::roleNames() const
{
    return {
        {Qt::DisplayRole, "name"},
        {DeviceIdRole, "deviceId"},
        {PairedRole, "paired"},
        {ReachableRole, "reachable"},
        {SharesClipboardRole, "sharesClipboard"},
    };
}

bool KdeConnectDevices::isAvailable() const
{
    return std::ranges::any_of(m_devices, [](const Device &device) {
        return device.reachable && !device.sharesClipboard;
    });
}

void KdeConnectDevices::refresh()
{
    const quint64 serial = ++m_refreshSerial;
    auto *reachableWatcher = new QDBusPendingCallWatcher(callDeviceNames(true, false), this);
    connect(reachableWatcher, &QDBusPendingCallWatcher::finished, this, [this, serial](QDBusPendingCallWatcher *watcher) {
        watcher->deleteLater();
        const QDBusPendingReply<DeviceNames> reachableReply = *watcher;
        if (serial != m_refreshSerial) {
            return;
        }
        if (reachableReply.isError()) {
            setDevices({});
            return;
        }
        auto *pairedWatcher = new QDBusPendingCallWatcher(callDeviceNames(false, true), this);
        connect(pairedWatcher, &QDBusPendingCallWatcher::finished, this, [this, serial, reachable = reachableReply.value()](QDBusPendingCallWatcher *watcher) {
            watcher->deleteLater();
            const QDBusPendingReply<DeviceNames> pairedReply = *watcher;
            if (serial != m_refreshSerial) {
                return;
            }
            const DeviceNames paired = pairedReply.isError() ? DeviceNames() : pairedReply.value();
            QList<Device> devices;
            for (const auto &[id, name] : paired.asKeyValueRange()) {
                devices.append({id, name, true, reachable.contains(id)});
            }
            for (const auto &[id, name] : reachable.asKeyValueRange()) {
                if (!paired.contains(id)) {
                    devices.append({id, name, false, true});
                }
            }
            readClipboardSharing(serial, std::move(devices));
        });
    });
}

void KdeConnectDevices::readClipboardSharing(quint64 serial, QList<Device> devices)
{
    // The clipboard plugin is loaded only on the paired reachable devices.
    struct Pending {
        QList<Device> devices;
        int replies = 0;
    };
    auto pending = std::make_shared<Pending>(std::move(devices));
    for (qsizetype i = 0; i < pending->devices.size(); ++i) {
        Device &device = pending->devices[i];
        if (!device.paired || !device.reachable) {
            device.sharesClipboard = device.paired && m_sharesClipboard.value(device.id);
            continue;
        }
        QDBusMessage message = QDBusMessage::createMethodCall(s_service, devicePath(device.id) + u"/clipboard", u"org.freedesktop.DBus.Properties"_s, u"Get"_s);
        message << s_clipboardInterface << u"isAutoShareDisabled"_s;
        ++pending->replies;
        auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, serial, pending, i](QDBusPendingCallWatcher *watcher) {
            watcher->deleteLater();
            const QDBusPendingReply<QDBusVariant> reply = *watcher;
            // Without the clipboard plugin the call fails, and the device does not share its clipboard.
            Device &device = pending->devices[i];
            device.sharesClipboard = !reply.isError() && !reply.value().variant().toBool();
            m_sharesClipboard.insert(device.id, device.sharesClipboard);
            if (--pending->replies == 0 && serial == m_refreshSerial) {
                setDevices(std::move(pending->devices));
            }
        });
    }
    if (pending->replies == 0) {
        setDevices(std::move(pending->devices));
    }
}

void KdeConnectDevices::setDevices(QList<Device> devices)
{
    for (const Device &device : std::as_const(devices)) {
        if (device.paired && device.reachable && m_pendingContents.contains(device.id)) {
            sendPendingContent(device.id);
        }
    }
    // Paired and reachable first, then paired, then the ones to pair, then the ones that share their
    // clipboard automatically, each group by name.
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    const auto rank = [](const Device &device) {
        if (device.sharesClipboard) {
            return 3;
        }
        return device.paired ? (device.reachable ? 0 : 1) : 2;
    };
    std::ranges::sort(devices, [&](const Device &a, const Device &b) {
        if (rank(a) != rank(b)) {
            return rank(a) < rank(b);
        }
        return collator.compare(a.name, b.name) < 0;
    });

    const bool wasAvailable = isAvailable();
    beginResetModel();
    m_devices = std::move(devices);
    endResetModel();
    if (isAvailable() != wasAvailable) {
        Q_EMIT availableChanged();
    }
}

void KdeConnectDevices::sendItem(const QString &deviceId, const QString &uuid)
{
    const auto device = std::ranges::find(m_devices, deviceId, &Device::id);
    if (device == m_devices.cend() || !device->reachable || device->sharesClipboard) {
        return;
    }
    const std::optional<Content> content = itemContent(uuid);
    if (!content) {
        return;
    }
    if (device->paired) {
        shareContent(deviceId, *content);
        return;
    }

    const quint64 serial = ++m_pendingSerial;
    m_pendingContents.insert(deviceId, {*content, serial});
    QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(s_service, devicePath(deviceId), s_deviceInterface, u"requestPairing"_s));
    QTimer::singleShot(s_pairingWait, this, [this, deviceId, serial] {
        if (m_pendingContents.value(deviceId).serial == serial) {
            m_pendingContents.remove(deviceId);
        }
    });
}

std::optional<KdeConnectDevices::Content> KdeConnectDevices::itemContent(const QString &uuid)
{
    const std::shared_ptr<HistoryModel> model = HistoryModel::self();
    const QModelIndex index = model->index(model->indexOf(uuid));
    if (!index.isValid()) {
        return std::nullopt;
    }
    switch (HistoryItemType(index.data(HistoryModel::TypeIntRole).toInt())) {
    case HistoryItemType::Url: {
        Content content;
        QStringList otherAddresses;
        // The display text holds the addresses separated by spaces.
        const QStringList addresses = index.data(Qt::DisplayRole).toString().split(u' ', Qt::SkipEmptyParts);
        for (const QString &address : addresses) {
            const QUrl url(address);
            if (url.isLocalFile() && QFileInfo(url.toLocalFile()).isFile()) {
                content.fileUrls.append(url.toString());
            } else {
                otherAddresses.append(address);
            }
        }
        // Folders and remote addresses go as text.
        content.text = otherAddresses.join(u'\n');
        return content;
    }
    case HistoryItemType::Image: {
        const QString copy = imageCopy(uuid, index.data(HistoryModel::ImageUrlRole).toUrl().toLocalFile());
        if (copy.isEmpty()) {
            return std::nullopt;
        }
        return Content{{}, {QUrl::fromLocalFile(copy).toString()}};
    }
    default:
        return Content{index.data(Qt::DisplayRole).toString(), {}};
    }
}

QString KdeConnectDevices::imageCopy(const QString &uuid, const QString &imagePath)
{
    if (!m_imageDir) {
        m_imageDir = std::make_unique<QTemporaryDir>();
    }
    if (imagePath.isEmpty() || !m_imageDir->isValid()) {
        return {};
    }
    // One copy per entry, kept until plasmashell exits, as the daemon reads it while it sends.
    const QDir dir(m_imageDir->filePath(uuid));
    const QStringList existing = dir.entryList(QDir::Files);
    if (!existing.isEmpty()) {
        return dir.filePath(existing.first());
    }
    // The device keeps the file name, so the name carries a date and the suffix of the image type.
    QString suffix = QMimeDatabase().mimeTypeForFile(imagePath).preferredSuffix();
    if (suffix.isEmpty()) {
        suffix = u"png"_s;
    }
    const QString copy = dir.filePath(u"clipboard-" + QDateTime::currentDateTime().toString(u"yyyyMMdd-HHmmss") + u'.' + suffix);
    if (!dir.mkpath(u"."_s) || !QFile::copy(imagePath, copy)) {
        return {};
    }
    return copy;
}

void KdeConnectDevices::shareContent(const QString &deviceId, const Content &content)
{
    const QString sharePath = devicePath(deviceId) + u"/share";
    if (!content.text.isEmpty()) {
        QDBusMessage message = QDBusMessage::createMethodCall(s_service, sharePath, s_shareInterface, u"shareText"_s);
        message << content.text;
        QDBusConnection::sessionBus().asyncCall(message);
    }
    if (!content.fileUrls.isEmpty()) {
        QDBusMessage message = QDBusMessage::createMethodCall(s_service, sharePath, s_shareInterface, u"shareUrls"_s);
        message << content.fileUrls;
        QDBusConnection::sessionBus().asyncCall(message);
    }
}

void KdeConnectDevices::sendPendingContent(const QString &deviceId)
{
    QDBusMessage message = QDBusMessage::createMethodCall(s_service, devicePath(deviceId), s_deviceInterface, u"hasPlugin"_s);
    message << s_sharePlugin;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, deviceId](QDBusPendingCallWatcher *watcher) {
        watcher->deleteLater();
        const QDBusPendingReply<bool> reply = *watcher;
        // Without the plugin yet, pluginsChanged tries again.
        if (reply.isError() || !reply.value() || !m_pendingContents.contains(deviceId)) {
            return;
        }
        shareContent(deviceId, m_pendingContents.value(deviceId).content);
        m_pendingContents.remove(deviceId);
    });
}

void KdeConnectDevices::onPluginsChanged(const QDBusMessage &message)
{
    // The share plugin of a device is loaded once the device is paired.
    const QString deviceId = message.path().section(u'/', -1);
    if (m_pendingContents.contains(deviceId)) {
        sendPendingContent(deviceId);
    }
    // The clipboard plugin can come or go too.
    refresh();
}

#include "moc_kdeconnectdevices.cpp"
