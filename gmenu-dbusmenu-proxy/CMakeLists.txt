find_package(AppMenuGtkModule)
set_package_properties(AppMenuGtkModule PROPERTIES TYPE RUNTIME)

add_definitions(-DQT_NO_CAST_TO_ASCII
-DQT_NO_CAST_FROM_ASCII
-DQT_NO_CAST_FROM_BYTEARRAY)

set(GMENU_DBUSMENU_PROXY_SRCS
    window.cpp
    menu.cpp
    actions.cpp actions.h
    gdbusmenutypes_p.cpp
    icons.cpp icons.h
    utils.cpp utils.h
    ../libdbusmenuqt/dbusmenutypes_p.cpp
)

qt_add_dbus_adaptor(GMENU_DBUSMENU_PROXY_SRCS ../libdbusmenuqt/com.canonical.dbusmenu.xml window.h Window)

set_source_files_properties(org.gtk.Actions.xml PROPERTIES
        NO_NAMESPACE true
        INCLUDE "gdbusmenutypes_p.h"
)
qt_add_dbus_interface(GMENU_DBUSMENU_PROXY_SRCS org.gtk.Actions.xml gtkactions_interface)

set_source_files_properties(org.gtk.Menus.xml PROPERTIES
        NO_NAMESPACE true
        INCLUDE "gdbusmenutypes_p.h"
)
qt_add_dbus_interface(GMENU_DBUSMENU_PROXY_SRCS org.gtk.Menus.xml gtkmenus_interface)

ecm_qt_declare_logging_category(GMENU_DBUSMENU_PROXY_SRCS HEADER debug.h
                                               IDENTIFIER DBUSMENUPROXY
                                               CATEGORY_NAME kde.dbusmenuproxy
                                               DEFAULT_SEVERITY Info
                                               DESCRIPTION "Gmenu dbusmenu proxy"
                                               EXPORT PLASMAWORKSPACE
                                           )

add_library(gmenudbusmenuconversion STATIC ${GMENU_DBUSMENU_PROXY_SRCS})
set_target_properties(gmenudbusmenuconversion PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(gmenudbusmenuconversion PUBLIC Qt::Core Qt::DBus Qt::Gui)

add_executable(gmenudbusmenuproxy-wayland waylandproxy.cpp)
target_link_libraries(gmenudbusmenuproxy-wayland PRIVATE gmenudbusmenuconversion)
install(TARGETS gmenudbusmenuproxy-wayland DESTINATION ${KDE_INSTALL_LIBEXECDIR})
ecm_install_configured_files(
    INPUT org.kde.GMenuDBusMenuProxy.service.in
    @ONLY DESTINATION ${KDE_INSTALL_DBUSSERVICEDIR}
)

if (WITH_X11)
    find_package(XCB REQUIRED COMPONENTS XCB)
    kcoreaddons_add_plugin(gmenudbusmenuproxy SOURCES menuproxy.cpp menuproxy.h INSTALL_NAMESPACE "kf6/kded-x11")
    target_link_libraries(gmenudbusmenuproxy PRIVATE
        gmenudbusmenuconversion
        Qt::GuiPrivate
        KF6::CoreAddons
        KF6::ConfigCore
        KF6::DBusAddons
        KF6::WindowSystem
        KF6::Crash
        XCB::XCB
    )
endif()
