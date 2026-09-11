#include "../src/v4l2_capture.hpp"
#include "../src/v4l2_capture_command.hpp"
#include "v4l2_probe_test_support.hpp"

#include <gtest/gtest.h>
#include <linux/videodev2.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <future>
#include <thread>
#include <vector>

namespace {

constexpr camcore::detail::V4l2CaptureFormat target_format{
    1280U, 720U, V4L2_PIX_FMT_MJPEG};

void prepare_two_buffer_capture(FakeV4l2Syscalls &fake, void *const first,
                                void *const second) {
  fake.set_format_response.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
  fake.set_format_response.fmt.pix.width = target_format.width;
  fake.set_format_response.fmt.pix.height = target_format.height;
  fake.set_format_response.fmt.pix.pixelformat = target_format.pixel_format;
  fake.requestbuffers_response.count = 2U;
  fake.querybuffer_responses.resize(2U);
  fake.querybuffer_responses[0].length = 8U;
  fake.querybuffer_responses[0].m.offset = 0U;
  fake.querybuffer_responses[1].length = 8U;
  fake.querybuffer_responses[1].m.offset = 4096U;
  fake.mmap_responses = {first, second};
}

TEST(V4l2CaptureLifecycleTest,
     InitializesTwoBuffersAndShutsDownInReverseResourceOrder) {
  std::array<std::uint8_t, 8> first{};
  std::array<std::uint8_t, 8> second{};
  FakeV4l2Syscalls fake;
  prepare_two_buffer_capture(fake, first.data(), second.data());

  {
    auto result = camcore::detail::initialize_v4l2_capture(
        "/dev/video7", target_format, 4U, fake.table());

    ASSERT_FALSE(result.error.has_value());
    ASSERT_TRUE(result.session.has_value());
    EXPECT_EQ(result.session->buffer_count(), 2U);
    EXPECT_EQ(fake.close_calls, 0);
    EXPECT_EQ(fake.munmap_calls, 0);

    const std::vector<unsigned long> expected_requests{
        VIDIOC_S_FMT,   VIDIOC_REQBUFS, VIDIOC_QUERYBUF, VIDIOC_QUERYBUF,
        VIDIOC_QBUF,    VIDIOC_QBUF,    VIDIOC_STREAMON};
    EXPECT_EQ(fake.ioctl_requests, expected_requests);

    const auto shutdown_error = result.session->shutdown();
    EXPECT_FALSE(shutdown_error.has_value());
    ASSERT_GE(fake.call_order.size(), 4U);
    const auto suffix = fake.call_order.end() - 4;
    EXPECT_EQ(suffix[0], FakeV4l2Syscalls::CallKind::Ioctl);
    EXPECT_EQ(suffix[1], FakeV4l2Syscalls::CallKind::Munmap);
    EXPECT_EQ(suffix[2], FakeV4l2Syscalls::CallKind::Munmap);
    EXPECT_EQ(suffix[3], FakeV4l2Syscalls::CallKind::Close);
    EXPECT_EQ(fake.ioctl_requests.back(), VIDIOC_STREAMOFF);
  }

  EXPECT_EQ(fake.close_calls, 1);
  EXPECT_EQ(fake.munmap_calls, 2);
  EXPECT_EQ(std::count(fake.ioctl_requests.begin(), fake.ioctl_requests.end(),
                       VIDIOC_STREAMOFF),
            1);
}

TEST(V4l2CaptureLifecycleTest,
     StreamOnFailureUnmapsAndClosesWithoutCallingStreamOff) {
  std::array<std::uint8_t, 8> first{};
  std::array<std::uint8_t, 8> second{};
  FakeV4l2Syscalls fake;
  prepare_two_buffer_capture(fake, first.data(), second.data());
  fake.ioctl_outcomes = {{0, 0},  {0, 0}, {0, 0}, {0, 0},
                         {0, 0},  {0, 0}, {-1, EIO}};

  const auto result = camcore::detail::initialize_v4l2_capture(
      "/dev/video7", target_format, 4U, fake.table());

  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->code, "stream_on_failed");
  EXPECT_FALSE(result.session.has_value());
  EXPECT_EQ(fake.munmap_calls, 2);
  EXPECT_EQ(fake.close_calls, 1);
  EXPECT_EQ(std::count(fake.ioctl_requests.begin(), fake.ioctl_requests.end(),
                       VIDIOC_STREAMOFF),
            0);
}

TEST(V4l2CaptureLifecycleTest,
     ZeroDriverBuffersStopsBeforeQueryMapOrStreamOn) {
  FakeV4l2Syscalls fake;
  fake.set_format_response.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
  fake.set_format_response.fmt.pix.width = target_format.width;
  fake.set_format_response.fmt.pix.height = target_format.height;
  fake.set_format_response.fmt.pix.pixelformat = target_format.pixel_format;
  fake.requestbuffers_response.count = 0U;

  const auto result = camcore::detail::initialize_v4l2_capture(
      "/dev/video7", target_format, 4U, fake.table());

  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->code, "capture_buffer_count_invalid");
  EXPECT_FALSE(result.session.has_value());
  const std::vector<unsigned long> expected_requests{VIDIOC_S_FMT,
                                                      VIDIOC_REQBUFS};
  EXPECT_EQ(fake.ioctl_requests, expected_requests);
  EXPECT_EQ(fake.mmap_calls, 0);
  EXPECT_EQ(fake.close_calls, 1);
}

TEST(V4l2CaptureLifecycleTest,
     QueryBufferFailureReleasesDeviceWithoutMappingOrStreamOff) {
  std::array<std::uint8_t, 8> first{};
  std::array<std::uint8_t, 8> second{};
  FakeV4l2Syscalls fake;
  prepare_two_buffer_capture(fake, first.data(), second.data());
  fake.ioctl_outcomes = {
      {0, 0}, {0, 0}, {0, 0}, {-1, EIO},
  };

  const auto result = camcore::detail::initialize_v4l2_capture(
      "/dev/video7", target_format, 4U, fake.table());

  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->code, "buffer_query_failed");
  EXPECT_EQ(fake.mmap_calls, 0);
  EXPECT_EQ(fake.munmap_calls, 0);
  EXPECT_EQ(fake.close_calls, 1);
  EXPECT_EQ(std::count(fake.ioctl_requests.begin(), fake.ioctl_requests.end(),
                       VIDIOC_STREAMOFF),
            0);
}

TEST(V4l2CaptureLifecycleTest,
     LaterMappingFailureReleasesEarlierMappingsWithoutStreamOff) {
  std::array<std::uint8_t, 8> first{};
  std::array<std::uint8_t, 8> second{};
  FakeV4l2Syscalls fake;
  prepare_two_buffer_capture(fake, first.data(), second.data());
  fake.mmap_outcomes = {{0, 0}, {-1, ENOMEM}};

  const auto result = camcore::detail::initialize_v4l2_capture(
      "/dev/video7", target_format, 4U, fake.table());

  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->code, "buffer_map_failed");
  EXPECT_EQ(fake.mmap_calls, 2);
  EXPECT_EQ(fake.munmap_calls, 1);
  EXPECT_EQ(fake.close_calls, 1);
  EXPECT_EQ(std::count(fake.ioctl_requests.begin(), fake.ioctl_requests.end(),
                       VIDIOC_STREAMOFF),
            0);
}

TEST(V4l2CaptureLifecycleTest,
     LaterQueueFailureReleasesMappingsWithoutStreamOff) {
  std::array<std::uint8_t, 8> first{};
  std::array<std::uint8_t, 8> second{};
  FakeV4l2Syscalls fake;
  prepare_two_buffer_capture(fake, first.data(), second.data());
  fake.ioctl_outcomes = {
      {0, 0}, {0, 0}, {0, 0}, {0, 0},
      {0, 0}, { -1, EIO },
  };

  const auto result = camcore::detail::initialize_v4l2_capture(
      "/dev/video7", target_format, 4U, fake.table());

  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->code, "buffer_queue_failed");
  EXPECT_EQ(fake.munmap_calls, 2);
  EXPECT_EQ(fake.close_calls, 1);
  EXPECT_EQ(std::count(fake.ioctl_requests.begin(), fake.ioctl_requests.end(),
                       VIDIOC_STREAMOFF),
            0);
}

TEST(V4l2CaptureLifecycleTest,
     StreamOffFailureStillReleasesMappingsAndDevice) {
  std::array<std::uint8_t, 8> first{};
  std::array<std::uint8_t, 8> second{};
  FakeV4l2Syscalls fake;
  prepare_two_buffer_capture(fake, first.data(), second.data());
  fake.ioctl_outcomes = {
      {0, 0}, {0, 0}, {0, 0}, {0, 0},
      {0, 0}, {0, 0}, {0, 0}, {-1, EIO},
  };

  {
    auto result = camcore::detail::initialize_v4l2_capture(
        "/dev/video7", target_format, 4U, fake.table());
    ASSERT_FALSE(result.error.has_value());
    ASSERT_TRUE(result.session.has_value());

    const auto shutdown_error = result.session->shutdown();
    ASSERT_TRUE(shutdown_error.has_value());
    EXPECT_EQ(shutdown_error->code, "stream_off_failed");
    EXPECT_FALSE(result.session->streaming());
    EXPECT_EQ(fake.munmap_calls, 2);
    EXPECT_EQ(fake.close_calls, 1);
  }

  EXPECT_EQ(std::count(fake.ioctl_requests.begin(), fake.ioctl_requests.end(),
                       VIDIOC_STREAMOFF),
            1);
}

TEST(V4l2CaptureLifecycleTest,
     UnmapFailureIsReportedWhileShutdownStillClosesDevice) {
  std::array<std::uint8_t, 8> first{};
  std::array<std::uint8_t, 8> second{};
  FakeV4l2Syscalls fake;
  prepare_two_buffer_capture(fake, first.data(), second.data());

  auto result = camcore::detail::initialize_v4l2_capture(
      "/dev/video7", target_format, 4U, fake.table());
  ASSERT_FALSE(result.error.has_value());
  ASSERT_TRUE(result.session.has_value());
  fake.munmap_result = -1;
  fake.munmap_errno = ENOMEM;

  const auto shutdown_error = result.session->shutdown();

  ASSERT_TRUE(shutdown_error.has_value());
  EXPECT_EQ(shutdown_error->code, "capture_buffer_unmap_failed");
  EXPECT_EQ(shutdown_error->error_number, ENOMEM);
  EXPECT_EQ(fake.munmap_calls, 2);
  EXPECT_EQ(fake.close_calls, 1);
}

TEST(V4l2CaptureLifecycleTest,
     CloseFailureIsReportedAfterStreamAndMappingsAreReleased) {
  std::array<std::uint8_t, 8> first{};
  std::array<std::uint8_t, 8> second{};
  FakeV4l2Syscalls fake;
  prepare_two_buffer_capture(fake, first.data(), second.data());

  auto result = camcore::detail::initialize_v4l2_capture(
      "/dev/video7", target_format, 4U, fake.table());
  ASSERT_FALSE(result.error.has_value());
  ASSERT_TRUE(result.session.has_value());
  fake.close_result = -1;
  fake.close_errno = EBADF;

  const auto shutdown_error = result.session->shutdown();

  ASSERT_TRUE(shutdown_error.has_value());
  EXPECT_EQ(shutdown_error->code, "capture_device_close_failed");
  EXPECT_EQ(shutdown_error->error_number, EBADF);
  EXPECT_EQ(fake.munmap_calls, 2);
  EXPECT_EQ(fake.close_calls, 1);
}

TEST(V4l2CaptureLifecycleTest, CapturesOwnedFrameThenRequeuesDriverBuffer) {
  std::array<std::uint8_t, 8> first{};
  std::array<std::uint8_t, 8> second{0xffU, 0xd8U, 0x11U, 0x22U,
                                     0xffU, 0xd9U, 0x00U, 0x00U};
  FakeV4l2Syscalls fake;
  prepare_two_buffer_capture(fake, first.data(), second.data());

  auto initialized = camcore::detail::initialize_v4l2_capture(
      "/dev/video7", target_format, 4U, fake.table());
  ASSERT_FALSE(initialized.error.has_value());
  ASSERT_TRUE(initialized.session.has_value());

  fake.poll_result = 1;
  fake.poll_revents = POLLIN;
  fake.dqbuffer_response.index = 1U;
  fake.dqbuffer_response.bytesused = 6U;
  fake.dqbuffer_response.sequence = 42U;
  fake.dqbuffer_response.timestamp.tv_sec = 3;
  fake.dqbuffer_response.timestamp.tv_usec = 250000;

  const auto frame_result = camcore::detail::capture_one_v4l2_frame(
      *initialized.session, 1000, std::nullopt);

  ASSERT_EQ(frame_result.status,
            camcore::detail::V4l2FrameCaptureStatus::Captured);
  ASSERT_FALSE(frame_result.error.has_value());
  ASSERT_TRUE(frame_result.frame.has_value());
  EXPECT_EQ(frame_result.frame->buffer_index, 1U);
  EXPECT_EQ(frame_result.frame->sequence, 42U);
  EXPECT_EQ(frame_result.frame->timestamp_microseconds, 3250000);
  const std::vector<std::uint8_t> expected{0xffU, 0xd8U, 0x11U,
                                           0x22U, 0xffU, 0xd9U};
  EXPECT_EQ(frame_result.frame->bytes, expected);
  EXPECT_EQ(fake.ioctl_requests[fake.ioctl_requests.size() - 2U],
            VIDIOC_DQBUF);
  EXPECT_EQ(fake.ioctl_requests.back(), VIDIOC_QBUF);
  EXPECT_EQ(fake.qbuffer_requests.back().index, 1U);

  second[0] = 0U;
  EXPECT_EQ(frame_result.frame->bytes.front(), 0xffU);
}

TEST(V4l2CaptureLifecycleTest, StopSignalWakesWaitAndReturnsStopped) {
  const auto &syscalls = camcore::detail::system_v4l2_syscalls();
  auto created = camcore::detail::create_v4l2_capture_stop_signal(syscalls);
  ASSERT_FALSE(created.error.has_value());
  ASSERT_TRUE(created.signal.has_value());

  auto wait_future = std::async(std::launch::async, [&] {
    return camcore::detail::wait_v4l2_capture_or_stop(
        -1, created.signal->fd(), 2000, syscalls);
  });

  const auto stop_error = created.signal->request_stop();
  ASSERT_FALSE(stop_error.has_value());
  ASSERT_EQ(wait_future.wait_for(std::chrono::seconds{1}),
            std::future_status::ready);
  const auto wait_result = wait_future.get();
  EXPECT_EQ(wait_result.status, camcore::detail::V4l2WaitStatus::Stopped);
  EXPECT_FALSE(wait_result.error.has_value());
}

TEST(V4l2CaptureLifecycleTest,
     InterruptedWaitRetriesAndObservesPendingStopSignal) {
  FakeV4l2Syscalls fake;
  fake.poll_outcomes = {
      {-1, EINTR, {}},
      {1, 0, {0, POLLIN}},
  };

  const auto result = camcore::detail::wait_v4l2_capture_or_stop(
      7, 9, 3000, fake.table());

  EXPECT_EQ(result.status, camcore::detail::V4l2WaitStatus::Stopped);
  EXPECT_FALSE(result.error.has_value());
  EXPECT_EQ(fake.poll_calls, 2);
  EXPECT_EQ(fake.ioctl_calls, 0);
  EXPECT_EQ(fake.close_calls, 0);
  EXPECT_EQ(fake.munmap_calls, 0);
}

TEST(V4l2CaptureLifecycleTest,
     InvalidDequeuedIndexStopsSessionInsteadOfLeavingLeaseActive) {
  std::array<std::uint8_t, 8> first{};
  std::array<std::uint8_t, 8> second{};
  FakeV4l2Syscalls fake;
  prepare_two_buffer_capture(fake, first.data(), second.data());

  auto initialized = camcore::detail::initialize_v4l2_capture(
      "/dev/video7", target_format, 4U, fake.table());
  ASSERT_FALSE(initialized.error.has_value());
  ASSERT_TRUE(initialized.session.has_value());

  fake.poll_result = 1;
  fake.poll_revents = POLLIN;
  fake.dqbuffer_response.index = 2U;
  fake.dqbuffer_response.bytesused = 1U;

  const auto result = camcore::detail::capture_one_v4l2_frame(
      *initialized.session, 1000, std::nullopt);

  ASSERT_EQ(result.status, camcore::detail::V4l2FrameCaptureStatus::Error);
  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->code, "capture_buffer_index_invalid");
  EXPECT_FALSE(initialized.session->streaming());
  EXPECT_EQ(fake.munmap_calls, 2);
  EXPECT_EQ(fake.close_calls, 1);
  EXPECT_EQ(std::count(fake.ioctl_requests.begin(), fake.ioctl_requests.end(),
                       VIDIOC_STREAMOFF),
            1);
}

TEST(V4l2CaptureLifecycleTest,
     EmptyFrameIsRequeuedAndLeavesSessionAvailableForRetry) {
  std::array<std::uint8_t, 8> first{};
  std::array<std::uint8_t, 8> second{};
  FakeV4l2Syscalls fake;
  prepare_two_buffer_capture(fake, first.data(), second.data());

  auto initialized = camcore::detail::initialize_v4l2_capture(
      "/dev/video7", target_format, 4U, fake.table());
  ASSERT_FALSE(initialized.error.has_value());
  ASSERT_TRUE(initialized.session.has_value());

  fake.poll_result = 1;
  fake.poll_revents = POLLIN;
  fake.dqbuffer_response.index = 1U;
  fake.dqbuffer_response.bytesused = 0U;

  const auto result = camcore::detail::capture_one_v4l2_frame(
      *initialized.session, 1000, std::nullopt);

  ASSERT_EQ(result.status, camcore::detail::V4l2FrameCaptureStatus::Error);
  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->code, "capture_frame_empty");
  EXPECT_TRUE(initialized.session->streaming());
  ASSERT_FALSE(fake.qbuffer_requests.empty());
  EXPECT_EQ(fake.qbuffer_requests.back().index, 1U);
  EXPECT_EQ(std::count(fake.ioctl_requests.begin(), fake.ioctl_requests.end(),
                       VIDIOC_STREAMOFF),
            0);
}

TEST(V4l2CaptureLifecycleTest,
     DriverErrorFrameIsRequeuedWithoutReturningPossiblyCorruptData) {
  std::array<std::uint8_t, 8> first{};
  std::array<std::uint8_t, 8> second{0xffU, 0xd8U, 0xffU, 0xd9U,
                                     0x00U, 0x00U, 0x00U, 0x00U};
  FakeV4l2Syscalls fake;
  prepare_two_buffer_capture(fake, first.data(), second.data());

  auto initialized = camcore::detail::initialize_v4l2_capture(
      "/dev/video7", target_format, 4U, fake.table());
  ASSERT_FALSE(initialized.error.has_value());
  ASSERT_TRUE(initialized.session.has_value());

  fake.poll_result = 1;
  fake.poll_revents = POLLIN;
  fake.dqbuffer_response.index = 1U;
  fake.dqbuffer_response.bytesused = 4U;
  fake.dqbuffer_response.flags = V4L2_BUF_FLAG_ERROR;

  const auto result = camcore::detail::capture_one_v4l2_frame(
      *initialized.session, 1000, std::nullopt);

  ASSERT_EQ(result.status, camcore::detail::V4l2FrameCaptureStatus::Error);
  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->code, "capture_frame_corrupt");
  EXPECT_FALSE(result.frame.has_value());
  EXPECT_TRUE(initialized.session->streaming());
  ASSERT_FALSE(fake.qbuffer_requests.empty());
  EXPECT_EQ(fake.qbuffer_requests.back().index, 1U);
  EXPECT_EQ(std::count(fake.ioctl_requests.begin(), fake.ioctl_requests.end(),
                       VIDIOC_STREAMOFF),
            0);
}

TEST(V4l2CaptureLifecycleTest,
     RequeueFailureStopsSessionBecauseBufferOwnershipIsUncertain) {
  std::array<std::uint8_t, 8> first{};
  std::array<std::uint8_t, 8> second{0xffU, 0xd8U, 0xffU, 0xd9U,
                                     0x00U, 0x00U, 0x00U, 0x00U};
  FakeV4l2Syscalls fake;
  prepare_two_buffer_capture(fake, first.data(), second.data());
  fake.ioctl_outcomes = {
      {0, 0}, {0, 0}, {0, 0}, {0, 0},  {0, 0},
      {0, 0}, {0, 0}, {0, 0}, {-1, EIO}, {0, 0},
  };

  auto initialized = camcore::detail::initialize_v4l2_capture(
      "/dev/video7", target_format, 4U, fake.table());
  ASSERT_FALSE(initialized.error.has_value());
  ASSERT_TRUE(initialized.session.has_value());

  fake.poll_result = 1;
  fake.poll_revents = POLLIN;
  fake.dqbuffer_response.index = 1U;
  fake.dqbuffer_response.bytesused = 4U;

  const auto result = camcore::detail::capture_one_v4l2_frame(
      *initialized.session, 1000, std::nullopt);

  ASSERT_EQ(result.status, camcore::detail::V4l2FrameCaptureStatus::Error);
  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->code, "buffer_queue_failed");
  EXPECT_FALSE(result.cleanup_error.has_value());
  EXPECT_FALSE(initialized.session->streaming());
  EXPECT_EQ(fake.munmap_calls, 2);
  EXPECT_EQ(fake.close_calls, 1);
  EXPECT_EQ(std::count(fake.ioctl_requests.begin(), fake.ioctl_requests.end(),
                       VIDIOC_STREAMOFF),
            1);
}

TEST(V4l2CaptureLifecycleTest,
     OutputFailureReportsErrorAfterFrameAndSessionCleanup) {
  std::array<std::uint8_t, 8> first{};
  std::array<std::uint8_t, 8> second{0xffU, 0xd8U, 0xffU, 0xd9U,
                                     0x00U, 0x00U, 0x00U, 0x00U};
  FakeV4l2Syscalls fake;
  prepare_two_buffer_capture(fake, first.data(), second.data());
  fake.poll_result = 1;
  fake.poll_revents = POLLIN;
  fake.dqbuffer_response.index = 1U;
  fake.dqbuffer_response.bytesused = 4U;

  const auto result = camcore::detail::capture_one_v4l2_frame_report(
      "/dev/video7", "/proc/camcore-no-such-dir/frame.mjpg", fake.table());

  EXPECT_EQ(result.exit_code, 8);
  EXPECT_EQ(result.report.at("status"), "error");
  EXPECT_EQ(result.report.at("error").at("code"),
            "capture_output_open_failed");
  ASSERT_TRUE(result.report.at("frame").is_object());
  EXPECT_EQ(result.report.at("frame").at("bytes"), 4U);
  EXPECT_EQ(fake.munmap_calls, 2);
  EXPECT_EQ(fake.close_calls, 1);
  EXPECT_EQ(std::count(fake.ioctl_requests.begin(), fake.ioctl_requests.end(),
                       VIDIOC_STREAMOFF),
            1);
}

} // namespace
