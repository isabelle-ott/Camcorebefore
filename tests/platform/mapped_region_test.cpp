#include <gtest/gtest.h>

#include "platform/mapped_region.hpp"
#include <sys/mman.h>
#include <utility>
#include <cerrno>
#include <type_traits>

static_assert(
    !std::is_copy_constructible_v<camcore::detail::MappedRegion>);

static_assert(
    !std::is_copy_assignable_v<camcore::detail::MappedRegion>);

static_assert(
    std::is_nothrow_destructible_v<camcore::detail::MappedRegion>);

static_assert(
    std::is_nothrow_move_constructible_v<camcore::detail::MappedRegion>);

static_assert(
    std::is_nothrow_move_assignable_v<camcore::detail::MappedRegion>);

namespace {
int unmap_call_count = 0;
void *unmapped_address = nullptr;
std::size_t unmapped_length = 0U;

int counting_unmap(void *const address, const std::size_t length) noexcept {
  ++unmap_call_count;
  unmapped_address = address;
  unmapped_length = length;
  return 0;
}

int cleanup_failure_count = 0;
void *reported_failure_address = nullptr;
std::size_t reported_failure_length = 0U;
int reported_error_number = 0;

int failing_unmap(void *const, const std::size_t) noexcept {
  ++unmap_call_count;
  errno = EIO;
  return -1;
}

void record_cleanup_failure(void *const address, const std::size_t length,
                            const int error_number) noexcept {
  ++cleanup_failure_count;
  reported_failure_address = address;
  reported_failure_length = length;
  reported_error_number = error_number;
}

} // namespace

TEST(MappedRegionTest, DefaultRegionIsInvalid) {
  const camcore::detail::MappedRegion region{};

  EXPECT_FALSE(region.valid());
  EXPECT_EQ(region.data(), nullptr);
  EXPECT_EQ(region.size(), 0U);
}

TEST(MappedRegionTest, RejectsZeroLengthRegion) {
  int sentinel = 0;
  const camcore::detail::MappedRegion region{&sentinel, 0U};

  EXPECT_FALSE(region.valid());
  EXPECT_EQ(region.data(), nullptr);
  EXPECT_EQ(region.size(), 0U);
}

TEST(MappedRegionTest, RejectsNullAddress) {
  const camcore::detail::MappedRegion region{nullptr, 4096U};

  EXPECT_FALSE(region.valid());
  EXPECT_EQ(region.data(), nullptr);
  EXPECT_EQ(region.size(), 0U);
}

TEST(MappedRegionTest, RejectsMapFailed) {
  const camcore::detail::MappedRegion region{MAP_FAILED, 4096U};

  EXPECT_FALSE(region.valid());
  EXPECT_EQ(region.data(), nullptr);
  EXPECT_EQ(region.size(), 0U);
}

TEST(MappedRegionTest, MoveConstructionTransfersOwnership) {
  constexpr std::size_t mapping_length = 4096U;

  void *const address = ::mmap(nullptr, mapping_length, PROT_READ | PROT_WRITE,
                               MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  ASSERT_NE(address, MAP_FAILED);

  camcore::detail::MappedRegion source{address, mapping_length};
  camcore::detail::MappedRegion destination{std::move(source)};

  EXPECT_FALSE(source.valid());
  EXPECT_EQ(source.data(), nullptr);
  EXPECT_EQ(source.size(), 0U);

  EXPECT_TRUE(destination.valid());
  EXPECT_EQ(destination.data(), address);
  EXPECT_EQ(destination.size(), mapping_length);
}

TEST(MappedRegionTest, DestructorCallsUnmapExactlyOnce) {
  int sentinel = 0;
  unmap_call_count = 0;
  unmapped_address = nullptr;
  unmapped_length = 0U;

  {
    const camcore::detail::MappedRegion region{&sentinel, 4096U,
                                               &counting_unmap};
  }

  EXPECT_EQ(unmap_call_count, 1);
  EXPECT_EQ(unmapped_address, &sentinel);
  EXPECT_EQ(unmapped_length, 4096U);
}

TEST(MappedRegionTest, MoveAssignmentReleasesDestinationFirst) {
  int source_sentinel = 0;
  int destination_sentinel = 0;

  unmap_call_count = 0;
  unmapped_address = nullptr;
  unmapped_length = 0U;

  {
    camcore::detail::MappedRegion source{&source_sentinel, 4096U,
                                         &counting_unmap};

    camcore::detail::MappedRegion destination{&destination_sentinel, 4096U,
                                              &counting_unmap};

    destination = std::move(source);

    EXPECT_FALSE(source.valid());
    EXPECT_TRUE(destination.valid());
    EXPECT_EQ(destination.data(), &source_sentinel);
    EXPECT_EQ(destination.size(), 4096U);

    // assignment 先释放 destination 的旧资源
    EXPECT_EQ(unmap_call_count, 1);
    EXPECT_EQ(unmapped_address, &destination_sentinel);
  }

  // 离开作用域时再释放 source 原来的资源
  EXPECT_EQ(unmap_call_count, 2);
}

TEST(MappedRegionTest, ResetUnmapsOnlyOnce) {
  int sentinel = 0;
  unmap_call_count = 0;

  {
    camcore::detail::MappedRegion region{&sentinel, 4096U, &counting_unmap};

    region.reset();

    EXPECT_FALSE(region.valid());
    EXPECT_EQ(region.data(), nullptr);
    EXPECT_EQ(region.size(), 0U);

    region.reset();
    EXPECT_EQ(unmap_call_count, 1);
  }

  EXPECT_EQ(unmap_call_count, 1);
}

TEST(MappedRegionTest, UnmapFailureIsReportedOnceWithoutRetry) {
  int sentinel = 0;

  unmap_call_count = 0;
  cleanup_failure_count = 0;
  reported_failure_address = nullptr;
  reported_failure_length = 0U;
  reported_error_number = 0;

  {
    camcore::detail::MappedRegion region{&sentinel, 4096U, &failing_unmap,
                                         &record_cleanup_failure};

    region.reset();

    EXPECT_FALSE(region.valid());
    EXPECT_EQ(region.data(), nullptr);
    EXPECT_EQ(region.size(), 0U);

    region.reset();
  }

  EXPECT_EQ(unmap_call_count, 1);
  EXPECT_EQ(cleanup_failure_count, 1);
  EXPECT_EQ(reported_failure_address, &sentinel);
  EXPECT_EQ(reported_failure_length, 4096U);
  EXPECT_EQ(reported_error_number, EIO);
}


TEST(MappedRegionTest, MoveAssignmentTransfersCleanupFailureSink) {
    int source_sentinel = 0;
    int destination_sentinel = 0;

    unmap_call_count = 0;
    cleanup_failure_count = 0;
    reported_failure_address = nullptr;
    reported_failure_length = 0U;
    reported_error_number = 0;

    {
      camcore::detail::MappedRegion source{
          &source_sentinel,
          4096U,
          &failing_unmap,
          &record_cleanup_failure,
      };

      camcore::detail::MappedRegion destination{
          &destination_sentinel,
          4096U,
          &counting_unmap,
      };

      destination = std::move(source);

      EXPECT_FALSE(source.valid());
      EXPECT_TRUE(destination.valid());
      EXPECT_EQ(destination.data(), &source_sentinel);
      EXPECT_EQ(destination.size(), 4096U);
    }

    // move assignment 先释放 destination 的旧资源，
    // 作用域结束时释放 source 转移来的资源。
    EXPECT_EQ(unmap_call_count, 2);

    // source 的 failure sink 必须跟着资源一起转移。
    EXPECT_EQ(cleanup_failure_count, 1);
    EXPECT_EQ(reported_failure_address, &source_sentinel);
    EXPECT_EQ(reported_failure_length, 4096U);
    EXPECT_EQ(reported_error_number, EIO);
  }
