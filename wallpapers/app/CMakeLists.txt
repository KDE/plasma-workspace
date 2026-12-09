# SPDX-License-Identifier: BSD-3-Clause
# SPDX-FileCopyrightText: 2026 Kai Uwe Broulik <kde@broulik.de>

add_executable(plasma-wallpaper)
target_compile_definitions(plasma-wallpaper PRIVATE TRANSLATION_DOMAIN="plasma_wallpaper")

qt_add_qml_module(plasma-wallpaper
    URI org.kde.plasma.wallpaper.private
    VERSION 1.0
    QML_FILES
        AccentColorExtractor.qml
)

ecm_qt_declare_logging_category(plasma-wallpaper
    HEADER debug.h
    IDENTIFIER WALLPAPER_APP
    CATEGORY_NAME org.kde.plasma.wallpaper
    DESCRIPTION "Plasma Wallpaper"
)

target_sources(plasma-wallpaper PRIVATE
    main.cpp
    wallpaperapp.cpp
    wallpaperwindow.cpp
    wallpaperviewadaptor.cpp
)

set(wallpaper_dbus_SRCS)
qt_add_dbus_adaptor(wallpaper_dbus_SRCS "org.kde.plasma.wallpaper.xml" wallpaperapp.h WallpaperApp wallpaperappadaptor WallpaperAppAdaptor)
qt_add_dbus_adaptor(wallpaper_dbus_SRCS "org.kde.plasma.wallpaper.View.xml" wallpaperviewadaptor.h WallpaperViewAdaptor)
target_sources(plasma-wallpaper PRIVATE ${wallpaper_dbus_SRCS})

target_link_libraries(plasma-wallpaper PRIVATE
    Qt::Core
    Qt::Gui
    Qt::DBus
    Qt::Quick
    KF6::CoreAddons
    KF6::Crash
    KF6::Package
    KF6::I18n
    KF6::I18nQml
    KF6::ConfigGui
    KF6::ConfigQml
    KF6::WindowSystem
    Plasma::Activities
    Plasma::PlasmaQuick
    PW::KWorkspace
    LayerShellQt::Interface
)

if (HAVE_SYSTEMD)
    target_link_libraries(plasma-wallpaper PRIVATE PkgConfig::LIBSYSTEMD)
endif()

install(TARGETS plasma-wallpaper DESTINATION ${KDE_INSTALL_LIBEXECDIR})
ecm_install_configured_files(INPUT plasma-wallpaper.service.in @ONLY DESTINATION ${KDE_INSTALL_SYSTEMDUSERUNITDIR})
ecm_install_configured_files(INPUT org.kde.plasma.wallpaper.desktop.in @ONLY DESTINATION ${KDE_INSTALL_APPDIR})
ecm_install_configured_files(INPUT org.kde.plasma.wallpaper.desktop.in @ONLY DESTINATION ${KDE_INSTALL_AUTOSTARTDIR})
