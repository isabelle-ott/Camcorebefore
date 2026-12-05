add_executable(camcore_unit_test
    capture/capture_producer_test.cpp
    capture/v4l2_capture_lifecycle_test.cpp
    capture/v4l2_capture_test.cpp
    capture/v4l2_device_test.cpp
    capture/v4l2_enumeration_test.cpp
    capture/v4l2_syscalls_test.cpp
    capture/v4l2_target_mode_test.cpp
    cli/v4l2_probe_report_test.cpp
    doctor/camera_probe_test.cpp
    doctor/cpu_probe_test.cpp
    doctor/doctor_test.cpp
    doctor/gstreamer_probe_test.cpp
    doctor/kernel_probe_test.cpp
    doctor/mpp_probe_test.cpp
    doctor/os_release_test.cpp
    frame/bounded_frame_queue_test.cpp
    frame/frame_pool_test.cpp
    media/gstreamer_h264_writer_test.cpp
    platform/mapped_region_test.cpp
    platform/process_runner_test.cpp
    platform/unique_fd_test.cpp
    version_test.cpp
)

target_include_directories(camcore_unit_test PRIVATE ${PROJECT_SOURCE_DIR}/src)

target_compile_options(camcore_unit_test
    PUBLIC
        -Wall
        -Wextra
        -Werror
        -Wpedantic
)

if(CAMCORE_ENABLE_SANITIZERS)
    target_compile_options(camcore_unit_test
        PRIVATE
            -fsanitize=address,undefined
            -fno-omit-frame-pointer
    )

    target_link_options(camcore_unit_test
        PRIVATE
            -fsanitize=address,undefined
    )
endif()

target_link_libraries(camcore_unit_test
    PRIVATE
        CamCore::camcore
        GTest::gtest_main
        camcore_gstreamer
)

include(GoogleTest)
gtest_discover_tests(camcore_unit_test)

add_executable(camcore_cli_test
    cli/doctor_cli_test.cpp
)

target_compile_options(camcore_cli_test
    PRIVATE
        -Wall
        -Wextra
        -Werror
        -Wpedantic
)

if(CAMCORE_ENABLE_SANITIZERS)
    target_compile_options(camcore_cli_test
        PRIVATE
            -fsanitize=address,undefined
            -fno-omit-frame-pointer
    )

    target_link_options(camcore_cli_test
        PRIVATE
            -fsanitize=address,undefined
    )
endif()

target_link_libraries(camcore_cli_test
    PRIVATE
        GTest::gtest_main
        nlohmann_json::nlohmann_json
)

add_dependencies(camcore_cli_test camcore_cli)

target_compile_definitions(camcore_cli_test
    PRIVATE
        CAMCORE_CLI_PATH="$<TARGET_FILE:camcore_cli>"
)

gtest_discover_tests(camcore_cli_test)
