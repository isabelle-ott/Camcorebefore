#include "capture/capture_producer.hpp"
#include "v4l2_probe_test_support.hpp"

#include <gtest/gtest.h>
#include <linux/videodev2.h>

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace {

constexpr camcore::detail::V4l2CaptureFormat target_format{
    1280U, 720U, V4L2_PIX_FMT_MJPEG};

void prepare_capture(FakeV4l2Syscalls& fake, void* const first,
                     void* const second) {
  fake.set_format_response.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
  fake.set_format_response.fmt.pix.width = target_format.width;
  fake.set_format_response.fmt.pix.height = target_format.height;
  fake.set_format_response.fmt.pix.pixelformat = target_format.pixel_format;
  fake.requestbuffers_response.count = 2U;
  fake.querybuffer_responses.resize(2U);
  fake.querybuffer_responses[0].length = 8U;
  fake.querybuffer_responses[1].length = 8U;
  fake.mmap_responses = {first, second};
}

camcore::detail::V4l2CaptureInitializationResult initialize(
    FakeV4l2Syscalls& fake, std::array<std::uint8_t, 8>& first,
    std::array<std::uint8_t, 8>& second) {
  prepare_capture(fake, first.data(), second.data());
  return camcore::detail::initialize_v4l2_capture(
      "/dev/video7", target_format, 4U, fake.table());
}

void configure_one_frame(FakeV4l2Syscalls& fake, const std::uint32_t index,
                         const std::uint32_t bytes,
                         const std::uint32_t sequence) {
  fake.dqbuffer_response.index = index;
  fake.dqbuffer_response.bytesused = bytes;
  fake.dqbuffer_response.sequence = sequence;
  fake.dqbuffer_response.timestamp.tv_sec = 4;
  fake.dqbuffer_response.timestamp.tv_usec = 500;
}

camcore::detail::CaptureProducerOptions one_frame_options() {
  return camcore::detail::CaptureProducerOptions{1U, 100, std::nullopt};
}

TEST(CaptureProducerTest, CopiesThenQbufsAndPublishesOneFrame) {
  std::array<std::uint8_t, 8> first{0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U};
  std::array<std::uint8_t, 8> second{0xffU, 0xd8U, 1U, 2U,
                                     0xffU, 0xd9U, 0U, 0U};
  FakeV4l2Syscalls fake;
  auto initialized = initialize(fake, first, second);
  ASSERT_FALSE(initialized.error.has_value());
  ASSERT_TRUE(initialized.session.has_value());

  fake.poll_result = 1;
  fake.poll_revents = POLLIN;
  configure_one_frame(fake, 1U, 6U, 42U);

  camcore::detail::FramePool pool{2U, 8U};
  camcore::detail::BoundedFrameQueue queue{1U};
  const auto result = camcore::detail::run_capture_producer(
      *initialized.session, pool, queue, one_frame_options());

  EXPECT_EQ(result.status,
            camcore::detail::CaptureProducerStatus::TargetReached);
  EXPECT_EQ(result.stats.dequeued, 1U);
  EXPECT_EQ(result.stats.enqueued, 1U);
  EXPECT_EQ(result.stats.dropped_pool, 0U);
  EXPECT_EQ(result.stats.dropped_queue, 0U);
  ASSERT_EQ(queue.size(), 1U);
  auto item = queue.wait_pop();
  ASSERT_EQ(item.status, camcore::detail::FrameQueuePopStatus::Item);
  ASSERT_TRUE(item.lease.has_value());
  EXPECT_EQ(item.lease->size(), 6U);
  EXPECT_EQ(item.lease->metadata().sequence, 42U);
  EXPECT_EQ(item.lease->metadata().timestamp_microseconds, 4000500);
  EXPECT_EQ(item.lease->data()[0], 0xffU);
  EXPECT_EQ(fake.ioctl_requests[fake.ioctl_requests.size() - 2U], VIDIOC_DQBUF);
  EXPECT_EQ(fake.ioctl_requests.back(), VIDIOC_QBUF);
  EXPECT_EQ(fake.qbuffer_requests.back().index, 1U);
  item.lease->release();
  EXPECT_EQ(pool.available_count(), pool.slot_count());
  EXPECT_FALSE(initialized.session->shutdown().has_value());
}

TEST(CaptureProducerTest, RetriesTimeoutBeforeAReadyFrame) {
  std::array<std::uint8_t, 8> first{};
  std::array<std::uint8_t, 8> second{1U, 2U, 3U, 4U, 5U, 6U, 0U, 0U};
  FakeV4l2Syscalls fake;
  auto initialized = initialize(fake, first, second);
  ASSERT_FALSE(initialized.error.has_value());
  ASSERT_TRUE(initialized.session.has_value());
  fake.poll_outcomes = {{0, 0, {}}, {1, 0, {POLLIN}}};
  configure_one_frame(fake, 1U, 6U, 9U);

  camcore::detail::FramePool pool{2U, 8U};
  camcore::detail::BoundedFrameQueue queue{1U};
  const auto result = camcore::detail::run_capture_producer(
      *initialized.session, pool, queue, one_frame_options());

  EXPECT_EQ(result.status,
            camcore::detail::CaptureProducerStatus::TargetReached);
  EXPECT_EQ(result.stats.enqueued, 1U);
  EXPECT_EQ(fake.poll_calls, 2);
  auto item = queue.wait_pop();
  ASSERT_TRUE(item.lease.has_value());
  item.lease->release();
  EXPECT_FALSE(initialized.session->shutdown().has_value());
}

TEST(CaptureProducerTest, RetriesTransientEagainFromNonblockingDqbuf) {
  std::array<std::uint8_t, 8> first{};
  std::array<std::uint8_t, 8> second{1U, 2U, 3U, 4U, 5U, 6U, 0U, 0U};
  FakeV4l2Syscalls fake;
  // Initialization consumes seven successful ioctl outcomes.  The first
  // producer DQBUF then reports EAGAIN; a second ready poll/DQBUF succeeds and
  // its buffer is returned with QBUF.
  fake.ioctl_outcomes = {
      {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0},
      {0, 0}, {0, 0}, {-1, EAGAIN}, {0, 0}, {0, 0},
  };
  auto initialized = initialize(fake, first, second);
  ASSERT_FALSE(initialized.error.has_value());
  ASSERT_TRUE(initialized.session.has_value());
  fake.poll_outcomes = {{1, 0, {POLLIN}}, {1, 0, {POLLIN}}};
  configure_one_frame(fake, 1U, 6U, 15U);

  camcore::detail::FramePool pool{2U, 8U};
  camcore::detail::BoundedFrameQueue queue{1U};
  const auto result = camcore::detail::run_capture_producer(
      *initialized.session, pool, queue, one_frame_options());

  EXPECT_EQ(result.status,
            camcore::detail::CaptureProducerStatus::TargetReached);
  EXPECT_FALSE(result.error.has_value());
  EXPECT_EQ(result.stats.dequeued, 1U);
  EXPECT_EQ(result.stats.enqueued, 1U);
  EXPECT_EQ(fake.poll_calls, 2);
  auto item = queue.wait_pop();
  ASSERT_TRUE(item.lease.has_value());
  EXPECT_EQ(item.lease->metadata().sequence, 15U);
  item.lease->release();
  EXPECT_FALSE(initialized.session->shutdown().has_value());
}

TEST(CaptureProducerTest, ClosedConsumerQueueStopsBeforePollingCamera) {
  std::array<std::uint8_t, 8> first{};
  std::array<std::uint8_t, 8> second{};
  FakeV4l2Syscalls fake;
  auto initialized = initialize(fake, first, second);
  ASSERT_FALSE(initialized.error.has_value());
  ASSERT_TRUE(initialized.session.has_value());

  camcore::detail::FramePool pool{1U, 8U};
  camcore::detail::BoundedFrameQueue queue{1U};
  queue.close();
  const auto result = camcore::detail::run_capture_producer(
      *initialized.session, pool, queue, one_frame_options());

  EXPECT_EQ(result.status, camcore::detail::CaptureProducerStatus::Stopped);
  EXPECT_FALSE(result.error.has_value());
  EXPECT_EQ(fake.poll_calls, 0);
  EXPECT_FALSE(initialized.session->shutdown().has_value());
}

TEST(CaptureProducerTest, PoolExhaustionRequeuesAndCountsDroppedFrame) {
  std::array<std::uint8_t, 8> first{};
  std::array<std::uint8_t, 8> second{1U, 2U, 3U, 4U, 5U, 6U, 0U, 0U};
  FakeV4l2Syscalls fake;
  auto initialized = initialize(fake, first, second);
  ASSERT_FALSE(initialized.error.has_value());
  ASSERT_TRUE(initialized.session.has_value());
  fake.poll_outcomes = {{1, 0, {POLLIN, 0}}, {1, 0, {0, POLLIN}}};
  configure_one_frame(fake, 1U, 6U, 1U);

  camcore::detail::FramePool pool{1U, 8U};
  auto held = pool.try_acquire();
  ASSERT_TRUE(held.has_value());
  camcore::detail::BoundedFrameQueue queue{1U};
  camcore::detail::CaptureProducerOptions options{1U, 100, 9};
  const auto result = camcore::detail::run_capture_producer(
      *initialized.session, pool, queue, options);

  EXPECT_EQ(result.status, camcore::detail::CaptureProducerStatus::Stopped);
  EXPECT_EQ(result.stats.dequeued, 1U);
  EXPECT_EQ(result.stats.enqueued, 0U);
  EXPECT_EQ(result.stats.dropped_pool, 1U);
  EXPECT_EQ(fake.qbuffer_requests.back().index, 1U);
  held->release();
  EXPECT_FALSE(initialized.session->shutdown().has_value());
}

TEST(CaptureProducerTest, FullQueueDropsLeaseAfterReturningDriverBuffer) {
  std::array<std::uint8_t, 8> first{};
  std::array<std::uint8_t, 8> second{1U, 2U, 3U, 4U, 5U, 6U, 0U, 0U};
  FakeV4l2Syscalls fake;
  auto initialized = initialize(fake, first, second);
  ASSERT_FALSE(initialized.error.has_value());
  ASSERT_TRUE(initialized.session.has_value());
  fake.poll_outcomes = {{1, 0, {POLLIN, 0}}, {1, 0, {0, POLLIN}}};
  configure_one_frame(fake, 1U, 6U, 1U);

  camcore::detail::FramePool pool{2U, 8U};
  camcore::detail::BoundedFrameQueue queue{1U};
  auto existing = pool.try_acquire();
  ASSERT_TRUE(existing.has_value());
  const std::uint8_t marker = 99U;
  ASSERT_TRUE(existing->copy_from(
      &marker, 1U,
      camcore::detail::FrameMetadata{1U, 99U, 0, 1280U, 720U,
                                     V4L2_PIX_FMT_MJPEG}));
  ASSERT_EQ(queue.try_push(std::move(*existing)),
            camcore::detail::FrameQueuePushStatus::Accepted);

  camcore::detail::CaptureProducerOptions options{1U, 100, 9};
  const auto result = camcore::detail::run_capture_producer(
      *initialized.session, pool, queue, options);

  EXPECT_EQ(result.status, camcore::detail::CaptureProducerStatus::Stopped);
  EXPECT_EQ(result.stats.dropped_queue, 1U);
  EXPECT_EQ(result.stats.enqueued, 0U);
  auto retained = queue.wait_pop();
  ASSERT_TRUE(retained.lease.has_value());
  EXPECT_EQ(retained.lease->metadata().sequence, 99U);
  retained.lease->release();
  EXPECT_FALSE(initialized.session->shutdown().has_value());
}

TEST(CaptureProducerTest, RequeuesMalformedFrameAndCountsInvalidDrop) {
  std::array<std::uint8_t, 8> first{};
  std::array<std::uint8_t, 8> second{1U, 2U, 3U, 4U, 5U, 6U, 0U, 0U};
  FakeV4l2Syscalls fake;
  auto initialized = initialize(fake, first, second);
  ASSERT_FALSE(initialized.error.has_value());
  ASSERT_TRUE(initialized.session.has_value());
  fake.poll_outcomes = {{1, 0, {POLLIN, 0}}, {1, 0, {0, POLLIN}}};
  // A zero-byte DQBUF is malformed but must be returned to the driver.
  configure_one_frame(fake, 1U, 0U, 11U);

  camcore::detail::FramePool pool{1U, 8U};
  camcore::detail::BoundedFrameQueue queue{1U};
  camcore::detail::CaptureProducerOptions options{1U, 100, 9};
  const auto result = camcore::detail::run_capture_producer(
      *initialized.session, pool, queue, options);

  EXPECT_EQ(result.status, camcore::detail::CaptureProducerStatus::Stopped);
  EXPECT_EQ(result.stats.dequeued, 1U);
  EXPECT_EQ(result.stats.dropped_invalid, 1U);
  EXPECT_EQ(result.stats.enqueued, 0U);
  ASSERT_FALSE(fake.qbuffer_requests.empty());
  EXPECT_EQ(fake.qbuffer_requests.back().index, 1U);
  EXPECT_EQ(pool.available_count(), pool.slot_count());
  EXPECT_FALSE(initialized.session->shutdown().has_value());
}

TEST(CaptureProducerTest, QbufFailureStopsSessionAndReturnsStructuredError) {
  std::array<std::uint8_t, 8> first{};
  std::array<std::uint8_t, 8> second{1U, 2U, 3U, 4U, 5U, 6U, 0U, 0U};
  FakeV4l2Syscalls fake;
  auto initialized = initialize(fake, first, second);
  ASSERT_FALSE(initialized.error.has_value());
  ASSERT_TRUE(initialized.session.has_value());
  fake.ioctl_outcomes = {
      {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0},
      {0, 0}, {0, 0}, {0, 0}, {-1, EIO}, {0, 0},
  };
  fake.poll_result = 1;
  fake.poll_revents = POLLIN;
  configure_one_frame(fake, 1U, 6U, 1U);

  camcore::detail::FramePool pool{2U, 8U};
  camcore::detail::BoundedFrameQueue queue{1U};
  const auto result = camcore::detail::run_capture_producer(
      *initialized.session, pool, queue, one_frame_options());

  EXPECT_EQ(result.status, camcore::detail::CaptureProducerStatus::Error);
  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->code, "buffer_queue_failed");
  EXPECT_FALSE(initialized.session->streaming());
  EXPECT_EQ(pool.available_count(), pool.slot_count());
  EXPECT_EQ(queue.try_pop().status,
            camcore::detail::FrameQueuePopStatus::Closed);
}

}  // namespace
