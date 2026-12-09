# SPDX-FileCopyrightText: 2024 Bohdan Onofriichuk <bogdan.onofriuchuk@gmail.com>
# SPDX-License-Identifier: BSD-3-Clause

ecm_add_qml_module(inhibitionplugin URI org.kde.plasma.private.inhibition GENERATE_PLUGIN_SOURCE)

target_sources(inhibitionplugin PRIVATE
        inhibitioncontrol.cpp inhibitioncontrol.h
        applicationdata_p.cpp applicationdata_p.h
        inhibitmonitor_p.cpp inhibitmonitor_p.h
)

target_link_libraries(inhibitionplugin PRIVATE
        Qt::Core
        Qt::DBus
        Qt::Qml
        Qt::Gui
        KF6::Service
        KF6::I18n
)

ecm_qt_declare_logging_category(inhibitionplugin
        HEADER "inhibition_debug.h"
        IDENTIFIER "INHIBITION"
        CATEGORY_NAME org.kde.plasma.inhibition
        DESCRIPTION "Inhibition library" EXPORT PLASMAWORKSPACE
)

ecm_finalize_qml_module(inhibitionplugin)
