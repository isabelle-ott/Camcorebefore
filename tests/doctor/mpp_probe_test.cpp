#include <gtest/gtest.h>

#include "doctor/mpp_probe.hpp"

#include <string>

namespace {

using camcore::detail::CommandResult;
using camcore::detail::CommandSpec;
using camcore::detail::MppAvailabilityObservation;
using camcore::detail::MppObservation;
using camcore::detail::ProcessOutcome;

MppObservation verified_observation() {
    return {true, true, true, true, true, "fnv1a:1234"};
}

MppAvailabilityObservation available_mpp() {
    return {true, true, true};
}

CommandResult successful_mpp_runner(const CommandSpec& spec) {
    if (spec.argv == camcore::detail::mpp_sample_command().argv) {
        return {ProcessOutcome::exited, 0, "mpp sample ok\n", {}};
    }

    return {ProcessOutcome::launch_failed, -1, {}, "unexpected argv"};
}

} // namespace

TEST(MppProbeDecisionTest, VerifiesCurrentSuccessfulFixtureRun) {
    const auto result = camcore::detail::decide_mpp_probe(
        verified_observation()
    );

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::verified);
    EXPECT_EQ(result.reason, "mpp_sample_verified");
}

TEST(MppProbeDecisionTest, DoesNotRequireAHashToProveSampleExitSuccess) {
    const MppObservation observation{true, true, true, true, true, {}};
    const auto result = camcore::detail::decide_mpp_probe(observation);

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::verified);
    EXPECT_EQ(result.reason, "mpp_sample_verified");
}

TEST(MppProbeDecisionTest, KeepsMissingFixturePending) {
    const MppObservation observation{true, true, false, false, false, {}};
    const auto result = camcore::detail::decide_mpp_probe(observation);

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::unknown);
    EXPECT_EQ(result.reason, "pending_e2_fixture");
}

TEST(MppProbeDecisionTest, ReportsMissingDependency) {
    const MppObservation observation{true, false, false, false, true, {}};
    const auto result = camcore::detail::decide_mpp_probe(observation);

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::unknown);
    EXPECT_EQ(result.reason, "mpp_dependency_missing");
}

TEST(MppProbeDecisionTest, ReportsFailedSample) {
    const MppObservation observation{true, true, true, false, true, {}};
    const auto result = camcore::detail::decide_mpp_probe(observation);

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::unknown);
    EXPECT_EQ(result.reason, "mpp_sample_failed");
}

TEST(MppProbeDecisionTest, DoesNotTrustADeviceNameAlone) {
    const MppObservation observation{true, true, false, false, true, {}};
    const auto result = camcore::detail::decide_mpp_probe(observation);

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::unknown);
    EXPECT_EQ(result.reason, "mpp_not_executed");
}

TEST(MppProbeDecisionTest, DistinguishesSampleTimeout) {
    const MppObservation observation{true, true, true, false, true, {}, true};
    const auto result = camcore::detail::decide_mpp_probe(observation);

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::unknown);
    EXPECT_EQ(result.reason, "mpp_sample_timed_out");
}

TEST(MppProbeDecisionTest, ReportsOutputLimitSeparately) {
    const MppObservation observation{
        true, true, true, false, true, {}, false, true
    };
    const auto result = camcore::detail::decide_mpp_probe(observation);

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::unknown);
    EXPECT_EQ(result.reason, "mpp_sample_output_limit_exceeded");
}

TEST(MppProbeCollectorTest, RequiresTheFixedSampleCommandToSucceed) {
    const auto result = camcore::detail::collect_mpp_probe(
        successful_mpp_runner,
        available_mpp
    );

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::verified);
    EXPECT_EQ(result.reason, "mpp_sample_verified");
}

TEST(MppProbeCollectorTest, ReportsMissingAvailabilityReaderAsDependencyMissing) {
    const auto result = camcore::detail::collect_mpp_probe(
        successful_mpp_runner,
        nullptr
    );

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::unknown);
    EXPECT_EQ(result.reason, "mpp_dependency_missing");
}
