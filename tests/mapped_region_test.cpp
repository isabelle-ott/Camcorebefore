#include <gtest/gtest.h>

#include "../src/mapped_region.hpp"

TEST(MappedRegionTest, DefaultRegionIsInvalid)
{
    const camcore::detail::MappedRegion
    region{};

    EXPECT_FALSE(region.valid());
    EXPECT_EQ(region.data(), nullptr);
    EXPECT_EQ(region.size(), 0U);
}

TEST(MappedRegionTest, RejectsZeroLengthRegion) {
    int sentinel = 0;
    const camcore::detail::MappedRegion
    region{&sentinel, 0U};

    EXPECT_FALSE(region.valid());
    EXPECT_EQ(region.data(), nullptr);
    EXPECT_EQ(region.size(), 0U);
}