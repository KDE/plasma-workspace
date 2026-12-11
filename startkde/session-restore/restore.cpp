/*
 SPDX-FileCopyrightText: 2023 David Edmundson <davidedmundson@kde.org>
 SPDX-FileCopyrightText: 2023 David Redondo <kde@david-redondo.de>

SPDX-License-Identifier: LGPL-2.1-or-later
*/

#include <QDir>
#include <QGuiApplication>

#include <KApplicationTrader>
#include <KConfigGroup>
#include <KIO/ApplicationLauncherJob>
#include <KIO/DesktopExecParser>
#include <KMacroExpander>
#include <KService>
#include <KSharedConfig>
#include <kio/commandlauncherjob.h>

#include "debug.h"
#include "smserversettings.h"

using namespace Qt::StringLiterals;

class RestoreExecMacroExpander : public KMacroExpanderBase
{
public:
    RestoreExecMacroExpander(const KService &service, const QString &sessionId)
        : KMacroExpanderBase(QLatin1Char('%'))
        , m_service(service)
        , m_sessionId(sessionId)
    {
    }

    bool expandCommand(QString &command)
    {
        // Expand the desktop entry separately so a trailing '%' is still detected.
        if (!expandMacrosShellQuote(command) || m_hasError) {
            return false;
        }

        QString sessionArgument = QStringLiteral(" --session %s");
        if (!expandMacrosShellQuote(sessionArgument)) {
            return false;
        }
        command += sessionArgument;
        return true;
    }

protected:
    int expandEscapedMacro(const QString &str, int pos, QStringList &ret) override
    {
        if (pos + 1 == str.size()) {
            m_hasError = true;
            return 0;
        }

        switch (str.at(pos + 1).unicode()) {
        case 'c':
            ret << m_service.name();
            break;
        case 'i':
            ret << QStringLiteral("--icon") << m_service.icon();
            break;
        case 'k':
            ret << m_service.entryPath();
            break;
        case 's':
            ret << m_sessionId;
            break;
        case '%':
            ret << QStringLiteral("%");
            break;
        default:
            // Restore without documents or other desktop file substitutions.
            break;
        }
        return 2;
    }

private:
    const KService &m_service;
    const QString m_sessionId;
    bool m_hasError = false;
};

int main(int argc, char *argv[])
{
    QCoreApplication::setAttribute(Qt::AA_DisableSessionManager);
    QGuiApplication::setDesktopSettingsAware(false);
    QGuiApplication a(argc, argv);
    a.setApplicationName(u"plasmasessionrestore"_s);

    SMServerSettings ksmserverSettings;
    if (ksmserverSettings.loginMode() == SMServerSettings::emptySession) {
        return EXIT_SUCCESS;
    }

    KSharedConfig::Ptr config = KSharedConfig::openStateConfig();

    QList<KJob *> jobs;
    QEventLoop e;

    // Make a list of all autostart .desktop files for subsequent filtering
    QSet<QString> autoStartFiles;
    const QStringList dirs = QStandardPaths::locateAll(QStandardPaths::GenericConfigLocation, QStringLiteral("autostart"), QStandardPaths::LocateDirectory);
    for (const QString &dir : dirs) {
        const QDir d(dir);
        const QFileInfoList files = d.entryInfoList(QStringList() << QStringLiteral("*.desktop"));
        for (const QFileInfo &file : files) {
            autoStartFiles.insert(file.completeBaseName());
        }
    }

    QSet<QString> ksmserverAutostart;
    // make a list of all .desktop files that ksmserver is going to launch
    // then list

    KConfigGroup sessionGroup;

    if (ksmserverSettings.loginMode() == SMServerSettings::restorePreviousLogout) {
        sessionGroup = ksmserverSettings.config()->group(u"Session: saved at previous logout"_s);
    } else if (ksmserverSettings.loginMode() == SMServerSettings::restoreSavedSession) {
        sessionGroup = ksmserverSettings.config()->group(u"Session: saved by user"_s);
    }

    int count = sessionGroup.readEntry("count", 0);
    if (count < 0) {
        qFatal() << "invalid config";
    }
    for (int i = 0; i < count; i++) {
        const QString app = sessionGroup.readEntry(QStringLiteral("program%1").arg(QString::number(i + 1)), QString());

        const auto apps = KApplicationTrader::query([&app](const KService::Ptr &service) {
            const QString binary = KIO::DesktopExecParser::executablePath(service->exec());
            return !service->noDisplay() && !binary.isEmpty() && app.endsWith(binary);
        });
        if (!apps.isEmpty()) {
            ksmserverAutostart.insert(apps.first()->desktopEntryName());
        }
    }

    // finally look through our list and do the actual launching
    for (const QString &groupName : config->groupList()) {
        const QString appId = config->group(groupName).readEntry("appId");
        const QString sessionId = config->group(groupName).readEntry("sessionId");

        qCDebug(FALLBACK_SESSION_RESTORE) << "processing " << appId << sessionId;

        auto service = KService::serviceByStorageId(appId);
        if (!service || !service->isValid()) {
            qCDebug(FALLBACK_SESSION_RESTORE) << "skipping " << appId << "no service found.";
            continue;
        }

        if (service->noDisplay()) {
            continue;
        }
        if (autoStartFiles.contains(service->desktopEntryName())) {
            qCDebug(FALLBACK_SESSION_RESTORE) << "skipping " << appId << "already started by autostart.";
            continue;
        }
        if (ksmserverAutostart.contains(service->desktopEntryName())) {
            qCDebug(FALLBACK_SESSION_RESTORE) << "skipping " << appId << "already started by ksmserver.";
            continue;
        }

        KJob *job = nullptr;

        if (service->desktopEntryName().startsWith(QStringLiteral("org.kde.")) && !sessionId.isEmpty()) {
            qCDebug(FALLBACK_SESSION_RESTORE) << "restoring" << service->name();

            QString command = service->exec();
            RestoreExecMacroExpander expander(*service, sessionId);
            if (!expander.expandCommand(command)) {
                qCWarning(FALLBACK_SESSION_RESTORE) << "skipping" << appId << "invalid exec command";
                continue;
            }
            auto cmdJob = new KIO::CommandLauncherJob(command);
            cmdJob->setDesktopName(service->desktopEntryName());
            job = cmdJob;
        } else {
            qCDebug(FALLBACK_SESSION_RESTORE) << "launching " << service->name();
            job = new KIO::ApplicationLauncherJob(service);
        }
        QObject::connect(job, &KJob::finished, &e, [job, &jobs, &e]() {
            jobs.removeOne(job);
            if (jobs.isEmpty()) {
                e.quit();
            }
        });
        jobs << job;
        job->start();
    }

    if (!jobs.isEmpty()) {
        e.exec();
    }

    return EXIT_SUCCESS;
}
