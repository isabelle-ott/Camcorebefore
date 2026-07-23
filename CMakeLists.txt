cmake_minimum_required(VERSION 3.20)
project(CamCore VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(CAMCORE_ENABLE_SANITIZERS "Enable ASan and UBSan" OFF)

add_library(camcore STATIC
    src/version.cpp
)

add_library(CamCore::camcore ALIAS camcore)

target_compile_options(camcore
    PUBLIC
        -Wall
        -Wextra
        -Werror
        -Wpedantic
)

if(CAMCORE_ENABLE_SANITIZERS)
    target_compile_options(camcore
        PRIVATE
            -fsanitize=address,undefined
            -fno-omit-frame-pointer
    )
endif()

target_include_directories(camcore
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

include(CTest)

if(BUILD_TESTING)
    include(FetchContent)
    FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.17.0.tar.gz
    )
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)

    add_subdirectory(tests)
endif()
