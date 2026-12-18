/*
 * SPDX-FileCopyrightText: 2026 Kai Uwe Broulik <kde@broulik.de>
 *
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#include "backdropwindow.h"

#include <QGuiApplication>
#include <QPainter>
#include <QQmlEngine>

#include <KWindowEffects>

#include <LayerShellQt/Window>

using namespace Qt::StringLiterals;

BackdropWindow::BackdropWindow(QObject *parent)
    : QWindow(static_cast<QWindow *>(nullptr))
    , m_backingStore(this)
{
    QObject::setParent(parent);

    setSurfaceType(QWindow::RasterSurface);
    // screenChanged has a QScreen* argument so we cannot just set our Q_PROPERTY screenName NOTIFY to it, too.
    connect(this, &BackdropWindow::screenChanged, this, &BackdropWindow::screenNameChanged);

    QSurfaceFormat format;
    // TODO based on whether color has alpha but we cannot change that at runtime
    // if you set visible: true in the QML directly I think we're too late doing that in component complete?
    format.setAlphaBufferSize(8); //.alphaF() < 1 ? 8 : 0);
    setFormat(format);

    if (auto layerShellWindow = LayerShellQt::Window::get(this)) {
        layerShellWindow->setExclusiveZone(-1);
        layerShellWindow->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);
        layerShellWindow->setCloseOnDismissed(false);
        layerShellWindow->setActivateOnShow(false);
    }
    setLayer(Layer::Wallpaper);
}

BackdropWindow::~BackdropWindow() = default;

void BackdropWindow::setScreenProxy(QScreen *screen)
{
    setScreen(screen);
    setGeometry(screen->geometry());

    if (auto layerShellWindow = LayerShellQt::Window::get(this)) {
        layerShellWindow->setScreen(screen);
    }
}

QString BackdropWindow::screenName() const
{
    return screen() ? screen()->name() : QString();
}

void BackdropWindow::setScreenName(const QString &screenName)
{
    // TODO monitor screens appearing and disappearing.
    const auto screens = qGuiApp->screens();
    for (auto *screen : screens) {
        if (screen->name() == screenName) {
            setScreenProxy(screen);
            return;
        }
    }
}

BackdropWindow::Layer BackdropWindow::layer() const
{
    return m_layer;
}

void BackdropWindow::setLayer(BackdropWindow::Layer layer)
{
    if (m_layer == layer) {
        return;
    }

    if (layer == Layer::None) {
        qmlEngine(this)->throwError(QJSValue::RangeError);
        return;
    }

    m_layer = layer;
    if (auto layerShellWindow = LayerShellQt::Window::get(this)) {
        if (layer == Layer::Top) {
            layerShellWindow->setLayer(LayerShellQt::Window::LayerTop);
        } else if (layer == Layer::Bottom) {
            layerShellWindow->setLayer(LayerShellQt::Window::LayerBottom);
        } else {
            layerShellWindow->setLayer(LayerShellQt::Window::LayerBackground);
        }
    }

    Q_EMIT layerChanged(layer);
    applyScope();
}

static QString effectiveScope(BackdropWindow::Layer layer, const QString &scope)
{
    if (layer == BackdropWindow::Layer::Wallpaper && scope.isNull()) {
        return u"wallpaper"_s;
    }
    return scope;
}

QString BackdropWindow::scope() const
{
    return effectiveScope(m_layer, m_scope);
}

void BackdropWindow::setScope(const QString &newScope)
{
    m_scope = newScope;
    applyScope();
}

void BackdropWindow::resetScope()
{
    setScope({});
}

void BackdropWindow::applyScope()
{
    const QString newScope = effectiveScope(m_layer, m_scope);
    if (auto layerShellWindow = LayerShellQt::Window::get(this)) {
        if (layerShellWindow->scope() != newScope) {
            layerShellWindow->setScope(newScope);
            Q_EMIT scopeChanged();
        }
    }
}

QColor BackdropWindow::color() const
{
    return m_color;
}

void BackdropWindow::setColor(const QColor &color)
{
    if (m_color == color) {
        return;
    }

    m_color = color;

    // QSurfaceFormat format;
    // format.setAlphaBufferSize(color.alphaF() < 1 ? 8 : 0);
    // setFormat(format);

    if (m_componentCompleted) {
        requestUpdate();
    }
    Q_EMIT colorChanged(color);
}

bool BackdropWindow::blurEnabled() const
{
    return m_blurEnabled;
}

void BackdropWindow::setBlurEnabled(bool blurEnabled)
{
    if (m_blurEnabled == blurEnabled) {
        return;
    }

    m_blurEnabled = blurEnabled;
    KWindowEffects::enableBlurBehind(this, m_blurEnabled);
    Q_EMIT blurEnabledChanged(m_blurEnabled);
}

void BackdropWindow::paint()
{
    if (m_backingStore.size().isEmpty()) {
        return;
    }

    // TODO singlepixelbuffer + viewporter etc?
    const QRect rect(QPoint(0, 0), m_backingStore.size());
    m_backingStore.beginPaint(rect);

    QPainter painter(m_backingStore.paintDevice());
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.fillRect(rect, m_color);
    painter.end();

    m_backingStore.endPaint();
    m_backingStore.flush(rect);
}

bool BackdropWindow::event(QEvent *event)
{
    switch (event->type()) {
    case QEvent::UpdateRequest:
        paint();
        break;
    default:
        break;
    }

    return QWindow::event(event);
}

void BackdropWindow::exposeEvent(QExposeEvent *event)
{
    Q_UNUSED(event);
    m_backingStore.resize(QSize(1, 1));
    paint();
}

void BackdropWindow::classBegin()
{
}

void BackdropWindow::componentComplete()
{
    m_componentCompleted = true;
}

#include "moc_backdropwindow.cpp"
