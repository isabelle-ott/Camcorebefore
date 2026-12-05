#include <gtest/gtest.h>

#include "doctor/gstreamer_probe.hpp"

#include <string>
#include <vector>

namespace {

using camcore::detail::CommandResult;
using camcore::detail::CommandSpec;
using camcore::detail::GstreamerObservation;
using camcore::detail::ProcessOutcome;

GstreamerObservation complete_observation() {
    return {
        true,
        "gst-launch-1.0 version 1.24.0",
        {"v4l2src", "jpegparse", "jpegdec", "appsrc", "appsink"},
        false,
        false
    };
}

CommandResult successful_gstreamer_runner(const CommandSpec& spec) {
    if (spec.argv == camcore::detail::gstreamer_version_command().argv) {
        return {ProcessOutcome::exited, 0, "gst-launch-1.0 version 1.24.0\n", {}};
    }

    if (spec.argv == camcore::detail::gstreamer_elements_command().argv) {
        return {ProcessOutcome::exited,
                0,
                "v4l2src\njpegparse\njpegdec\nappsrc\nappsink\n",
                {}};
    }

    return {ProcessOutcome::launch_failed, -1, {}, "unexpected argv"};
}

CommandResult partial_inventory_runner(const CommandSpec& spec) {
    if (spec.argv == camcore::detail::gstreamer_version_command().argv) {
        return {ProcessOutcome::exited, 0, "gst-launch-1.0 version 1.24.0\n", {}};
    }

    return {ProcessOutcome::exited,
            1,
            "v4l2src\njpegparse\njpegdec\nappsrc\n",
            "missing element: appsink\n"};
}

CommandResult mixed_inventory_runner(const CommandSpec& spec) {
    if (spec.argv == camcore::detail::gstreamer_version_command().argv) {
        return {ProcessOutcome::exited, 0, "gst-launch-1.0 version 1.24.0\n", {}};
    }

    return {
        ProcessOutcome::exited,
        0,
        "inventory-header\n"
        "v4l2src: Video (video4linux2) Source\n"
        "jpegparse: JPEG parser\n"
        "jpegdec: JPEG decoder\n"
        "appsrc: Application source\n"
        "appsink: Application sink\n",
        {}
    };
}

} // namespace

TEST(GstreamerProbeDecisionTest, VerifiesVersionAndAllRequiredElements) {
    const auto result = camcore::detail::decide_gstreamer_probe(
        complete_observation()
    );

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::verified);
    EXPECT_EQ(result.reason, "gstreamer_verified");
}

TEST(GstreamerProbeDecisionTest, ReportsMissingRequiredElement) {
    const GstreamerObservation observation{
        true,
        "gst-launch-1.0 version 1.24.0",
        {"v4l2src", "jpegparse", "jpegdec", "appsrc"},
        false,
        false
    };

    const auto result = camcore::detail::decide_gstreamer_probe(observation);

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::unknown);
    EXPECT_EQ(result.reason, "gstreamer_elements_missing");
}

TEST(GstreamerProbeDecisionTest, ReportsMissingDependency) {
    const GstreamerObservation observation{
        false, {}, {}, true, false
    };
    const auto result = camcore::detail::decide_gstreamer_probe(observation);

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::unknown);
    EXPECT_EQ(result.reason, "gstreamer_dependency_missing");
}

TEST(GstreamerProbeDecisionTest, ReportsTimeoutBeforeOtherEvidence) {
    const GstreamerObservation observation{
        true, "1.24.0", {"v4l2src", "jpegparse", "jpegdec", "appsrc", "appsink"},
        false, true
    };
    const auto result = camcore::detail::decide_gstreamer_probe(observation);

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::unknown);
    EXPECT_EQ(result.reason, "gstreamer_probe_timed_out");
}

TEST(GstreamerProbeDecisionTest, ReportsOutputLimitSeparately) {
    const GstreamerObservation observation{
        true,
        "1.24.0",
        {"v4l2src", "jpegparse", "jpegdec", "appsrc", "appsink"},
        false,
        false,
        true
    };
    const auto result = camcore::detail::decide_gstreamer_probe(observation);

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::unknown);
    EXPECT_EQ(result.reason, "gstreamer_probe_output_limit_exceeded");
}

TEST(GstreamerProbeCollectorTest, UsesOnlyTheTwoFixedCommands) {
    const auto result = camcore::detail::collect_gstreamer_probe(
        successful_gstreamer_runner
    );

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::verified);
    EXPECT_EQ(result.reason, "gstreamer_verified");
}

TEST(GstreamerProbeCollectorTest, PreservesMissingElementFromNonZeroInventory) {
    const auto result = camcore::detail::collect_gstreamer_probe(
        partial_inventory_runner
    );

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::unknown);
    EXPECT_EQ(result.reason, "gstreamer_elements_missing");
}

TEST(GstreamerProbeCollectorTest, AcceptsMixedInventoryLineFormats) {
    const auto result = camcore::detail::collect_gstreamer_probe(
        mixed_inventory_runner
    );

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::verified);
    EXPECT_EQ(result.reason, "gstreamer_verified");
}
