/*
    SPDX-FileCopyrightText: 2016 Kai Uwe Broulik <kde@privat.broulik.de>

    SPDX-License-Identifier: LGPL-2.1-or-later
*/

#pragma once

#include <QObject>
#include <QQmlParserStatus>
#include <qqmlregistration.h>

#include <QImage>
#include <QSize>
#include <QString>
#include <QUrl>

class Thumbnailer : public QObject, public QQmlParserStatus
{
    Q_OBJECT
    QML_ELEMENT
    Q_INTERFACES(QQmlParserStatus)

    Q_PROPERTY(QUrl url READ url WRITE setUrl NOTIFY urlChanged)
    Q_PROPERTY(QSize size READ size WRITE setSize NOTIFY sizeChanged)

    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool hasPreview READ hasPreview NOTIFY imageChanged)
    Q_PROPERTY(QImage image READ image NOTIFY imageChanged)

    Q_PROPERTY(QString iconName READ iconName NOTIFY iconNameChanged)
    Q_PROPERTY(QString mimeType READ mimeType NOTIFY mimeTypeChanged)

    Q_PROPERTY(bool menuVisible READ menuVisible NOTIFY menuVisibleChanged)

public:
    explicit Thumbnailer(QObject *parent = nullptr);
    ~Thumbnailer() override;

    QUrl url() const;
    void setUrl(const QUrl &url);

    QSize size() const;
    void setSize(const QSize &size);

    bool busy() const;
    bool hasPreview() const;
    QImage image() const;

    QString iconName() const;

    QString mimeType() const;

    bool menuVisible() const;

    void classBegin() override;
    void componentComplete() override;

Q_SIGNALS:
    void menuVisibleChanged();

    void urlChanged();
    void sizeChanged();
    void busyChanged();
    void imageChanged();
    void iconNameChanged();
    void mimeTypeChanged();

private:
    void generatePreview();
    void setMimeType(const QString &mimeType);

    bool m_inited = false;

    bool m_menuVisible = false;

    QUrl m_url;
    QSize m_size;

    bool m_busy = false;

    QImage m_image;

    QString m_iconName;
    QString m_mimeType;
};
