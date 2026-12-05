cmake_minimum_required(VERSION 3.20)
project(CamCore VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(CAMCORE_ENABLE_SANITIZERS "Enable ASan and UBSan" OFF)
set(CAMCORE_GSTREAMER_ROOT "" CACHE PATH
    "Optional non-system GStreamer development root")

find_package(Threads REQUIRED)
find_package(PkgConfig REQUIRED)

if(CAMCORE_GSTREAMER_ROOT)
    set(_camcore_gstreamer_pc_dir
        "${CAMCORE_GSTREAMER_ROOT}/lib/${CMAKE_LIBRARY_ARCHITECTURE}/pkgconfig")
    if(EXISTS "${_camcore_gstreamer_pc_dir}")
        set(ENV{PKG_CONFIG_PATH}
            "${_camcore_gstreamer_pc_dir}:$ENV{PKG_CONFIG_PATH}")
    endif()
endif()

pkg_check_modules(GSTREAMER REQUIRED
    gstreamer-1.0>=1.20
    gstreamer-app-1.0>=1.20
)

set(_camcore_gstreamer_include_dirs ${GSTREAMER_INCLUDE_DIRS})
set(_camcore_gstreamer_library_dirs ${GSTREAMER_LIBRARY_DIRS})
if(CAMCORE_GSTREAMER_ROOT)
    list(REMOVE_ITEM _camcore_gstreamer_include_dirs
        "/usr/include/gstreamer-1.0")
    list(APPEND _camcore_gstreamer_include_dirs
        "${CAMCORE_GSTREAMER_ROOT}/include/gstreamer-1.0")
    list(APPEND _camcore_gstreamer_library_dirs
        "${CAMCORE_GSTREAMER_ROOT}/lib/${CMAKE_LIBRARY_ARCHITECTURE}")
endif()

add_library(camcore_gstreamer INTERFACE)
target_include_directories(camcore_gstreamer SYSTEM INTERFACE
    ${_camcore_gstreamer_include_dirs}
)
target_link_directories(camcore_gstreamer INTERFACE
    ${_camcore_gstreamer_library_dirs}
)
target_link_libraries(camcore_gstreamer INTERFACE
    ${GSTREAMER_LIBRARIES}
)
target_compile_options(camcore_gstreamer INTERFACE
    ${GSTREAMER_CFLAGS_OTHER}
)

add_library(camcore STATIC
    src/capture/capture_producer.cpp
    src/capture/v4l2_capture.cpp
    src/capture/v4l2_probe.cpp
    src/capture/v4l2_syscalls.cpp
    src/capture/v4l2_target_mode.cpp
    src/cli/h264_record_command.cpp
    src/cli/v4l2_capture_command.cpp
    src/cli/v4l2_probe_report.cpp
    src/doctor/camera_probe.cpp
    src/doctor/cpu_probe.cpp
    src/doctor/doctor.cpp
    src/doctor/gstreamer_probe.cpp
    src/doctor/kernel_probe.cpp
    src/doctor/mpp_probe.cpp
    src/doctor/os_release.cpp
    src/doctor/probe_result.cpp
    src/frame/bounded_frame_queue.cpp
    src/frame/frame_pool.cpp
    src/media/gstreamer_h264_writer.cpp
    src/platform/mapped_region.cpp
    src/platform/process_runner.cpp
    src/platform/unique_fd.cpp
    src/version.cpp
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
        Threads::Threads
    PRIVATE
        camcore_gstreamer
)

add_executable(camcore_cli
    src/cli/main.cpp
)

target_include_directories(camcore
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_include_directories(camcore_cli PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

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
