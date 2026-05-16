cmake_minimum_required(VERSION 3.20)

project(AutoRearm LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(APP_SOURCES AutoRearm.cpp)
set(APP_ICON_PNG "${CMAKE_CURRENT_SOURCE_DIR}/assets/app.png")
set(APP_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(APP_ICON_ICO "${APP_GENERATED_DIR}/app.ico")
set(APP_RESOURCE_H "${APP_GENERATED_DIR}/resource.h")
set(APP_RESOURCE_RC "${APP_GENERATED_DIR}/AutoRearm.rc")

if (EXISTS "${APP_ICON_PNG}")
    file(MAKE_DIRECTORY "${APP_GENERATED_DIR}")
    file(WRITE "${APP_RESOURCE_H}" "#pragma once\n#define IDI_APPICON 101\n")
    file(TO_CMAKE_PATH "${APP_ICON_ICO}" APP_ICON_ICO_RC)
    file(WRITE "${APP_RESOURCE_RC}" "#include \"resource.h\"\nIDI_APPICON ICON \"${APP_ICON_ICO_RC}\"\n")
    list(APPEND APP_SOURCES "${APP_RESOURCE_RC}")
else()
    message(STATUS "assets/app.png not found: AutoRearm will be built with the default Windows icon.")
endif()

add_executable(AutoRearm WIN32 ${APP_SOURCES})

if (EXISTS "${APP_ICON_PNG}")
    target_include_directories(AutoRearm PRIVATE "${APP_GENERATED_DIR}")

    if (CMAKE_HOST_WIN32)
        find_program(MAGICK_EXECUTABLE NAMES magick)
    else()
        find_program(MAGICK_EXECUTABLE NAMES magick convert)
    endif()

    if (MAGICK_EXECUTABLE)
        add_custom_command(
            OUTPUT "${APP_ICON_ICO}"
            COMMAND "${MAGICK_EXECUTABLE}" "${APP_ICON_PNG}" -background none -define icon:auto-resize=256,128,64,48,32,16 "${APP_ICON_ICO}"
            DEPENDS "${APP_ICON_PNG}"
            VERBATIM
        )
    else()
        find_program(POWERSHELL_EXECUTABLE NAMES pwsh powershell powershell.exe)
        if (NOT POWERSHELL_EXECUTABLE)
            message(FATAL_ERROR "Place the icon at assets/app.png and install ImageMagick or PowerShell so CMake can create app.ico.")
        endif()

        add_custom_command(
            OUTPUT "${APP_ICON_ICO}"
            COMMAND "${POWERSHELL_EXECUTABLE}" -NoProfile -ExecutionPolicy Bypass -File "${CMAKE_CURRENT_SOURCE_DIR}/tools/png_to_ico.ps1" -InputPng "${APP_ICON_PNG}" -OutputIco "${APP_ICON_ICO}"
            DEPENDS "${APP_ICON_PNG}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/png_to_ico.ps1"
            VERBATIM
        )
    endif()

    add_custom_target(AutoRearmIcon DEPENDS "${APP_ICON_ICO}")
    add_dependencies(AutoRearm AutoRearmIcon)
    set_source_files_properties("${APP_RESOURCE_RC}" PROPERTIES OBJECT_DEPENDS "${APP_ICON_ICO}")
endif()

target_compile_definitions(AutoRearm PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
    WINVER=0x0601
    _WIN32_WINNT=0x0601
)

target_link_libraries(AutoRearm PRIVATE
    user32
    gdi32
    dwmapi
    winmm
)

if (MSVC)
    target_compile_options(AutoRearm PRIVATE /utf-8 /O2)
endif()

if (MINGW)
    target_link_options(AutoRearm PRIVATE
        -municode
        -mwindows
        -static
        -static-libgcc
        -static-libstdc++
    )
endif()
