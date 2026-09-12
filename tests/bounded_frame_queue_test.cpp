#include "../src/bounded_frame_queue.hpp"

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <future>
#include <thread>
#include <type_traits>

using camcore::detail::BoundedFrameQueue;
using camcore::detail::FrameMetadata;
using camcore::detail::FramePool;
using camcore::detail::FrameQueuePopStatus;
using camcore::detail::FrameQueuePushStatus;

static_assert(!std::is_copy_constructible_v<BoundedFrameQueue>);
static_assert(!std::is_copy_assignable_v<BoundedFrameQueue>);

namespace {

FrameMetadata metadata(const std::uint32_t sequence) {
  return FrameMetadata{1U, sequence, 1000 + sequence, 1280U, 720U,
                       0x47504a4dU};
}

camcore::detail::FrameLease make_lease(FramePool& pool,
                                       const std::uint32_t sequence) {
  auto lease = pool.try_acquire();
  EXPECT_TRUE(lease.has_value());
  if (!lease.has_value()) {
    return {};
  }
  const std::uint8_t byte = static_cast<std::uint8_t>(sequence);
  EXPECT_TRUE(lease->copy_from(&byte, 1U, metadata(sequence)));
  return std::move(*lease);
}

TEST(BoundedFrameQueueTest, PreservesFifoAndMetadataWithoutCopyingLease) {
  FramePool pool{3U, 8U};
  BoundedFrameQueue queue{2U};

  auto first = make_lease(pool, 10U);
  auto second = make_lease(pool, 20U);
  ASSERT_EQ(queue.try_push(std::move(first)), FrameQueuePushStatus::Accepted);
  ASSERT_EQ(queue.try_push(std::move(second)),
            FrameQueuePushStatus::Accepted);
  EXPECT_FALSE(first.valid());
  EXPECT_FALSE(second.valid());
  EXPECT_EQ(queue.size(), 2U);

  auto popped_first = queue.try_pop();
  ASSERT_EQ(popped_first.status, FrameQueuePopStatus::Item);
  ASSERT_TRUE(popped_first.lease.has_value());
  EXPECT_EQ(popped_first.lease->metadata().sequence, 10U);
  EXPECT_EQ(popped_first.lease->data()[0], 10U);

  auto popped_second = queue.try_pop();
  ASSERT_EQ(popped_second.status, FrameQueuePopStatus::Item);
  ASSERT_TRUE(popped_second.lease.has_value());
  EXPECT_EQ(popped_second.lease->metadata().sequence, 20U);
  EXPECT_EQ(popped_second.lease->data()[0], 20U);
  EXPECT_EQ(queue.try_pop().status, FrameQueuePopStatus::Empty);
}

TEST(BoundedFrameQueueTest, FullQueueRejectsPushAndLeavesLeaseWithCaller) {
  FramePool pool{2U, 8U};
  BoundedFrameQueue queue{1U};

  auto first = make_lease(pool, 1U);
  auto second = make_lease(pool, 2U);
  ASSERT_EQ(queue.try_push(std::move(first)), FrameQueuePushStatus::Accepted);
  ASSERT_EQ(queue.try_push(std::move(second)), FrameQueuePushStatus::Full);
  EXPECT_TRUE(second.valid());
  EXPECT_EQ(pool.in_use_count(), 2U);

  second.release();
  auto popped = queue.try_pop();
  ASSERT_EQ(popped.status, FrameQueuePopStatus::Item);
  ASSERT_TRUE(popped.lease.has_value());
  EXPECT_EQ(pool.in_use_count(), 1U);
  popped.lease->release();
  EXPECT_EQ(pool.in_use_count(), 0U);
}

TEST(BoundedFrameQueueTest, CloseRejectsNewPushButAllowsExistingItemsToDrain) {
  FramePool pool{2U, 8U};
  BoundedFrameQueue queue{2U};

  auto first = make_lease(pool, 7U);
  ASSERT_EQ(queue.try_push(std::move(first)), FrameQueuePushStatus::Accepted);
  queue.close();
  EXPECT_TRUE(queue.closed());

  auto rejected = make_lease(pool, 8U);
  ASSERT_EQ(queue.try_push(std::move(rejected)),
            FrameQueuePushStatus::Closed);
  EXPECT_TRUE(rejected.valid());
  rejected.release();

  auto drained = queue.wait_pop();
  ASSERT_EQ(drained.status, FrameQueuePopStatus::Item);
  ASSERT_TRUE(drained.lease.has_value());
  EXPECT_EQ(drained.lease->metadata().sequence, 7U);
  EXPECT_EQ(queue.wait_pop().status, FrameQueuePopStatus::Closed);
  EXPECT_EQ(queue.try_pop().status, FrameQueuePopStatus::Closed);
}

TEST(BoundedFrameQueueTest, CloseWakesAWaitingConsumer) {
  BoundedFrameQueue queue{1U};
  auto waiter = std::async(std::launch::async, [&queue] {
    return queue.wait_pop();
  });

  queue.close();
  ASSERT_EQ(waiter.wait_for(std::chrono::seconds{1}),
            std::future_status::ready);
  const auto result = waiter.get();
  EXPECT_EQ(result.status, FrameQueuePopStatus::Closed);
  EXPECT_FALSE(result.lease.has_value());
}

TEST(BoundedFrameQueueTest, TimedWaitReturnsEmptySoConsumerCanPollOtherEvents) {
  BoundedFrameQueue queue{1U};
  const auto started = std::chrono::steady_clock::now();
  const auto result = queue.wait_pop_for(std::chrono::milliseconds{5});
  const auto elapsed = std::chrono::steady_clock::now() - started;

  EXPECT_EQ(result.status, FrameQueuePopStatus::Empty);
  EXPECT_FALSE(result.lease.has_value());
  EXPECT_GE(elapsed, std::chrono::milliseconds{1});
}

TEST(BoundedFrameQueueTest, DestructorReturnsQueuedLeasesToPool) {
  FramePool pool{2U, 8U};
  {
    BoundedFrameQueue queue{2U};
    auto first = make_lease(pool, 30U);
    auto second = make_lease(pool, 40U);
    ASSERT_EQ(queue.try_push(std::move(first)),
              FrameQueuePushStatus::Accepted);
    ASSERT_EQ(queue.try_push(std::move(second)),
              FrameQueuePushStatus::Accepted);
    EXPECT_EQ(pool.in_use_count(), 2U);
  }
  EXPECT_EQ(pool.available_count(), pool.slot_count());
}

TEST(BoundedFrameQueueTest, ZeroCapacityQueueIsAlwaysFullUntilClosed) {
  FramePool pool{1U, 8U};
  BoundedFrameQueue queue{0U};
  auto lease = make_lease(pool, 50U);

  EXPECT_EQ(queue.capacity(), 0U);
  EXPECT_EQ(queue.try_push(std::move(lease)), FrameQueuePushStatus::Full);
  EXPECT_TRUE(lease.valid());
  lease.release();
  EXPECT_EQ(queue.try_pop().status, FrameQueuePopStatus::Empty);
  queue.close();
  EXPECT_EQ(queue.try_pop().status, FrameQueuePopStatus::Closed);
}

}  // namespace
