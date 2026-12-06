# SPDX-FileCopyrightText: 2023 Carl Schwan <carl@carlschwan.eu>
# SPDX-License-Identifier: BSD-2-Clause

ecm_add_qml_module(timezoneplugin
    URI "org.kde.plasma.workspace.timezoneselector"
    GENERATE_PLUGIN_SOURCE
    DEPENDENCIES
        org.kde.kirigami
        org.kde.kirigamiaddons.formcard
)

target_sources(timezoneplugin PRIVATE
    timezonemap.h
    timezonemap.cpp
    timezoneutils.h
    timezoneutils.cpp
)

ecm_target_qml_sources(timezoneplugin SOURCES
    TimezoneSelector.qml
)

ecm_target_qml_sources(timezoneplugin PRIVATE SOURCES TimeZoneMapView.qml)

target_link_libraries(timezoneplugin PRIVATE
    Qt6::Quick
    Qt6::Qml
    KF6::ConfigCore
)

ecm_finalize_qml_module(timezoneplugin)

qt_add_resources(
    timezoneplugin "timezone_files"
    PREFIX "plasma-workspace/timezone"
    FILES locations.json world.png zones.png
)
