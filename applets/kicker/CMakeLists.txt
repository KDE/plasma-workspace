add_definitions(
  -DTRANSLATION_DOMAIN=\"libkicker\"
)

set(kickerplugin_SRCS
    abstractentry.cpp
    abstractmodel.cpp
    actionlist.cpp
    appentry.cpp
    appsmodel.cpp
    computermodel.cpp
    containmentinterface.cpp
    draghelper.cpp
    simplefavoritesmodel.cpp
    kastatsfavoritesmodel.cpp
    launchertheme.h
    fileentry.cpp
    forwardingmodel.cpp
    placeholdermodel.cpp
    funnelmodel.cpp
    dashboardwindow.cpp
    processrunner.cpp
    rootmodel.cpp
    runnermodel.cpp
    runnermatchesmodel.cpp
    recentusagemodel.cpp
    submenu.cpp
    systementry.cpp
    systemmodel.cpp
    wheelinterceptor.cpp
    windowsystem.cpp
    funnelmodel.cpp
    sectionsmodel.cpp
)

ecm_qt_declare_logging_category(kickerplugin_SRCS
    HEADER debug.h
    IDENTIFIER KICKER_DEBUG
    CATEGORY_NAME org.kde.plasma.kicker
    DESCRIPTION "kicker debug"
    EXPORT PLASMAWORKSPACE
    )

qt_add_dbus_interface(kickerplugin_SRCS ${CMAKE_SOURCE_DIR}/krunner/dbus/org.kde.krunner.App.xml krunner_interface)
qt_add_dbus_interface(kickerplugin_SRCS ${CMAKE_SOURCE_DIR}/ksmserver/org.kde.KSMServerInterface.xml ksmserver_interface)

set_source_files_properties(qml/ActionMenu.qml
    PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

ecm_add_qml_module(kickerplugin
    URI "org.kde.plasma.private.kicker"
    VERSION 0.1
    SOURCES ${kickerplugin_SRCS}
    QML_FILES
        qml/ActionMenu.qml
        qml/CompactRepresentation.qml
        qml/IconButton.qml
        qml/code/Tools.js
        qml/FormEntries/AppNameFormatEntry.qml
        qml/FormEntries/HighlightNewEntry.qml
        qml/FormEntries/IconEntry.qml
        qml/FormEntries/MenuLabelEntry.qml
        qml/FormEntries/SortEntry.qml
    DEPENDENCIES QtCore QtQuick org.kde.plasma.core
    GENERATE_PLUGIN_SOURCE
)

ecm_target_qml_sources(kickerplugin SOURCES
    qml/code/Tools.js PATH code
)

if (BUILD_TESTING)
    set_target_properties(kickerplugin PROPERTIES CXX_VISIBILITY_PRESET default)
endif()

target_link_libraries(kickerplugin PRIVATE
                      Qt::Core
                      Qt::Qml
                      Qt::Quick
                      Plasma::Activities
                      Plasma::ActivitiesStats
                      KF6::ConfigCore
                      KF6::CoreAddons
                      KF6::I18n
                      KF6::IconThemes
                      KF6::ItemModels
                      KF6::KIOCore
                      KF6::KIOWidgets
                      KF6::KIOFileWidgets
                      KF6::Notifications
                      Plasma::PlasmaQuick
                      Plasma::Plasma
                      KF6::Runner
                      KF6::Service
                      KF6::WindowSystem
                      Wayland::Client
                      PW::KWorkspace)

qt_generate_wayland_protocol_client_sources(kickerplugin
    PRIVATE_CODE
    FILES
        "${PLASMA_WAYLAND_PROTOCOLS_DIR}/plasma-shell.xml"
)

if (${HAVE_APPSTREAMQT})
target_link_libraries(kickerplugin PRIVATE AppStreamQt)
endif()

if (${HAVE_ICU})
    target_link_libraries(kickerplugin PRIVATE ICU::i18n ICU::uc)
    target_compile_definitions(kickerplugin PRIVATE "-DHAVE_ICU")
endif()

if (BUILD_TESTING)
    add_subdirectory(autotests)
endif()

ecm_finalize_qml_module(kickerplugin)
