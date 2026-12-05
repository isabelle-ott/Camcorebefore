#include <gtest/gtest.h>

#include "doctor/kernel_probe.hpp"

#include <cerrno>
#include <string>


namespace {

camcore::detail::KernelObservation read_successful_kernel() {
    return {
        true,
        "6.8.0-1-generic",
        "x86_64",
        0
    };
}

camcore::detail::KernelObservation read_failed_kernel() {
    return {
        false,
        "",
        "",
        EIO
    };
}

camcore::detail::KernelObservation read_kernel_without_release() {
    return {
        true,
        "",
        "x86_64",
        0
    };
}

camcore::detail::KernelObservation read_kernel_without_machine() {
    return {
        true,
        "6.8.0-1-generic",
        "",
        0
    };
}

} // namespace


TEST(KernelProbeTest, DecidesSuccessObservation) {
    const auto result = camcore::detail::decide_kernel_probe(read_successful_kernel());
    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::verified);
    EXPECT_EQ(result.summary, "kernel observation verified");
    ASSERT_EQ(result.evidence.size(), 2U);
    EXPECT_EQ(result.evidence.at(0), "6.8.0-1-generic");
    EXPECT_EQ(result.evidence.at(1), "x86_64");
    EXPECT_EQ(result.reason, "uname_fields_present");
}

TEST(KernelProbeTest, DecidesFailureObservation) {
    const auto result = camcore::detail::decide_kernel_probe(read_failed_kernel());
    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::unknown);
    EXPECT_EQ(result.summary, "unable to read kernel observation");
    EXPECT_EQ(result.evidence.size(), 1U);
    EXPECT_EQ(
        result.evidence.at(0),
        std::string{"errno="} + std::to_string(EIO)
    );
    EXPECT_EQ(result.reason, "uname_failed");
}

TEST(KernelProbeDecisionTest, RejectsMissingRelease) {
    const auto result =
        camcore::detail::decide_kernel_probe(read_kernel_without_release());

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::unknown);
    EXPECT_EQ(result.summary, "kernel metadata incomplete");
    EXPECT_TRUE(result.evidence.empty());
    EXPECT_EQ(result.reason, "uname_incomplete");
}

TEST(KernelProbeDecisionTest, RejectsMissingMachine) {
    const auto result =
        camcore::detail::decide_kernel_probe(read_kernel_without_machine());

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::unknown);
    EXPECT_EQ(result.summary, "kernel metadata incomplete");
    EXPECT_TRUE(result.evidence.empty());
    EXPECT_EQ(result.reason, "uname_incomplete");
}

TEST(KernelProbeCollectorTest, UsesInjectedReader) {
    const auto result =
        camcore::detail::collect_kernel_probe(read_successful_kernel);

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::verified);
    EXPECT_EQ(result.reason, "uname_fields_present");
}