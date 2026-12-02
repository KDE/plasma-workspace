set(LOGOUT_GREETER_SRCS main.cpp greeter.cpp shutdowndlg.cpp shutdowndlg.h)
ecm_qt_declare_logging_category(LOGOUT_GREETER_SRCS HEADER debug.h
                                IDENTIFIER LOGOUT_GREETER
                                CATEGORY_NAME kde.logout_greeter
                                DEFAULT_SEVERITY Info
                                DESCRIPTION "logout greeter debug"
                                EXPORT PLASMAWORKSPACE
                            )


qt_add_dbus_adaptor( LOGOUT_GREETER_SRCS org.kde.LogoutPrompt.xml greeter.h Greeter)
add_executable(ksmserver-logout-greeter ${LOGOUT_GREETER_SRCS})
qt_add_qml_module(ksmserver-logout-greeter
    URI org.kde.plasma.private.logoutgreeter
    VERSION 1.0
    SOURCES
        logind.cpp
        logind.h
        logoutinhibitionsmodel.cpp
        logoutinhibitionsmodel.h
        packagekit.cpp
        packagekit.h
)
target_link_libraries(ksmserver-logout-greeter PRIVATE
    PW::KWorkspace
    Qt::Widgets
    Qt::Quick
    Qt::DBus
    KF6::I18n
    KF6::I18nQml
    Plasma::PlasmaQuick
    KF6::Package
    KF6::Service
    KF6::WindowSystem
    KF6::ConfigCore
    X11::X11
    LayerShellQt::Interface
)

if(PACKAGEKIT_OFFLINE_UPDATES)
    target_link_libraries(ksmserver-logout-greeter PRIVATE PK::packagekitqt6)
    target_compile_definitions(ksmserver-logout-greeter PRIVATE PACKAGEKIT_OFFLINE_UPDATES)
endif()

install(TARGETS ksmserver-logout-greeter DESTINATION ${KDE_INSTALL_LIBEXECDIR})
kdbusaddons_generate_dbus_service_file(ksmserver-logout-greeter org.kde.LogoutPrompt ${KDE_INSTALL_FULL_LIBEXECDIR})

# Manually install type information for the executable-backed QML module so it
# is available to IDEs in other repositories.
qt6_query_qml_module(ksmserver-logout-greeter
    TARGET_PATH logout_greeter_module_target_path
    QMLDIR logout_greeter_module_qmldir
    TYPEINFO logout_greeter_module_typeinfo
)
install(FILES "${logout_greeter_module_qmldir}" "${logout_greeter_module_typeinfo}"
    DESTINATION ${KDE_INSTALL_QMLDIR}/${logout_greeter_module_target_path}
)

if(BUILD_TESTING)
  add_subdirectory(tests)
endif()
