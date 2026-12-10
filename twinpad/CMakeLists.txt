cmake_minimum_required(VERSION 3.16)
project(twinpad_plugin LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(OPENH264 REQUIRED IMPORTED_TARGET openh264)

set(TWINPAD_SOURCES
    src/Core/TwinpadProtocol.cpp
    src/Core/TwinpadMic.cpp
    src/Core/TwinpadSocket.cpp
    src/Video/TwinpadH264.cpp
    src/Channels/TwinpadPad.cpp
    src/Channels/TwinpadScreen.cpp
    src/Client/TwinpadClient.cpp
    src/TwinpadModule.cpp
)

# Biblioteca aparte: RetroArch no la enlaza, la carga con dlopen() y solo usa
# los símbolos de src/api.h.
add_library(twinpad SHARED ${TWINPAD_SOURCES})
target_include_directories(twinpad PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(twinpad PRIVATE Threads::Threads PkgConfig::OPENH264)
set_target_properties(twinpad PROPERTIES
    OUTPUT_NAME twinpad
    PREFIX "lib"
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)
if(WIN32)
    target_link_libraries(twinpad PRIVATE ws2_32)
endif()

option(TWINPAD_BUILD_TESTS "Build the plugin's host test" ON)
if(TWINPAD_BUILD_TESTS)
    enable_testing()
    add_executable(twinpad_core_test
        tests/twinpad_core_test.cpp
        src/Core/TwinpadProtocol.cpp
        src/Core/TwinpadMic.cpp
        src/Channels/TwinpadPad.cpp
        src/Channels/TwinpadScreen.cpp)
    target_include_directories(twinpad_core_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/..)
    add_test(NAME twinpad_core_test COMMAND twinpad_core_test)
endif()
