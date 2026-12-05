#include <gtest/gtest.h>

#include "doctor/cpu_probe.hpp"

#include <cerrno>
#include <string>
#include <string_view>

namespace {

constexpr std::string_view rk3588_model{
    "Rockchip RK3588 EVB1 LP4 V10 Board\0 \n",
    sizeof("Rockchip RK3588 EVB1 LP4 V10 Board\0 \n") - 1U
};

camcore::detail::CpuObservation read_arm_cpu() {
    return {
        true,
        "processor\t: 0\n"
        "Processor\t: ARMv8 Processor rev 1 (v8l)\n"
        "CPU architecture\t: 8\n",
        "aarch64",
        std::string{
            rk3588_model.data(),
            rk3588_model.size()
        },
        0
    };
}

camcore::detail::CpuObservation read_x86_cpu_without_device_tree() {
    return {
        true,
        "processor\t: 0\n"
        "model name\t: Intel(R) Core(TM) i7-1260P\n",
        "x86_64",
        {},
        0
    };
}

camcore::detail::CpuObservation fail_to_read_cpu() {
    return {false, {}, {}, {}, EIO};
}

} // namespace

TEST(CpuProbeTest, VerifiesArmCpuOnRk3588) {
    constexpr std::string_view cpuinfo =
        "processor\t: 0\n"
        "Processor\t: ARMv8 Processor rev 1 (v8l)\n"
        "CPU architecture\t: 8\n";

    const auto result = camcore::detail::parse_cpu_information(
        cpuinfo,
        "aarch64",
        rk3588_model
    );

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::verified);
    EXPECT_EQ(result.reason, "cpu_identity_present");
    ASSERT_EQ(result.evidence.size(), 2U);
    EXPECT_EQ(result.evidence.at(0), "aarch64");
    EXPECT_EQ(result.evidence.at(1), "Rockchip RK3588 EVB1 LP4 V10 Board");
}

TEST(CpuProbeTest, VerifiesX86CpuUsingModelName) {
    constexpr std::string_view cpuinfo =
        "processor\t: 0\n"
        "model name\t: Intel(R) Core(TM) i7-1260P\n";

    const auto result = camcore::detail::parse_cpu_information(
        cpuinfo,
        "x86_64",
        ""
    );

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::verified);
    EXPECT_EQ(result.reason, "cpu_identity_present");
    ASSERT_EQ(result.evidence.size(), 2U);
    EXPECT_EQ(result.evidence.at(0), "x86_64");
    EXPECT_EQ(result.evidence.at(1), "Intel(R) Core(TM) i7-1260P");
}

TEST(CpuProbeTest, ReportsMissingModelWhenArchitectureExists) {
    constexpr std::string_view cpuinfo = "processor\t: 0\n";

    const auto result = camcore::detail::parse_cpu_information(
        cpuinfo,
        "x86_64",
        ""
    );

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::unknown);
    EXPECT_EQ(result.reason, "model_missing");
}

TEST(CpuProbeTest, ReportsIncompleteMetadataForDamagedCpuInfo) {
    constexpr std::string_view cpuinfo = "not valid cpu information";

    const auto result = camcore::detail::parse_cpu_information(
        cpuinfo,
        "",
        ""
    );

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::unknown);
    EXPECT_EQ(result.reason, "cpu_metadata_incomplete");
}

TEST(CpuCollectorTest, UsesInjectedReaderAndDelegatesToParser) {
    const auto result = camcore::detail::collect_cpu_information(read_arm_cpu);

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::verified);
    EXPECT_EQ(result.reason, "cpu_identity_present");
    ASSERT_EQ(result.evidence.size(), 2U);
    EXPECT_EQ(result.evidence.at(0), "aarch64");
    EXPECT_EQ(result.evidence.at(1), "Rockchip RK3588 EVB1 LP4 V10 Board");
}

TEST(CpuCollectorTest, TreatsMissingDeviceTreeModelAsOptional) {
    const auto result =
        camcore::detail::collect_cpu_information(read_x86_cpu_without_device_tree);

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::verified);
    EXPECT_EQ(result.reason, "cpu_identity_present");
}

TEST(CpuCollectorTest, ConvertsCpuInfoReadFailureToUnknown) {
    const auto result = camcore::detail::collect_cpu_information(fail_to_read_cpu);

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::unknown);
    EXPECT_EQ(result.reason, "cpu_metadata_read_failed");
    ASSERT_EQ(result.evidence.size(), 1U);
    EXPECT_EQ(result.evidence.at(0), "errno=" + std::to_string(EIO));
}

TEST(CpuCollectorTest, RejectsMissingReader) {
    const auto result = camcore::detail::collect_cpu_information(nullptr);

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::unknown);
    EXPECT_EQ(result.reason, "cpu_reader_missing");
}
