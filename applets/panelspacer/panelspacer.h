/*
    SPDX-FileCopyrightText: 2020 Marco Martin <mart@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <Plasma/Applet>

class PanelSpacer : public Plasma::Applet
{
    Q_OBJECT

public:
    PanelSpacer(QObject *parent, const KPluginMetaData &data, const QVariantList &args);
};
