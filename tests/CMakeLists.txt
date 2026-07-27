add_executable(camcore_unit_test
    version_test.cpp
    doctor_test.cpp
    os_release_test.cpp
    kernel_probe_test.cpp
    cpu_probe_test.cpp
    camera_probe_test.cpp
    process_runner_test.cpp
    gstreamer_probe_test.cpp
    mpp_probe_test.cpp
)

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
            -fsanitize=address,undefined    #Asan UBSan
            -fno-omit-frame-pointer         #保留帧指针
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
)

include(GoogleTest)
gtest_discover_tests(camcore_unit_test)
