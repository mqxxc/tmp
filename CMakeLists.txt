cmake_minimum_required(VERSION 3.16)
project(gzcam_app VERSION 1.0.0 LANGUAGES CXX)

include(GNUInstallDirs)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(GZAPP_BUILD_TESTS "Build unit tests" ON)

# ---------------------------------------------------------------------------
# Portable core: protocol, configuration, register abstraction, sensor model,
# command dispatch.  This part has no POSIX dependency and is unit tested on
# the host (including Windows/MSVC) as well as on the target.
# ---------------------------------------------------------------------------
add_library(gzapp_core STATIC
    src/core/command.cpp
    src/core/config.cpp
    src/core/frame_decoder.cpp
    src/core/log.cpp
    src/core/protocol.cpp
    src/core/register.cpp
    src/core/sensor.cpp
    src/core/service.cpp
)
target_include_directories(gzapp_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(gzapp_core PUBLIC cxx_std_17)

find_package(Threads REQUIRED)
target_link_libraries(gzapp_core PUBLIC Threads::Threads)

if(MSVC)
    target_compile_options(gzapp_core PRIVATE /W4 /utf-8)
else()
    target_compile_options(gzapp_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# ---------------------------------------------------------------------------
# Linux / ARM platform layer: /dev/mem mmap, i2c-dev, TCP and serial links,
# application lifecycle.
# ---------------------------------------------------------------------------
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_library(gzapp_platform STATIC
        src/platform/application.cpp
        src/platform/i2c_bus.cpp
        src/platform/mmap_backend.cpp
        src/platform/serial_channel.cpp
        src/platform/tcp_channel.cpp
    )
    target_link_libraries(gzapp_platform PUBLIC gzapp_core)
    target_compile_definitions(gzapp_platform PRIVATE _GNU_SOURCE _FILE_OFFSET_BITS=64)
    target_include_directories(gzapp_platform PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
    if(NOT MSVC)
        target_compile_options(gzapp_platform PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    add_executable(gzcam-app src/platform/main.cpp)
    target_link_libraries(gzcam-app PRIVATE gzapp_platform)
    if(NOT MSVC)
        target_compile_options(gzcam-app PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    install(TARGETS gzcam-app RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(FILES config/app.ini DESTINATION /etc/gzcam)
    install(FILES scripts/gzcam-app.service DESTINATION /lib/systemd/system)
endif()

# ---------------------------------------------------------------------------
# Unit tests
# ---------------------------------------------------------------------------
if(GZAPP_BUILD_TESTS)
    enable_testing()
    add_executable(gzapp_tests
        tests/test_main.cpp
        tests/test_command.cpp
        tests/test_config.cpp
        tests/test_protocol.cpp
        tests/test_register.cpp
        tests/test_sensor.cpp
    )
    target_link_libraries(gzapp_tests PRIVATE gzapp_core)
    target_compile_definitions(gzapp_tests PRIVATE GZAPP_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    if(MSVC)
        target_compile_options(gzapp_tests PRIVATE /W4 /utf-8)
    else()
        target_compile_options(gzapp_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME gzapp_tests COMMAND gzapp_tests)
endif()
