/*
    SPDX-FileCopyrightText: 2000, 2001, 2002 Carsten Pfeiffer <pfeiffer@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/
#include "urlgrabber.h"

#include <algorithm>

#include <netwm.h>

#include "klipper_debug.h"
#include <QFile>
#include <QIcon>
#include <QMenu>
#include <QMimeDatabase>
#include <QRegularExpression>
#include <QTimer>
#include <QUuid>

#include <KAcceleratorManager>
#include <KApplicationTrader>
#include <KIO/ApplicationLauncherJob>
#include <KLocalizedString>
#include <KNotificationJobUiDelegate>
#include <KService>
#include <KStringHandler>

#include "clipcommandprocess.h"
#include "klippersettings.h"

// TODO: script-interface?
#include "historycycler.h"
#include "historyitem.h"

URLGrabber::URLGrabber(QObject *parent)
    : QObject(parent)
    , m_myPopupKillTimer(new QTimer(this))
    , m_myPopupKillTimeout(8)
    , m_stripWhiteSpace(true)
{
    m_myPopupKillTimer->setSingleShot(true);
    connect(m_myPopupKillTimer, &QTimer::timeout, this, &URLGrabber::slotKillPopupMenu);
}

URLGrabber::~URLGrabber()
{
    qDeleteAll(m_myActions);
    m_myActions.clear();
}

void URLGrabber::invokeAction(HistoryItemConstPtr item)
{
    actionMenu(item, false);
}

bool URLGrabber::hasMatchingActions(HistoryItemConstPtr item) const
{
    const QString text = actionText(item);

    const QMimeType mimetype = urlMimeType(text);
    if (mimetype.isValid() && !KApplicationTrader::queryByMimeType(mimetype.name()).isEmpty()) {
        return true;
    }

    for (const ClipAction *action : m_myActions) {
        if (action->hasEnabledCommand() && action->match(text).hasMatch()) {
            return true;
        }
    }
    return false;
}

QString URLGrabber::actionText(const HistoryItemConstPtr &item) const
{
    QString text(item->text());
    if (m_stripWhiteSpace) {
        text = std::move(text).trimmed();
    }
    return text;
}

void URLGrabber::setActionList(const ActionList &list)
{
    qDeleteAll(m_myActions);
    m_myActions.clear();
    m_myActions = list;
}

QMimeType URLGrabber::urlMimeType(const QString &clipData) const
{
    if (!KlipperSettings::enableMagicMimeActions()) {
        return {};
    }
    QUrl url(clipData);
    if (!url.isValid()) {
        return {};
    }
    if (url.isRelative()) { // opening a relative path will just not work. what path should be used?
        return {};
    }
    if (url.isLocalFile()) {
        if (clipData == QLatin1String("//")) {
            return {};
        }
        if (!QFile::exists(url.toLocalFile())) {
            return {};
        }
    }

    // try to figure out if clipData contains a filename
    QMimeDatabase db;
    QMimeType mimetype = db.mimeTypeForUrl(url);

    // if clipboard contents starts with http, let's assume it's "text/html".
    // That is even if we've url like "http://www.kde.org/somescript.pl", we'll
    // still treat that as html page, because determining a mimetype using kio
    // might take a long time, and i want this function to be quick!
    if ((clipData.startsWith(QLatin1String("http://")) || clipData.startsWith(QLatin1String("https://"))) && mimetype.name() != QLatin1String("text/html")) {
        mimetype = db.mimeTypeForName(QStringLiteral("text/html"));
    }

    return mimetype.isDefault() ? QMimeType() : mimetype;
}

void URLGrabber::matchingMimeActions(const QString &clipData)
{
    // let's see if we found some reasonable mimetype.
    // If we do we'll populate menu with actions for apps
    // that can handle that mimetype
    const QMimeType mimetype = urlMimeType(clipData);
    if (mimetype.isValid()) {
        const KService::List lst = KApplicationTrader::queryByMimeType(mimetype.name());
        if (!lst.isEmpty()) {
            auto *action = new ClipAction(QString(), mimetype.comment());
            for (const KService::Ptr &service : lst) {
                action->addCommand(ClipCommand(QString(), service->name(), true, service->icon(), ClipCommand::IGNORE, service->storageId()));
            }
            m_myMatches.append(action);
        }
    }
}

const ActionList &URLGrabber::matchingActions(const QString &clipData, bool automatically_invoked)
{
    m_myMatches.clear();

    // now look for matches in custom user actions
    for (ClipAction *action : std::as_const(m_myActions)) {
        const QRegularExpressionMatch match = action->match(clipData);
        if (match.hasMatch() && action->hasEnabledCommand() && (action->automatic() || !automatically_invoked)) {
            action->setActionCapturedTexts(match.capturedTexts());
            m_myMatches.append(action);
        }
    }

    matchingMimeActions(clipData);

    return m_myMatches;
}

void URLGrabber::checkNewData(HistoryItemConstPtr item)
{
    actionMenu(item, true);
}

void URLGrabber::actionMenu(HistoryItemConstPtr item, bool automatically_invoked)
{
    if (!item) {
        qCWarning(KLIPPER_LOG, "Attempt to invoke URLGrabber without an item");
        return;
    }
    const QString text = actionText(item);
    const ActionList matchingActionsList = matchingActions(text, automatically_invoked);

    if (!matchingActionsList.isEmpty()) {
        m_myCommandMapper.clear();

        m_myPopupKillTimer->stop();

        m_myMenu.reset(new QMenu);
        m_myMenu->setWindowFlag(Qt::FramelessWindowHint, true);
        m_myMenu->setWindowFlag(Qt::Popup, false);
        m_myMenu->setObjectName(QStringLiteral("klipperActionPopup"));

        connect(m_myMenu.get(), &QMenu::triggered, this, &URLGrabber::slotItemSelected);

        for (ClipAction *clipAct : matchingActionsList) {
            m_myMenu->addSection(QIcon::fromTheme(QStringLiteral("klipper")), clipAct->description());
            QList<ClipCommand> cmdList = clipAct->commands();
            int listSize = cmdList.count();
            for (int i = 0; i < listSize; ++i) {
                ClipCommand command = cmdList.at(i);

                if (!command.isEnabled) {
                    continue;
                }

                QString item = command.description;
                if (item.isEmpty())
                    item = command.command;

                QString id = QUuid::createUuid().toString();
                auto *action = new QAction(m_myMenu.get());
                action->setData(id);
                action->setText(item);

                if (!command.icon.isEmpty())
                    action->setIcon(QIcon::fromTheme(command.icon));

                m_myCommandMapper.insert(id, qMakePair(clipAct, i));
                m_myMenu->addAction(action);
            }
        }
        m_myMenu->addSeparator();

        auto *cancelAction = new QAction(QIcon::fromTheme(QStringLiteral("dialog-cancel")), i18n("&Cancel"), m_myMenu.get());
        m_myMenu->addAction(cancelAction);
        KAcceleratorManager::manage(m_myMenu.get());
        m_myClipItem = item;

        if (m_myPopupKillTimeout > 0)
            m_myPopupKillTimer->start(1000 * m_myPopupKillTimeout);

        Q_EMIT sigPopup(m_myMenu.get());
    }
}

void URLGrabber::slotItemSelected(QAction *action)
{
    // If it's not a popup, we need to hide it manually.
    if (!m_myMenu->windowFlags().testFlag(Qt::Popup)) {
        m_myMenu->hide();
    }

    QString id = action->data().toString();

    if (id.isEmpty()) {
        qCDebug(KLIPPER_LOG) << "Klipper: no command associated";
        return;
    }

    // first is action ptr, second is command index
    QPair<ClipAction *, int> actionCommand = m_myCommandMapper.value(id);

    if (actionCommand.first)
        execute(actionCommand.first, actionCommand.second);
    else
        qCDebug(KLIPPER_LOG) << "Klipper: cannot find associated action";
}

void URLGrabber::execute(const ClipAction *action, int cmdIdx) const
{
    if (!action) {
        qCDebug(KLIPPER_LOG) << "Action object is null";
        return;
    }

    ClipCommand command = action->command(cmdIdx);

    if (command.isEnabled) {
        const QString text = actionText(m_myClipItem);
        if (!command.serviceStorageId.isEmpty()) {
            KService::Ptr service = KService::serviceByStorageId(command.serviceStorageId);
            auto *job = new KIO::ApplicationLauncherJob(service);
            job->setUrls({QUrl(text)});
            job->setUiDelegate(new KNotificationJobUiDelegate(KJobUiDelegate::AutoHandlingEnabled));
            job->start();
        } else {
            auto *proc = new ClipCommandProcess(*action, command, text, m_myClipItem);
            if (proc->program().isEmpty()) {
                delete std::exchange(proc, nullptr);
            } else {
                proc->start();
            }
        }
    }
}

void URLGrabber::loadSettings()
{
    m_stripWhiteSpace = KlipperSettings::stripWhiteSpace();
    m_myPopupKillTimeout = KlipperSettings::timeoutForActionPopups();

    qDeleteAll(m_myActions);
    m_myActions.clear();

    const KConfigGroup actions = KSharedConfig::openConfig(QStringLiteral("klipperrc"))->group(QStringLiteral("Actions"));
    for (int i = 0; actions.hasGroup(QStringLiteral("Action_%1").arg(i)); ++i) {
        const KConfigGroup action = actions.group(QStringLiteral("Action_%1").arg(i));
        m_myActions.append(new ClipAction(action));
    }
}

void URLGrabber::saveSettings() const
{
    KConfigGroup actions = KSharedConfig::openConfig(QStringLiteral("klipperrc"))->group(QStringLiteral("Actions"));

    int i = 0;
    for (ClipAction *action : std::as_const(m_myActions)) {
        action->save(actions.group(QStringLiteral("Action_%1").arg(i)));
        ++i;
    }
    // Reusing i from the previous loop, this deletes removed actions
    for (; actions.hasGroup(QStringLiteral("Action_%1").arg(i)); ++i) {
        actions.deleteGroup(QStringLiteral("Action_%1").arg(i));
    }
}

void URLGrabber::slotKillPopupMenu()
{
    if (!m_myMenu) {
        return;
    }

    if (m_myPopupKillTimeout > 0 && m_myMenu->isVisible() && m_myMenu->geometry().contains(QCursor::pos())) {
        m_myPopupKillTimer->start(1000 * m_myPopupKillTimeout);
        return;
    }

    m_myMenu.reset();
}

///////////////////////////////////////////////////////////////////////////
////////

ClipCommand::ClipCommand(const QString &_command,
                         const QString &_description,
                         bool _isEnabled,
                         const QString &_icon,
                         Output _output,
                         const QString &_serviceStorageId)
    : command(_command)
    , description(_description)
    , isEnabled(_isEnabled)
    , output(_output)
    , serviceStorageId(_serviceStorageId)
{
    if (!_icon.isEmpty())
        icon = _icon;
    else {
        // try to find suitable icon
        QString appName = command.section(QLatin1Char(' '), 0, 0);
        if (!appName.isEmpty()) {
            if (QIcon::hasThemeIcon(appName))
                icon = appName;
            else
                icon.clear();
        }
    }
}

ClipAction::ClipAction(const QString &regExp, const QString &description, bool automatic)
    : m_regexPattern(regExp)
    , m_myDescription(description)
    , m_automatic(automatic)
{
}

ClipAction::ClipAction(const KConfigGroup &group)
    : m_regexPattern(group.readEntry("Searchexp"))
    , m_myDescription(group.readEntry("Description"))
    , m_automatic(group.readEntry("Automatic", QVariant(true)).toBool())
{
    for (int i = 0; group.hasGroup(QStringLiteral("Command_%1").arg(i)); ++i) {
        const KConfigGroup commandGroup = group.group(QStringLiteral("Command_%1").arg(i));

        addCommand(ClipCommand(commandGroup.readPathEntry("Commandline", QString()),
                               commandGroup.readEntry("Description"), // i18n'ed
                               commandGroup.readEntry("Enabled", false),
                               commandGroup.readEntry("Icon"),
                               static_cast<ClipCommand::Output>(commandGroup.readEntry("Output", QVariant(ClipCommand::IGNORE)).toInt())));
    }
}

ClipAction::~ClipAction()
{
    m_myCommands.clear();
}

QRegularExpressionMatch ClipAction::match(const QString &text) const
{
    return QRegularExpression(m_regexPattern).match(text);
}

bool ClipAction::hasEnabledCommand() const
{
    return std::ranges::any_of(m_myCommands, &ClipCommand::isEnabled);
}

void ClipAction::addCommand(const ClipCommand &cmd)
{
    if (cmd.command.isEmpty() && cmd.serviceStorageId.isEmpty())
        return;

    m_myCommands.append(cmd);
}

void ClipAction::replaceCommand(int idx, const ClipCommand &cmd)
{
    if (idx < 0 || idx >= m_myCommands.count()) {
        qCDebug(KLIPPER_LOG) << "wrong command index given";
        return;
    }

    m_myCommands.replace(idx, cmd);
}

void ClipAction::save(KConfigGroup configGroup) const
{
    configGroup.writeEntry("Description", description());
    configGroup.writeEntry("Searchexp", actionRegexPattern());
    configGroup.writeEntry("Automatic", automatic());

    int i = 0;
    // now iterate over all commands of this action
    for (const ClipCommand &cmd : std::as_const(m_myCommands)) {
        KConfigGroup commandGroup = configGroup.group(QStringLiteral("Command_%1").arg(i));

        commandGroup.writePathEntry("Commandline", cmd.command);
        commandGroup.writeEntry("Description", cmd.description);
        commandGroup.writeEntry("Enabled", cmd.isEnabled);
        commandGroup.writeEntry("Icon", cmd.icon);
        commandGroup.writeEntry("Output", static_cast<int>(cmd.output));

        ++i;
    }
    // Reusing i from the previous loop, this deletes removed commands
    for (; configGroup.hasGroup(QStringLiteral("Command_%1").arg(i)); ++i) {
        configGroup.deleteGroup(QStringLiteral("Command_%1").arg(i));
    }
}

#include "moc_urlgrabber.cpp"
