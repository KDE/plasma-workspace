# SPDX-FileCopyrightText: 2020 David Edmundson <davidedmundson@kde.org>
# SPDX-License-Identifier: BSD-2-Clause

add_definitions(-DTRANSLATION_DOMAIN=\"ksmserver\")

set(plasma_shutdown_SRCS
    main.cpp
    shutdown.cpp
)
configure_file(config.h.cmake ${CMAKE_CURRENT_BINARY_DIR}/config.h)

ecm_qt_declare_logging_category(plasma_shutdown_SRCS  HEADER debug.h IDENTIFIER PLASMA_SESSION CATEGORY_NAME org.kde.plasma.shutdown
    DESCRIPTION "plasma shutdown"
    EXPORT PLASMAWORKSPACE
)

qt_add_dbus_adaptor(plasma_shutdown_SRCS org.kde.Shutdown.xml shutdown.h Shutdown)
qt_add_dbus_interface(plasma_shutdown_SRCS org.kde.Shutdown.xml shutdown_interface)
qt_add_dbus_interface( plasma_shutdown_SRCS ../../ksmserver/org.kde.KSMServerInterface.xml ksmserver_interface )
qt_add_dbus_interface( plasma_shutdown_SRCS ../../ksmserver/org.kde.KWin.Session.xml kwin_interface )

add_executable(plasma-shutdown ${plasma_shutdown_SRCS})

target_link_libraries(plasma-shutdown
    Qt::Core
    Qt::DBus
    KF6::ConfigCore
    KF6::I18n
    KF6::Notifications
    PW::KWorkspace
)

kdbusaddons_generate_dbus_service_file(plasma-shutdown org.kde.Shutdown ${KDE_INSTALL_FULL_BINDIR})
install(TARGETS plasma-shutdown ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})

