/*
    SPDX-FileCopyrightText: 2023 Ismael Asensio <isma.af@gmail.com>
    SPDX-FileCopyrightText: 2025 Sam Crawford <samlkcrawford@pm.me>

    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include <KQuickManagedConfigModule>

#include "soundthemesettings.h"

#include <qqml.h>

class SoundThemeData;
struct ca_context;

namespace KIO
{
class FileCopyJob;
};

class ThemeInfo : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(QString id MEMBER id CONSTANT)
    Q_PROPERTY(QString name MEMBER name CONSTANT)
    Q_PROPERTY(QString comment MEMBER comment CONSTANT)
    Q_PROPERTY(QStringList inherits MEMBER inherits CONSTANT)
    Q_PROPERTY(QStringList directories MEMBER directories CONSTANT)
    Q_PROPERTY(bool hidden MEMBER isHidden CONSTANT)
    Q_PROPERTY(QString example MEMBER example CONSTANT)
    Q_PROPERTY(bool isWritable MEMBER isWritable CONSTANT)
    Q_PROPERTY(bool pendingDeletion MEMBER pendingDeletion NOTIFY pendingDeletionChanged)

public:
    explicit ThemeInfo(const QString &themeId, QObject *parent = nullptr);

    Q_SIGNAL void pendingDeletionChanged();

public:
    // Properties provided by index.theme
    QString id;
    QString name;
    QString comment;
    QStringList inherits;
    QStringList directories;
    bool isHidden;
    QString example;
    // Validation
    bool isValid = false;
    bool isWritable;
    bool pendingDeletion;
};

class KCMSoundTheme : public KQuickManagedConfigModule
{
    Q_OBJECT

    Q_PROPERTY(SoundThemeSettings *settings READ settings CONSTANT)
    Q_PROPERTY(QList<ThemeInfo *> themes MEMBER m_themes NOTIFY themesLoaded)
    Q_PROPERTY(int currentIndex READ currentIndex NOTIFY themeChanged)
    Q_PROPERTY(QString playingTheme MEMBER m_playingTheme NOTIFY playingChanged)
    Q_PROPERTY(QString playingSound MEMBER m_playingSound NOTIFY playingChanged)
    Q_PROPERTY(QSet<QString> pendingDeletions MEMBER m_pendingDeletions NOTIFY pendingDeletionsChanged)

public:
    KCMSoundTheme(QObject *parent, const KPluginMetaData &data);
    ~KCMSoundTheme() override;

    SoundThemeSettings *settings() const;
    int currentIndex() const;

    Q_INVOKABLE int indexOf(const QString &themeId) const;
    Q_INVOKABLE QString nameFor(const QString &themeId) const;

    Q_INVOKABLE int playSound(const QString &themeId, const QStringList &soundList);
    Q_SLOT void cancelSound();

    Q_INVOKABLE void installThemeFromFile(const QUrl &url);

    Q_INVOKABLE static QString errorString(int errorCode);

    virtual void load() override;

    void save() override;

Q_SIGNALS:
    void themesLoaded();
    void themeChanged();
    void playingChanged();

    void showSuccessMessage(const QString &message);
    void showErrorMessage(const QString &message);

    void pendingDeletionsChanged();

private:
    ca_context *canberraContext();
    static void ca_finish_callback(ca_context *c, uint32_t id, int error_code, void *userdata);
    Q_SLOT void onPlayingFinished();

    void loadThemes();

    void installThemeFile(const QString &path);

    bool isSaveNeeded() const override;
    void processPendingDeletions();

private:
    ca_context *m_canberraContext = nullptr;
    SoundThemeData *const m_data;

    QList<ThemeInfo *> m_themes;
    QString m_playingTheme;
    QString m_playingSound;

    QSet<QString> m_pendingDeletions;

    QPointer<KIO::FileCopyJob> m_tempCopyJob;
};
