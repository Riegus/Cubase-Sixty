cmake_minimum_required(VERSION 3.20)
project(cubase_sixty_bridge CXX)

# The version: cubase/VERSION (also read by the installer). Shown in the bridge's log and on the Settings page.
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/../VERSION" CS_VERSION LIMIT_COUNT 1)
string(STRIP "${CS_VERSION}" CS_VERSION)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/../VERSION")
add_compile_definitions(CS_VERSION="${CS_VERSION}")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The USB drivers and the wire-protocol code are reused unchanged from the
# Rea-Sixty extension (see ../docs/extension-survey.md, section A).
set(EXT_SRC "${CMAKE_CURRENT_SOURCE_DIR}/../../extension/src")

# ----- libusb ---------------------------------------------------------------
# Windows: download the libusb release (https://github.com/libusb/libusb/releases),
# unzip it, and pass -DLIBUSB_ROOT=<folder> (the one containing include/ and VS2022/).
# Linux/macOS: pkg-config finds it.
if(WIN32)
    if(NOT LIBUSB_ROOT)
        message(FATAL_ERROR "Set -DLIBUSB_ROOT=<path to unzipped libusb release>")
    endif()
    set(LIBUSB_MSVC "VS2022" CACHE STRING "libusb release subfolder (VS2022, VS2019, ...)")
    add_library(cs_libusb INTERFACE)
    # The header's folder differs between releases: look for libusb.h anywhere under the root.
    file(GLOB_RECURSE _libusb_h "${LIBUSB_ROOT}/libusb.h")
    list(GET _libusb_h 0 _libusb_h0)
    if(NOT _libusb_h0)
        message(FATAL_ERROR "libusb.h not found anywhere under ${LIBUSB_ROOT}")
    endif()
    get_filename_component(_libusb_inc "${_libusb_h0}" DIRECTORY)
    message(STATUS "libusb.h found in ${_libusb_inc}")
    target_include_directories(cs_libusb INTERFACE "${_libusb_inc}")
    target_link_libraries(cs_libusb INTERFACE "${LIBUSB_ROOT}/${LIBUSB_MSVC}/MS64/dll/libusb-1.0.lib")
    set(LIBUSB_DLL "${LIBUSB_ROOT}/${LIBUSB_MSVC}/MS64/dll/libusb-1.0.dll")
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(LIBUSB REQUIRED IMPORTED_TARGET libusb-1.0)
    add_library(cs_libusb INTERFACE)
    target_link_libraries(cs_libusb INTERFACE PkgConfig::LIBUSB)
endif()

# ----- RtMidi (virtual/loopback MIDI ports on Windows via WinMM) ------------
include(FetchContent)
FetchContent_Declare(rtmidi
    GIT_REPOSITORY https://github.com/thestk/rtmidi.git
    GIT_TAG        6.0.0)
set(RTMIDI_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(RTMIDI_BUILD_STATIC_LIBS ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(rtmidi)

add_executable(cubase_sixty_bridge
    src/main.cpp
    src/Mapping.h
    src/MidiPorts.cpp
    src/MidiPorts.h
    src/Uf1Bridge.cpp
    src/Uf1Bridge.h
    src/SslPresets.cpp
    src/Favourites.cpp
    src/Settings.cpp
    src/Settings.h
    src/Favourites.h
    src/SslPresets.h
    src/Uf1Meter.cpp
    src/Uf1MeterSsl.cpp
    src/Uf1Meter.h
    src/Uc1Bridge.cpp
    src/ScriptLog.cpp
    src/CrashLog.cpp
    src/CrashLog.h
    src/StopEvent.cpp
    src/SettingsServer.cpp
    src/CubaseSetup.cpp
    src/Names.cpp
    src/Sleep.cpp
    src/CubaseAlive.cpp
    src/Sleep.h
    src/Names.h
    src/SettingsServer.h
    src/StopEvent.h
    src/NetInit.cpp
    src/SslCoreGuard.cpp
    src/ScriptLog.h
    src/Uc1Bridge.h
    ${EXT_SRC}/UF8Device.cpp
    ${EXT_SRC}/UF1Device.cpp
    ${EXT_SRC}/UF1Protocol.cpp
    ${EXT_SRC}/Uf1Pacer.cpp
    ${EXT_SRC}/UC1Device.cpp
    ${EXT_SRC}/UC1Protocol.cpp
    ${EXT_SRC}/Protocol.cpp
    ${EXT_SRC}/Palette.cpp
    ${EXT_SRC}/LogPath.cpp
    ${EXT_SRC}/SslCoreImpersonator.cpp
    ${EXT_SRC}/SslMeterProtocol.cpp
    ${EXT_SRC}/Uf1EqCurve.cpp
    ${EXT_SRC}/TrackName.cpp
    ${EXT_SRC}/Uf1Text.cpp)
# The Settings page (src/settings-page.html) goes into the bridge as C++ string pieces (MSVC limits one literal to
# 16 KB): build/gen/SettingsPage.inc, made again whenever the page changes.
set(CS_PAGE "${CMAKE_CURRENT_SOURCE_DIR}/src/settings-page.html")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CS_PAGE}")
file(READ "${CS_PAGE}" _cs_page)
string(LENGTH "${_cs_page}" _cs_len)
set(_cs_inc "")
set(_cs_pos 0)
while(_cs_pos LESS _cs_len)
    string(SUBSTRING "${_cs_page}" ${_cs_pos} 8000 _cs_piece)
    string(APPEND _cs_inc "R\"CS6(${_cs_piece})CS6\",\n")
    math(EXPR _cs_pos "${_cs_pos} + 8000")
endwhile()
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/gen/SettingsPage.inc" "${_cs_inc}")
target_include_directories(cubase_sixty_bridge PRIVATE src ${EXT_SRC} "${CMAKE_CURRENT_BINARY_DIR}/gen")
target_link_libraries(cubase_sixty_bridge PRIVATE cs_libusb rtmidi)
if(WIN32)
    target_link_libraries(cubase_sixty_bridge PRIVATE ws2_32 dbghelp)   # the SSL 360 Core stand-in (sockets); crash dumps
endif()
if(MSVC)
    target_compile_options(cubase_sixty_bridge PRIVATE /utf-8 /permissive-)
endif()
if(WIN32)
    # windows.h's min / max macros break std::max(...) (the SSL 360 Core stand-in uses it).
    target_compile_definitions(cubase_sixty_bridge PRIVATE NOMINMAX)
endif()

# The tray app (Windows): runs the bridge in the background, restarts it if it stops, tray icon with status.
if(WIN32)
    add_executable(cubase_sixty_tray WIN32 src/tray/TrayApp.cpp src/tray/TrayApp.rc src/CubaseSetup.cpp src/CrashLog.cpp)
    target_include_directories(cubase_sixty_tray PRIVATE src)
    set_target_properties(cubase_sixty_tray PROPERTIES OUTPUT_NAME "CubaseSixty")
    target_compile_definitions(cubase_sixty_tray PRIVATE UNICODE _UNICODE NOMINMAX)
    target_link_libraries(cubase_sixty_tray PRIVATE shell32 user32 gdi32 advapi32 ole32 winmm dbghelp)
    if(MSVC)
        target_compile_options(cubase_sixty_tray PRIVATE /utf-8 /permissive-)
    endif()
endif()

# Pure mapping logic, testable without hardware or MIDI ports.
add_executable(test_mapping tests/test_mapping.cpp ${EXT_SRC}/Palette.cpp)
target_include_directories(test_mapping PRIVATE src ${EXT_SRC})

if(WIN32)
    add_custom_command(TARGET cubase_sixty_bridge POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${LIBUSB_DLL}" $<TARGET_FILE_DIR:cubase_sixty_bridge>)
endif()

# Microsoft's C++ runtime beside the programs (19.11.2026): the installer ships them, so users install nothing
# separately (app-local deployment, which Microsoft allows for these files). libusb-1.0.dll needs it too, so linking the
# runtime in statically would not have been enough. The UCRT (api-ms-win-crt-*) is part of Windows 10 and 11.
if(MSVC)
    set(CMAKE_INSTALL_UCRT_LIBRARIES OFF)
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)
    include(InstallRequiredSystemLibraries)
    set(_cs_runtime_found 0)
    foreach(_lib ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS})
        get_filename_component(_name "${_lib}" NAME)
        string(TOLOWER "${_name}" _name)
        if(_name MATCHES "^(msvcp140|vcruntime140|vcruntime140_1)\\.dll$")
            math(EXPR _cs_runtime_found "${_cs_runtime_found} + 1")
            add_custom_command(TARGET cubase_sixty_bridge POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_lib}" $<TARGET_FILE_DIR:cubase_sixty_bridge>)
        endif()
    endforeach()
    message(STATUS "C++ runtime files copied beside the programs: ${_cs_runtime_found} of 3")
endif()
