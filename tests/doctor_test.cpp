#include <gtest/gtest.h>
#include <camcore/doctor.hpp>
#include <nlohmann/json.hpp>
#include <camcore/version.hpp>

TEST(DoctorTest, DoctorReportJson) {
    nlohmann::json report;

    ASSERT_NO_THROW(
        report = nlohmann::json::parse(camcore::doctor_report_json())
    );

    ASSERT_TRUE(report.contains("schema_version"));
    ASSERT_EQ(report.at("schema_version").get<int>(), 1);

    ASSERT_TRUE(report.contains("camcore_version"));
    ASSERT_EQ(
        report.at("camcore_version").get<std::string>(),
        camcore::version()
    );

    ASSERT_TRUE(report.contains("probes"));
    const auto& probes = report.at("probes");
    ASSERT_TRUE(probes.is_object());

    const char* probe_names[] = {
        "os", "kernel", "cpu", "camera", "gstreamer", "mpp"
    };

    for (const char* name : probe_names) {
        ASSERT_TRUE(probes.contains(name)) << name;

        const auto& probe = probes.at(name);
        ASSERT_TRUE(probe.is_object()) << name;
        ASSERT_TRUE(probe.contains("status")) << name;
        EXPECT_EQ(probe.at("status").get<std::string>(), "unknown")<< name;
    }
}