/*
    SPDX-FileCopyrightText: 2013 Marco Martin <mart@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <optional>

#include <PlasmaQuick/ConfigView>
#include <PlasmaQuick/ContainmentView>
#include <QFuture>
#include <QPointer>
#include <QRect>
#include <QRectF>
#include <QUrl>

#include "config-workspace.h"
#include "panelview.h"

namespace LayerShellQt
{
class Window;
}

class DesktopBlurWindow;

class DesktopView : public PlasmaQuick::ContainmentView
{
    Q_OBJECT

    Q_PROPERTY(QVariantMap candidateContainments READ candidateContainmentsGraphicItems NOTIFY candidateContainmentsChanged)

    /**
     * The available screen rect excluding every panel, including autohide ones.
     * This should be used only for computing the area for the desktop zoom out in edit mode
     */
    Q_PROPERTY(QRect strictAvailableScreenRect READ strictAvailableScreenRect NOTIFY strictAvailableScreenRectChanged)

    /**
     * The UUID of the desktop wallpaper so it can be streamed in through pipewire for edit mode
     */
    Q_PROPERTY(QString wallpaperWindowUuid READ wallpaperWindowUuid NOTIFY wallpaperWindowUuidChanged)

    /**
     * The area of the wallpaper window that is covered by this desktop view,
     * normalized to the wallpaper window size.
     */
    Q_PROPERTY(QRectF wallpaperSourceRect READ wallpaperSourceRect NOTIFY wallpaperSourceRectChanged)

#if PROJECT_VERSION_PATCH >= 80 || PROJECT_VERSION_MINOR >= 80
    Q_PROPERTY(bool showPreviewBanner READ showPreviewBanner NOTIFY showPreviewBannerChanged)
    Q_PROPERTY(QString previewBannerTitle READ previewBannerTitle CONSTANT)
    Q_PROPERTY(QString previewBannerText READ previewBannerText CONSTANT)
#endif

    /**
     * information about the screen in which the panel is in
     */
    Q_PROPERTY(QScreen *screenToFollow READ screenToFollow WRITE setScreenToFollow NOTIFY screenToFollowChanged)

public:
    explicit DesktopView(Plasma::Corona *corona, QScreen *targetScreen = nullptr);
    ~DesktopView() override;

    /*This is different from screen() as is always there, even if the window is
      temporarily outside the screen or if is hidden: only plasmashell will ever
      change this property, unlike QWindow::screen()*/
    void setScreenToFollow(QScreen *screen);
    QScreen *screenToFollow() const;

    void adaptToScreen();
    void showEvent(QShowEvent *) override;
    void updateGeometry();

    bool enteredEditMode() const;

#if PROJECT_VERSION_PATCH >= 80 || PROJECT_VERSION_MINOR >= 80
    bool showPreviewBanner() const;
    QString previewBannerTitle() const;
    QString previewBannerText() const;
    Q_INVOKABLE void showPreviewBannerMenu(const QPoint &pos);
#endif

    QRect strictAvailableScreenRect() const;
    QString wallpaperWindowUuid() const;
    QRectF wallpaperSourceRect() const;

    QVariantMap candidateContainmentsGraphicItems() const;

    Q_INVOKABLE QString fileFromPackage(const QString &key, const QString &fileName);

protected:
    bool event(QEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;

protected Q_SLOTS:
    /**
     * It will be called when the configuration is requested
     */
    void showConfigurationInterface(Plasma::Applet *applet) override;

private Q_SLOTS:
    void slotContainmentChanged();
    void screenGeometryChanged();
    void updateWallpaperWindowInfo();

Q_SIGNALS:
    void stayBehindChanged();
    void candidateContainmentsChanged();
    void geometryChanged();
    void screenToFollowChanged(QScreen *screen);
#if PROJECT_VERSION_PATCH >= 80 || PROJECT_VERSION_MINOR >= 80
    void showPreviewBannerChanged();
#endif
    void strictAvailableScreenRectChanged();
    void wallpaperWindowUuidChanged();
    void wallpaperSourceRectChanged();

private:
    void coronaPackageChanged(const KPackage::Package &package);
    bool handleKRunnerTextInput(QKeyEvent *e);

    QPointer<PlasmaQuick::ConfigView> m_configView;
    QUrl m_pendingConfigPage;
    QPointer<QScreen> m_screenToFollow;
    LayerShellQt::Window *m_layerWindow = nullptr;
    QString m_krunnerText;
    QFuture<QString> m_krunnerFuture;
    QString m_wallpaperWindowUuid;
    QRect m_wallpaperWindowGeometry;
    QRect m_availableGeometry;

    QPointer<Plasma::Containment> m_containment = nullptr;

    bool m_enteredEditMode = false;

#if PROJECT_VERSION_PATCH >= 80 || PROJECT_VERSION_MINOR >= 80
    bool m_showPreviewBanner;
#endif
};
