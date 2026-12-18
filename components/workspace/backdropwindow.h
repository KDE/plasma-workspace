/*
 * SPDX-FileCopyrightText: 2026 Kai Uwe Broulik <kde@broulik.de>
 *
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include <QBackingStore>
#include <QQmlParserStatus>
#include <QWindow>

#include <qqmlregistration.h>

class QDeclarativeItem;
class QQuickItem;

/*!
 * @class BackdropWindow
 *
 * TODO
 */

class BackdropWindow : public QWindow, public QQmlParserStatus
{
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_ELEMENT
    Q_CLASSINFO("RegisterEnumClassesUnscoped", "false")

    Q_PROPERTY(QScreen *screen READ screen WRITE setScreenProxy NOTIFY screenChanged)
    // QML Screen is not a QScren, let it be assigned by name, too...
    Q_PROPERTY(QString screenName READ screenName WRITE setScreenName NOTIFY screenNameChanged)

    Q_PROPERTY(Layer layer READ layer WRITE setLayer NOTIFY layerChanged)
    Q_PROPERTY(QString scope READ scope WRITE setScope RESET resetScope NOTIFY scopeChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)

    Q_PROPERTY(bool blurEnabled READ blurEnabled WRITE setBlurEnabled NOTIFY blurEnabledChanged)

public:
    explicit BackdropWindow(QObject *parent = nullptr);
    ~BackdropWindow() override;

    enum class Layer {
        None,
        Wallpaper,
        Background,
        Bottom,
        Top,
    };
    Q_ENUM(Layer)

    void setScreenProxy(QScreen *screen);

    QString screenName() const;
    void setScreenName(const QString &screenName);
    Q_SIGNAL void screenNameChanged();

    QString scope() const;
    void setScope(const QString &scope);
    void resetScope();
    Q_SIGNAL void scopeChanged();

    Layer layer() const;
    void setLayer(Layer layer);
    Q_SIGNAL void layerChanged(Layer layer);

    QColor color() const;
    void setColor(const QColor &color);
    Q_SIGNAL void colorChanged(const QColor &color);

    bool blurEnabled() const;
    void setBlurEnabled(bool enabled);
    Q_SIGNAL void blurEnabledChanged(bool blurEnabled);

    void classBegin() override;
    void componentComplete() override;

protected:
    bool event(QEvent *event) override;
    void exposeEvent(QExposeEvent *event) override;

private:
    void init();
    void paint();

    void applyScope();

    QBackingStore m_backingStore;

    Layer m_layer = Layer::None;
    QString m_scope;
    QColor m_color = Qt::transparent;
    bool m_blurEnabled = false;

    bool m_componentCompleted = false;
};
