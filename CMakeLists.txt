cmake_minimum_required(VERSION 3.14)
project(libwsjtx VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(WSJTX_BUILD_TESTS "Build libwsjtx tests" ON)

add_library(wsjtx STATIC
    src/version.c
)
target_include_directories(wsjtx PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

if(WSJTX_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
