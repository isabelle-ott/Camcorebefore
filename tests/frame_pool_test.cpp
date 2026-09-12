#include "../src/frame_pool.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

using camcore::detail::FrameLease;
using camcore::detail::FrameMetadata;
using camcore::detail::FramePool;

static_assert(!std::is_copy_constructible_v<FrameLease>);
static_assert(!std::is_copy_assignable_v<FrameLease>);
static_assert(std::is_nothrow_move_constructible_v<FrameLease>);
static_assert(std::is_nothrow_move_assignable_v<FrameLease>);
static_assert(std::is_nothrow_destructible_v<FrameLease>);
static_assert(!std::is_copy_constructible_v<FramePool>);
static_assert(!std::is_copy_assignable_v<FramePool>);

namespace {

FrameMetadata metadata(const std::size_t bytes, const std::uint32_t sequence) {
  return FrameMetadata{bytes, sequence, 1234567, 1280, 720, 0x47504a4dU};
}

TEST(FramePoolTest, AcquiresExactlyFixedNumberOfStableSlots) {
  FramePool pool{3U, 64U};

  auto first = pool.try_acquire();
  auto second = pool.try_acquire();
  auto third = pool.try_acquire();

  ASSERT_TRUE(first.has_value());
  ASSERT_TRUE(second.has_value());
  ASSERT_TRUE(third.has_value());
  EXPECT_FALSE(pool.try_acquire().has_value());
  EXPECT_EQ(pool.slot_count(), 3U);
  EXPECT_EQ(pool.slot_capacity(), 64U);
  EXPECT_EQ(pool.available_count(), 0U);

  // 槽位地址在 pool 生命周期内不因获取顺序改变。
  EXPECT_NE(first->data(), second->data());
  EXPECT_NE(first->data(), third->data());
  EXPECT_NE(second->data(), third->data());
}

TEST(FramePoolTest, ReleaseMakesTheSameCapacityAvailableAgain) {
  FramePool pool{1U, 32U};

  auto lease = pool.try_acquire();
  ASSERT_TRUE(lease.has_value());
  EXPECT_EQ(lease->capacity(), 32U);
  EXPECT_EQ(pool.available_count(), 0U);

  const auto address = lease->data();
  lease->release();

  EXPECT_FALSE(lease->valid());
  EXPECT_EQ(pool.available_count(), 1U);

  auto reacquired = pool.try_acquire();
  ASSERT_TRUE(reacquired.has_value());
  EXPECT_EQ(reacquired->data(), address);
}

TEST(FramePoolTest, MoveTransfersOnlyLeaseAndReturnsSlotOnce) {
  FramePool pool{1U, 32U};

  {
    auto source = pool.try_acquire();
    ASSERT_TRUE(source.has_value());
    const auto address = source->data();

    FrameLease destination{std::move(*source)};
    EXPECT_FALSE(source->valid());
    EXPECT_TRUE(destination.valid());
    EXPECT_EQ(destination.data(), address);
    EXPECT_EQ(pool.available_count(), 0U);

    source->release();
    EXPECT_EQ(pool.available_count(), 0U);
    destination.release();
    EXPECT_EQ(pool.available_count(), 1U);
    destination.release();
    EXPECT_EQ(pool.available_count(), 1U);
  }

  EXPECT_TRUE(pool.try_acquire().has_value());
}

TEST(FramePoolTest, MoveAssignmentReleasesDestinationBeforeTakingSource) {
  FramePool pool{2U, 32U};
  auto source = pool.try_acquire();
  auto destination = pool.try_acquire();
  ASSERT_TRUE(source.has_value());
  ASSERT_TRUE(destination.has_value());
  const auto source_address = source->data();
  const auto destination_address = destination->data();

  *destination = std::move(*source);

  EXPECT_FALSE(source->valid());
  EXPECT_TRUE(destination->valid());
  EXPECT_EQ(destination->data(), source_address);
  EXPECT_EQ(pool.available_count(), 1U);

  auto reacquired = pool.try_acquire();
  ASSERT_TRUE(reacquired.has_value());
  EXPECT_EQ(reacquired->data(), destination_address);
}

TEST(FramePoolTest, CopyFromStoresBytesAndMetadataWithoutGrowingSlot) {
  FramePool pool{1U, 8U};
  auto lease = pool.try_acquire();
  ASSERT_TRUE(lease.has_value());

  const std::uint8_t input[]{1U, 2U, 3U, 4U, 5U};
  const auto frame_metadata = metadata(sizeof(input), 42U);
  ASSERT_TRUE(lease->copy_from(input, sizeof(input), frame_metadata));

  EXPECT_EQ(lease->size(), sizeof(input));
  EXPECT_EQ(lease->metadata().bytes_used, sizeof(input));
  EXPECT_EQ(lease->metadata().sequence, 42U);
  EXPECT_EQ(lease->metadata().timestamp_microseconds, 1234567);
  EXPECT_EQ(lease->metadata().width, 1280U);
  EXPECT_EQ(lease->metadata().height, 720U);
  EXPECT_EQ(lease->metadata().pixel_format, 0x47504a4dU);
  EXPECT_EQ(std::memcmp(lease->data(), input, sizeof(input)), 0);
}

TEST(FramePoolTest, RejectsOversizedFrameAndKeepsLeaseAvailableForRetry) {
  FramePool pool{1U, 4U};
  auto lease = pool.try_acquire();
  ASSERT_TRUE(lease.has_value());

  const std::uint8_t input[]{1U, 2U, 3U, 4U, 5U};
  EXPECT_FALSE(lease->copy_from(input, sizeof(input), metadata(sizeof(input), 1U)));
  EXPECT_EQ(lease->size(), 0U);
  EXPECT_EQ(pool.available_count(), 0U);

  lease->release();
  EXPECT_EQ(pool.available_count(), 1U);
  EXPECT_TRUE(pool.try_acquire().has_value());
}

TEST(FramePoolTest, RejectsNullSourceForNonEmptyFrame) {
  FramePool pool{1U, 4U};
  auto lease = pool.try_acquire();
  ASSERT_TRUE(lease.has_value());

  EXPECT_FALSE(lease->write(nullptr, 1U, metadata(1U, 1U)));
  EXPECT_EQ(lease->size(), 0U);
}

TEST(FramePoolTest, PoolStateOutlivesPoolUntilLeaseIsReleased) {
  FrameLease lease;
  const void* address = nullptr;
  {
    FramePool pool{1U, 16U};
    auto acquired = pool.try_acquire();
    ASSERT_TRUE(acquired.has_value());
    address = acquired->data();
    lease = std::move(*acquired);
  }

  // Lease 仍拥有其控制状态，不能悬空指向已经析构的 FramePool。
  EXPECT_TRUE(lease.valid());
  EXPECT_EQ(lease.data(), address);
  EXPECT_EQ(lease.capacity(), 16U);
  lease.release();
  EXPECT_FALSE(lease.valid());
}

TEST(FramePoolTest, ConcurrentAcquireAndReleasePreservesCapacity) {
  FramePool pool{4U, 32U};
  constexpr int thread_count = 8;
  constexpr int iterations = 500;
  std::atomic<int> acquired_count{0};
  std::vector<std::thread> workers;
  workers.reserve(thread_count);

  for (int thread = 0; thread < thread_count; ++thread) {
    workers.emplace_back([&pool, &acquired_count]() {
      for (int iteration = 0; iteration < iterations; ++iteration) {
        auto lease = pool.try_acquire();
        if (!lease.has_value()) {
          std::this_thread::yield();
          continue;
        }
        ++acquired_count;
        lease->release();
      }
    });
  }
  for (auto& worker : workers) {
    worker.join();
  }

  EXPECT_EQ(pool.available_count(), pool.slot_count());
  EXPECT_EQ(pool.in_use_count(), 0U);
  EXPECT_GT(acquired_count.load(), 0);
}

}  // namespace
