cmake_minimum_required(VERSION 3.16)
project(twinpad_plugin LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# En Windows MSVC el runtime estático coincide con RetroArch y con el
# FFmpeg/vpl estático de vcpkg (CR-224).
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

find_package(Threads REQUIRED)

# Wire, transporte, encoder y cola de micrófono: SDK de integración del repo
# Twinpad (CR-180, ADR-012). El plugin aporta solo los enganches de libretro.
# Fuera del checkout de Twinpad se apunta con -DTWINPAD_CLIENT_SDK_DIR=...
set(TWINPAD_CLIENT_SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../client-sdk" CACHE PATH
    "Ruta al SDK de integración de Twinpad (client-sdk)")
if(NOT EXISTS "${TWINPAD_CLIENT_SDK_DIR}/include/twinpad_client.h")
    message(FATAL_ERROR "No se encuentra el SDK de integración en ${TWINPAD_CLIENT_SDK_DIR}")
endif()
set(TWINPAD_CLIENT_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(${TWINPAD_CLIENT_SDK_DIR} ${CMAKE_BINARY_DIR}/twinpad-client-sdk EXCLUDE_FROM_ALL)

set(TWINPAD_SOURCES
    src/Channels/TwinpadMetrics.cpp
    src/Channels/TwinpadNfc.cpp
    src/Channels/TwinpadPad.cpp
    src/Channels/TwinpadScreen.cpp
    src/TwinpadModule.cpp
)

# Biblioteca aparte: RetroArch no la enlaza, la carga con dlopen() y solo usa
# los símbolos de src/api.h.
add_library(twinpad SHARED ${TWINPAD_SOURCES})
target_include_directories(twinpad PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(twinpad PRIVATE twinpad-client Threads::Threads)
if(WIN32)
    # El pegamento de RetroArch busca twinpad.dll, no libtwinpad.dll.
    set_target_properties(twinpad PROPERTIES
        OUTPUT_NAME twinpad
        PREFIX ""
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON)
else()
    set_target_properties(twinpad PROPERTIES
        OUTPUT_NAME twinpad
        PREFIX "lib"
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON)
endif()

option(TWINPAD_BUILD_TESTS "Build the plugin's host test" ON)
if(TWINPAD_BUILD_TESTS)
    enable_testing()
    add_executable(twinpad_core_test
        tests/twinpad_core_test.cpp
        src/Channels/TwinpadMetrics.cpp
        src/Channels/TwinpadNfc.cpp
        src/Channels/TwinpadPad.cpp
        src/Channels/TwinpadScreen.cpp)
    target_include_directories(twinpad_core_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/..)
    target_link_libraries(twinpad_core_test PRIVATE twinpad-client)
    add_test(NAME twinpad_core_test COMMAND twinpad_core_test)
endif()
