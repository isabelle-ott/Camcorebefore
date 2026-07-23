add_executable(camcore_unit_test
    version_test.cpp
)

target_link_libraries(camcore_unit_test 
    PRIVATE 
        CamCore::camcore
        GTest::gtest_main
)

include(GoogleTest)
gtest_discover_tests(camcore_unit_test)
