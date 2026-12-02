/*
    SPDX-FileCopyrightText: 2000 Matthias Ettrich <ettrich@kde.org>
    SPDX-FileCopyrightText: 2007 Urs Wolfer <uwolfer @ kde.org>

    SPDX-License-Identifier: MIT
*/

#include "shutdowndlg.h"

#include <QApplication>
#include <QFile>
#include <QPainter>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlPropertyMap>
#include <QQuickItem>
#include <QQuickView>
#include <QTimer>

#include <KLocalizedString>
#include <KUser>
#include <KWindowEffects>
#include <KWindowSystem>
#include <LayerShellQt/Window>

#include <Plasma/Plasma>

#include <debug.h>

using namespace Qt::StringLiterals;

KSMShutdownDlg::KSMShutdownDlg(QQmlEngine *engine, ShutdownType sdtype, bool windowed, QScreen *screen)
    : QQuickView(engine, nullptr)
    , m_windowed(windowed)
{
    // window stuff
    setColor(QColor(Qt::transparent));
    setScreen(screen);

    if (KWindowSystem::isPlatformWayland() && !m_windowed) {
        if (auto w = LayerShellQt::Window::get(this)) {
            w->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityExclusive);
            w->setExclusiveZone(-1);
            w->setLayer(LayerShellQt::Window::LayerOverlay);
            w->setScreen(screen);
        }
    }

    setResizeMode(QQuickView::SizeRootObjectToView);

    // QQuickView *windowContainer = QQuickView::createWindowContainer(m_view, this);
    // windowContainer->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    QQmlContext *context = rootContext();
    context->setContextProperty(QStringLiteral("sdtype"), sdtype);

    const auto updateShutdownInhibitors = [this, context]() {
        const auto inhibitors = m_session.shutdownInhibitors();
        context->setContextProperty(u"shutdownInhibitors"_s, QVariant::fromValue(inhibitors));
        context->setContextProperty(u"shutdownInhibitorsText"_s, SessionManagement::formatShutdownInhibitors(inhibitors));
    };
    updateShutdownInhibitors();
    connect(&m_session, &SessionManagement::shutdownInhibitorsChanged, context, updateShutdownInhibitors);

    // TODO KF6 remove, used to read "BootManager" from kdmrc
    context->setContextProperty(QStringLiteral("bootManager"), QStringLiteral("None"));

    // TODO KF6 remove. Unused
    context->setContextProperty(QStringLiteral("choose"), false);

    // TODO KF6 remove, used to call KDisplayManager::bootOptions
    QStringList rebootOptions;
    int def = 0;
    auto *rebootOptionsMap = new QQmlPropertyMap(this);
    rebootOptionsMap->insert(QStringLiteral("options"), QVariant::fromValue(rebootOptions));
    rebootOptionsMap->insert(QStringLiteral("default"), QVariant::fromValue(def));
    context->setContextProperty(QStringLiteral("rebootOptions"), rebootOptionsMap);
}

void KSMShutdownDlg::init(const KPackage::Package &package)
{
    const QString fileName = package.filePath("logoutmainscript");

    if (QFile::exists(fileName)) {
        setSource(package.fileUrl("logoutmainscript"));
    } else {
        qCWarning(LOGOUT_GREETER) << "Couldn't find a theme for the Shutdown dialog" << fileName;
        return;
    }

    if (!errors().isEmpty()) {
        qCWarning(LOGOUT_GREETER) << errors();
        if (package.fallbackPackage().isValid()) {
            qCWarning(LOGOUT_GREETER) << "Trying default theme";
            init(package.fallbackPackage());
        }
        return;
    }

    KWindowEffects::enableBlurBehind(this, true);
    if (m_windowed) {
        show();
    } else {
        showFullScreen();
        setFlag(Qt::FramelessWindowHint);
    }
    requestActivate();

    setKeyboardGrabEnabled(true);
}

#include "moc_shutdowndlg.cpp"
