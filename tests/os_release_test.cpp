#include <gtest/gtest.h>

#include "../src/os_release.hpp"

namespace {

camcore::detail::OsReleaseReadResult read_valid_os_release() {
    return {
        true,
        "NAME=Ubuntu\nID=ubuntu\nVERSION_ID=24.04\n",
        "read_ok"
    };
}

camcore::detail::OsReleaseReadResult fail_to_read_os_release() {

    return {
        false,
        {},
        "os_release_open_failed"
    };
}

} // namespace

TEST(OsReleaseCollectorTest, ParsesSuccessfulRead) {
    const auto result = camcore::detail::collect_os_probe(read_valid_os_release);
    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::verified);
    EXPECT_EQ(result.summary, "os-release metadata verified");
    ASSERT_EQ(result.evidence.size(), 2U);
    EXPECT_EQ(result.evidence.at(0), "ID=ubuntu");
    EXPECT_EQ(result.evidence.at(1), "VERSION_ID=24.04");
    EXPECT_EQ(result.reason, "required_fields_present");
}

TEST(OsReleaseCollectorTest,ConvertsReadFailureToUnknown) {
    const auto result = camcore::detail::collect_os_probe(fail_to_read_os_release);
    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::unknown);
    EXPECT_EQ(result.summary, "unable to read os-release metadata");
    EXPECT_TRUE(result.evidence.empty());
    EXPECT_EQ(result.reason, "os_release_open_failed");
}
