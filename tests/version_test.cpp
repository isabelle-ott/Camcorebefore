#include <gtest/gtest.h>

#include "camcore/version.hpp"

TEST(VersionTest, ReturnsProjectVersion) {
    EXPECT_EQ(camcore::version(), "0.2.0");
}
