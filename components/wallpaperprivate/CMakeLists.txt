# SPDX-License-Identifier: BSD-3-Clause
# SPDX-FileCopyrightText: 2026 Kai Uwe Broulik <kde@broulik.de>

add_library(plasma_wallpaperprivate STATIC
    wallpaperconfigmodel.cpp
    wallpaperconfigmodel.h
    wallpaperpreview.cpp
    wallpaperpreview.h
)

target_include_directories(plasma_wallpaperprivate PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(plasma_wallpaperprivate
    PUBLIC
        Qt6::DBus
        KF6::ConfigCore
        KF6::ConfigQml
        KF6::Package
        Plasma::PlasmaQuick
)
