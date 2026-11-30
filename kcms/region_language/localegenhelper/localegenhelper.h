/*
    localegenhelper.h
    SPDX-FileCopyrightText: 2021 Han Young <hanyoung@protonmail.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/
#pragma once
#include <PolkitQt1/Authority>
#include <QCoreApplication>
#include <QDBusContext>
#include <QFile>
#include <QObject>
#include <QProcess>
#include <QRegularExpression>
#include <QTimer>

using namespace std::chrono;
class LocaleGenHelper : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.localegenhelper.LocaleGenHelper")
public:
    LocaleGenHelper();
    Q_SCRIPTABLE void enableLocales(const QStringList &locales);
Q_SIGNALS:
    Q_SCRIPTABLE void success();
    Q_SCRIPTABLE void error(const QString &msg);
private:
    void handleLocaleGen(int statusCode, QProcess::ExitStatus status, QProcess *process);
    bool editLocaleGen(const QStringList &locales);
    void exitAfterTimeOut();
    QStringList shouldGenerate(const QStringList &locales);
    QTimer m_timer;
};
