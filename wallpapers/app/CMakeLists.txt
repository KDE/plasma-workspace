# SPDX-License-Identifier: BSD-3-Clause
# SPDX-FileCopyrightText: 2026 Kai Uwe Broulik <kde@broulik.de>

add_executable(plasma-wallpaper)

target_sources(plasma-wallpaper PRIVATE
    main.cpp
    wallpaperapp.cpp
    wallpaperwindow.cpp
)

target_link_libraries(plasma-wallpaper PRIVATE
    Qt::Core
    Qt::Gui
    Qt::DBus
    Qt::Quick
    KF6::WindowSystem
    KF6::CoreAddons
    KF6::Package
    KF6::I18nQml
    KF6::ConfigGui
    KF6::ConfigQml
    Plasma::Activities
    Plasma::PlasmaQuick
    PW::KWorkspace
    LayerShellQt::Interface
)

pkg_check_modules(SYSTEMD REQUIRED IMPORTED_TARGET libsystemd)
target_link_libraries(plasma-wallpaper PRIVATE PkgConfig::SYSTEMD)

install(TARGETS plasma-wallpaper DESTINATION ${KDE_INSTALL_LIBEXECDIR})
ecm_install_configured_files(INPUT plasma-wallpaper.service.in @ONLY DESTINATION ${KDE_INSTALL_SYSTEMDUSERUNITDIR})
