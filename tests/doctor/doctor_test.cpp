#include <gtest/gtest.h>

#include <camcore/doctor.hpp>
#include <camcore/version.hpp>
#include "doctor/doctor_status.hpp"
#include "doctor/probe_result.hpp"
#include "doctor/os_release.hpp"

#include <nlohmann/json.hpp>

#include <array>
#include <string>
#include <string_view>
#include <optional>
#include <type_traits>

namespace {

//constexpr:常量表达式,用于定义常量,编译时计算,不是在运行程序是计算，可以提高性能
constexpr std::array<std::string_view, 3> kAllowedProbeStatuses = {
    "verified",
    "unsupported",
    "unknown"
};

bool is_allowed_probe_status(const std::string_view status) {
    for (const std::string_view allowed_status : kAllowedProbeStatuses) {
        if (status == allowed_status) {
            return true;
        }
    }

    return false;
}

} // namespace

TEST(DoctorContractTest, ProbeStatusValuesAreFrozen) {
    EXPECT_EQ(
        camcore::detail::probe_status_name(camcore::detail::ProbeStatus::verified),
        "verified"
    );
    EXPECT_EQ(
        camcore::detail::probe_status_name(camcore::detail::ProbeStatus::unsupported),
        "unsupported"
    );
    EXPECT_EQ(
        camcore::detail::probe_status_name(camcore::detail::ProbeStatus::unknown),
        "unknown"
    );

    EXPECT_FALSE(is_allowed_probe_status("unknown-with-deadline"));
    EXPECT_FALSE(is_allowed_probe_status("dependency_missing"));
}

TEST(DoctorContractTest, ProbeConclusionsMapToHonestStatuses) {
    using camcore::detail::ProbeConclusion;
    using camcore::detail::ProbeStatus;

    EXPECT_EQ(
        camcore::detail::classify_probe_conclusion(
            ProbeConclusion::success_conditions_met
        ),
        ProbeStatus::verified
    );
    EXPECT_EQ(
        camcore::detail::classify_probe_conclusion(
            ProbeConclusion::current_environment_unsupported
        ),
        ProbeStatus::unsupported
    );

    constexpr std::array unknown_conclusions = {
        ProbeConclusion::not_probed,
        ProbeConclusion::insufficient_evidence,
        ProbeConclusion::conflicting_evidence,
        ProbeConclusion::probe_failed,
        ProbeConclusion::dependency_missing,
        ProbeConclusion::permission_denied,
        ProbeConclusion::timed_out,
        ProbeConclusion::historical_success_only,
        ProbeConclusion::plausible_filename_only
    };

    for (const ProbeConclusion conclusion : unknown_conclusions) {
        EXPECT_EQ(
            camcore::detail::classify_probe_conclusion(conclusion),
            ProbeStatus::unknown
        );
    }
}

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
        ASSERT_TRUE(probe.at("status").is_string()) << name;
        const auto status = probe.at("status").get<std::string>();
        EXPECT_TRUE(is_allowed_probe_status(status)) << name << ": " << status;

        ASSERT_TRUE(probe.contains("summary")) << name;
        ASSERT_TRUE(probe.at("summary").is_string()) << name;
        EXPECT_FALSE(probe.at("summary").get<std::string>().empty()) << name;

        ASSERT_TRUE(probe.contains("evidence")) << name;
        ASSERT_TRUE(probe.at("evidence").is_array()) << name;

        ASSERT_TRUE(probe.contains("reason")) << name;
        ASSERT_TRUE(probe.at("reason").is_string()) << name;
        EXPECT_FALSE(probe.at("reason").get<std::string>().empty()) << name;

        if (probe.contains("recheck_after")) {
            EXPECT_EQ(status, "unknown") << name;
            EXPECT_TRUE(probe.at("recheck_after").is_string()) << name;
            EXPECT_FALSE(probe.at("recheck_after").get<std::string>().empty())
                << name;
        }
    }
}

TEST(DoctorIntegrationTest, UsesIndependentCollectorResults) {
    const auto report =
        nlohmann::json::parse(camcore::doctor_report_json());

    const char* probe_names[] = {
        "os", "kernel", "cpu", "camera", "gstreamer", "mpp"
    };

    for (const char* name : probe_names) {
        EXPECT_NE(
            report.at("probes").at(name).at("reason").get<std::string>(),
            "not_implemented"
        ) << name;
    }
}

TEST(ProbeResultTest, IsImmutableValue) {
    using camcore::detail::ProbeResult;

    static_assert(std::is_copy_constructible_v<ProbeResult>);
    static_assert(!std::is_copy_assignable_v<ProbeResult>);
    static_assert(!std::is_move_assignable_v<ProbeResult>);

    SUCCEED();
}

TEST(ProbeResultTest, SerializesRequiredFieldsAndSpecialCharacters) {
    using camcore::detail::ProbeResult;
    using camcore::detail::ProbeStatus;

    const ProbeResult result{
        ProbeStatus::unknown,
        "camera \"A\"\nnot ready",
        {"node=/dev/video0", "detail=\"missing\""},
        "not_implemented"
    };

    const nlohmann::json expected = {
        {"status", "unknown"},
        {"summary", "camera \"A\"\nnot ready"},
        {"evidence", nlohmann::json::array({
            "node=/dev/video0",
            "detail=\"missing\""
        })},
        {"reason", "not_implemented"}
    };

    const nlohmann::json actual =
        camcore::detail::probe_result_to_json(result);

    EXPECT_EQ(nlohmann::json::parse(actual.dump()), expected);
}

TEST(ProbeResultTest, SerializesOptionalRecheckAfter) {
    const camcore::detail::ProbeResult result{
        camcore::detail::ProbeStatus::unknown,
        "probe deferred",
        {},
        "hardware_unavailable",
        std::optional<std::string>{"2026-07-30T00:00:00+08:00"}
    };

    const auto actual = camcore::detail::probe_result_to_json(result);

    EXPECT_EQ(
        actual.at("recheck_after").get<std::string>(),
        "2026-07-30T00:00:00+08:00"
    );
}

TEST(OsReleaseParserTest, ParsesRequiredFields) {
    const auto result = camcore::detail::parse_os_release(
        "NAME=\"Ubuntu\"\n"
        "ID=ubuntu\n"
        "VERSION_ID=\"24.04\"\n"
    );

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::verified);
    EXPECT_EQ(result.summary, "os-release metadata verified");
    ASSERT_EQ(result.evidence.size(), 2U);
    EXPECT_EQ(result.evidence.at(0), "ID=ubuntu");
    EXPECT_EQ(result.evidence.at(1), "VERSION_ID=24.04");
    EXPECT_EQ(result.reason, "required_fields_present");
}

TEST(OsReleaseParserTest, ReturnsUnknownForMissingOrMalformedFields) {
    const auto result = camcore::detail::parse_os_release(
        "NAME=\"Ubuntu\"\n"
        "ID=ubuntu\n"
        "VERSION_ID\n"
    );

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::unknown);
    EXPECT_EQ(result.summary, "os-release metadata incomplete");
    EXPECT_EQ(result.reason, "missing_required_fields");
}