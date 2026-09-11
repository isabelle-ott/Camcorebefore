cmake_minimum_required(VERSION 3.20)
project(CamCore VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(CAMCORE_ENABLE_SANITIZERS "Enable ASan and UBSan" OFF)

add_library(camcore STATIC
    src/version.cpp
    src/doctor.cpp
    src/probe_result.cpp
    src/os_release.cpp
    src/kernel_probe.cpp
    src/cpu_probe.cpp
    src/camera_probe.cpp
    src/process_runner.cpp
    src/gstreamer_probe.cpp
    src/mpp_probe.cpp
    src/unique_fd.cpp
    src/mapped_region.cpp
    src/v4l2_probe.cpp
    src/v4l2_capture.cpp
    src/v4l2_capture_command.cpp
    src/v4l2_probe_report.cpp
    src/v4l2_target_mode.cpp
    src/v4l2_syscalls.cpp
)

include(FetchContent)

FetchContent_Declare(
    nlohmann_json
    URL
    https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
)
FetchContent_MakeAvailable(nlohmann_json)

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

target_link_libraries(camcore
    PUBLIC
        nlohmann_json::nlohmann_json
)

add_executable(camcore_cli
    src/main.cpp
)

target_include_directories(camcore
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

set_target_properties(camcore_cli
    PROPERTIES
        OUTPUT_NAME camcore
)

target_link_libraries(camcore_cli
    PRIVATE
        CamCore::camcore
)

if(CAMCORE_ENABLE_SANITIZERS)
    target_link_options(camcore_cli
        PRIVATE
            -fsanitize=address,undefined
    )
endif()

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
