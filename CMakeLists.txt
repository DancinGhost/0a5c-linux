# SPDX-License-Identifier: LGPL-2.1-or-later
cmake_minimum_required(VERSION 3.16)
project(0a5c_linux LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(BCM5880_ENABLE_SANITIZERS "Enable ASan and UBSan on supported toolchains" OFF)
option(BCM5880_BUILD_TOD "Build libfprint-2-tod-1 plugin if dependencies are found" ON)

add_compile_options(-Wall -Wextra -Werror -Wpedantic)

if(BCM5880_ENABLE_SANITIZERS)
    include(CheckCCompilerFlag)
    set(CMAKE_REQUIRED_LINK_OPTIONS "-fsanitize=address,undefined")
    check_c_compiler_flag("-fsanitize=address,undefined" HAS_ASAN_UBSAN)
    unset(CMAKE_REQUIRED_LINK_OPTIONS)
    if(HAS_ASAN_UBSAN)
        add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
        add_link_options(-fsanitize=address,undefined)
    else()
        message(STATUS "Sanitizers requested but -fsanitize=address,undefined is unavailable; continuing without sanitizers")
    endif()
endif()

# Pure Protocol & State Core (zero GLib / USB / OS dependencies)
add_library(bcm5880_core STATIC
    src/core/bcm5880_proto.c
    src/core/bcm5880_state.c
)
target_include_directories(bcm5880_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core
)

# Standalone Driver Shell + Mock Runtime (compiles and tests FpDevice without libfprint-2-dev)
add_library(bcm5880_shell_mock STATIC
    src/shell/bcm5880_driver.c
    src/shell/fpi_bcm5880_mock.c
)
target_compile_definitions(bcm5880_shell_mock PUBLIC BCM5880_STANDALONE_SHIM=1)
target_include_directories(bcm5880_shell_mock PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core
    ${CMAKE_CURRENT_SOURCE_DIR}/src/shell
)
target_link_libraries(bcm5880_shell_mock PUBLIC bcm5880_core)

# CLI Packet Inspector
add_executable(bcm5880-inspect tools/bcm5880_inspect.c)
target_link_libraries(bcm5880-inspect PRIVATE bcm5880_core)

# Optional libfprint-2-tod-1 Shared Plugin
if(BCM5880_BUILD_TOD)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(LIBFPRINT_TOD QUIET libfprint-2-tod-1)
        if(LIBFPRINT_TOD_FOUND)
            add_library(libfprint-2-tod1-bcm5880 MODULE
                src/shell/bcm5880_driver.c
                src/shell/bcm5880_tod_entry.c
            )
            target_compile_definitions(libfprint-2-tod1-bcm5880 PRIVATE HAVE_LIBFPRINT_TOD=1)
            target_include_directories(libfprint-2-tod1-bcm5880 PRIVATE
                ${CMAKE_CURRENT_SOURCE_DIR}/src/core
                ${CMAKE_CURRENT_SOURCE_DIR}/src/shell
                ${LIBFPRINT_TOD_INCLUDE_DIRS}
            )
            target_link_libraries(libfprint-2-tod1-bcm5880 PRIVATE
                bcm5880_core
                ${LIBFPRINT_TOD_LIBRARIES}
            )
            set_target_properties(libfprint-2-tod1-bcm5880 PROPERTIES PREFIX "")
        endif()
    endif()
endif()

# Tests
enable_testing()

add_executable(test_proto tests/test_proto.c)
target_link_libraries(test_proto PRIVATE bcm5880_core)
add_test(NAME proto COMMAND test_proto)

add_executable(test_state_machine tests/test_state_machine.c)
target_link_libraries(test_state_machine PRIVATE bcm5880_core)
add_test(NAME state_machine COMMAND test_state_machine)

add_executable(test_driver_shell tests/test_driver_shell.c)
target_link_libraries(test_driver_shell PRIVATE bcm5880_shell_mock)
add_test(NAME driver_shell COMMAND test_driver_shell)
