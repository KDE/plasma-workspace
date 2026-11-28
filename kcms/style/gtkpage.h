/*
    SPDX-FileCopyrightText: 2020 Mikhail Zolotukhin <zomial@protonmail.com>

    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include <QObject>
#include <QProcess>
#include <QQmlListReference>

#include "gtkthemesmodel.h"

#include "kdegtkconfig_interface.h"

class StyleSettings;

class GtkPage : public QObject
{
    Q_OBJECT

    Q_PROPERTY(GtkThemesModel *gtkThemesModel MEMBER m_gtkThemesModel NOTIFY gtkThemesModelChanged)

public:
    explicit GtkPage(const StyleSettings *settings, QObject *parent = nullptr);
    ~GtkPage() override;

    Q_INVOKABLE void load();
    void save();
    void defaults();
    bool isDefaults() const;
    bool isSaveNeeded();

public Q_SLOTS:
    bool gtkPreviewAvailable();

    void showGtkPreview();

    void installGtkThemeFromFile(const QUrl &fileUrl);

    void onThemeRemoved();

Q_SIGNALS:
    void gtkThemesModelChanged(GtkThemesModel *model);

    void showErrorMessage(const QString &message);

    void gtkThemeSettingsChanged();

private:
    const StyleSettings *m_settings;

    GtkThemesModel *m_gtkThemesModel;

    QString m_defaultGtkTheme;

    OrgKdeGtkConfigInterface m_gtkConfigInterface;

    QProcess m_gtkPreviewProcess;
};
