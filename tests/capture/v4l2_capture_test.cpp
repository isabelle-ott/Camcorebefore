#include "capture/v4l2_capture.hpp"
#include "v4l2_probe_test_support.hpp"

#include <gtest/gtest.h>
#include <linux/videodev2.h>

namespace {

TEST(V4l2CaptureTest, SetFormatReturnsDriverAcceptedValues) {
  FakeV4l2Syscalls fake;
  fake.set_format_response.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
  fake.set_format_response.fmt.pix.width = 640U;
  fake.set_format_response.fmt.pix.height = 480U;
  fake.set_format_response.fmt.pix.pixelformat = V4L2_PIX_FMT_YUYV;

  const camcore::detail::V4l2CaptureFormat requested{
      1280U, 720U, V4L2_PIX_FMT_MJPEG};
  const auto result =
      camcore::detail::set_v4l2_capture_format(7, requested, fake.table());

  ASSERT_FALSE(result.error.has_value());
  ASSERT_TRUE(result.format.has_value());
  EXPECT_EQ(result.format->width, 640U);
  EXPECT_EQ(result.format->height, 480U);
  EXPECT_EQ(result.format->pixel_format, V4L2_PIX_FMT_YUYV);
  EXPECT_EQ(fake.set_format_requested.fmt.pix.field, V4L2_FIELD_ANY);

  EXPECT_EQ(fake.set_format_requested.type, V4L2_BUF_TYPE_VIDEO_CAPTURE);
  EXPECT_EQ(fake.set_format_requested.fmt.pix.width, 1280U);
  EXPECT_EQ(fake.set_format_requested.fmt.pix.height, 720U);
  EXPECT_EQ(fake.set_format_requested.fmt.pix.pixelformat,
            V4L2_PIX_FMT_MJPEG);
  ASSERT_EQ(fake.ioctl_calls, 1);
  EXPECT_EQ(fake.ioctl_requests.front(), VIDIOC_S_FMT);
  EXPECT_EQ(fake.ioctl_fds.front(), 7);
  EXPECT_EQ(fake.close_calls, 0);
}

TEST(V4l2CaptureTest,
     SetFormatPreservesFailureWithoutClosingBorrowedFd) {
  FakeV4l2Syscalls fake;
  fake.ioctl_outcomes = {{-1, EIO}};

  const camcore::detail::V4l2CaptureFormat requested{
      1280U, 720U, V4L2_PIX_FMT_MJPEG};
  const auto result =
      camcore::detail::set_v4l2_capture_format(7, requested, fake.table());

  ASSERT_TRUE(result.error.has_value());
  // 由用户补充：错误对象必须保留驱动 ioctl 失败的原始 EIO。
  ASSERT_EQ(fake.ioctl_requests.size(), 1U);
  EXPECT_EQ(fake.ioctl_requests.front(),VIDIOC_S_FMT);
  ASSERT_TRUE(result.error->error_number.has_value());
  EXPECT_EQ(result.error->error_number, EIO);
  EXPECT_FALSE(result.format.has_value());
  EXPECT_EQ(fake.ioctl_calls, 1);
  EXPECT_EQ(fake.ioctl_requests.front(), VIDIOC_S_FMT);
  EXPECT_EQ(fake.ioctl_fds.front(), 7);
  EXPECT_EQ(fake.close_calls, 0);
}

TEST(V4l2CaptureTest,
     ConfigureRejectsDriverChangedFormatAndClosesDevice) {
  FakeV4l2Syscalls fake;
  fake.set_format_response.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
  fake.set_format_response.fmt.pix.width = 640U;
  fake.set_format_response.fmt.pix.height = 480U;
  fake.set_format_response.fmt.pix.pixelformat = V4L2_PIX_FMT_YUYV;

  const camcore::detail::V4l2CaptureFormat requested{
      1280U, 720U, V4L2_PIX_FMT_MJPEG};
  const auto result = camcore::detail::configure_v4l2_capture_device(
      "/dev/video7", requested, fake.table());

  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->code, "capture_format_mismatch");
  EXPECT_FALSE(result.device.has_value());
  // 配置阶段只执行 S_FMT；完整初始化的 REQBUFS 顺序由编排测试验证。
  
  ASSERT_EQ(fake.ioctl_requests.size(), 1U);
  EXPECT_EQ(fake.ioctl_requests.front(), VIDIOC_S_FMT);
  EXPECT_EQ(fake.mmap_calls, 0);
  EXPECT_EQ(fake.munmap_calls, 0);
  EXPECT_EQ(fake.close_calls, 1);
}

TEST(V4l2CaptureTest, RequestMmapBuffersReturnsDriverCount) {
  FakeV4l2Syscalls fake;
  fake.requestbuffers_response.type =
      V4L2_BUF_TYPE_VIDEO_CAPTURE; // 表示这些缓冲区用于接收摄像头采集的视频帧
  fake.requestbuffers_response.memory =
      V4L2_MEMORY_MMAP; // 表示这些缓冲区使用内存映射方式分配
  fake.requestbuffers_response.count = 2;

  const auto result =
      camcore::detail::request_v4l2_mmap_buffers(7, 4, fake.table());

  ASSERT_FALSE(result.error.has_value());
  ASSERT_TRUE(result.buffer_count.has_value());
  EXPECT_EQ(*result.buffer_count, 2U);
  EXPECT_EQ(fake.requestbuffers_requested_type, V4L2_BUF_TYPE_VIDEO_CAPTURE);
  EXPECT_EQ(fake.requestbuffers_requested_memory, V4L2_MEMORY_MMAP);
  EXPECT_EQ(fake.requestbuffers_requested_count, 4U);
  ASSERT_EQ(fake.ioctl_calls, 1);
  EXPECT_EQ(fake.ioctl_fds.front(), 7);
  EXPECT_EQ(fake.ioctl_requests.front(), VIDIOC_REQBUFS);
}

TEST(V4l2CaptureTest,
     RequestMmapBuffersPreservesFailureWithoutClosingBorrowedFd) {
  FakeV4l2Syscalls fake;
  fake.ioctl_outcomes = {{-1, EIO}};

  {
    // open（打开设备）成功后，opened.fd 内的 UniqueFd 唯一拥有句柄。
    const auto opened =
        camcore::detail::open_v4l2_device("/dev/video7", fake.table());
    ASSERT_FALSE(opened.error.has_value());
    ASSERT_TRUE(opened.fd.has_value());

    const auto result = camcore::detail::request_v4l2_mmap_buffers(
        opened.fd->get(), 4, fake.table());

    ASSERT_TRUE(result.error.has_value());
    EXPECT_FALSE(result.buffer_count.has_value());
    EXPECT_EQ(result.error->code, "buffer_request_failed");
    EXPECT_EQ(result.error->stage, "request_buffers");
    EXPECT_EQ(result.error->operation, "ioctl");
    EXPECT_EQ(result.error->resource, "fd=7");
    EXPECT_EQ(result.error->ioctl, "VIDIOC_REQBUFS");
    EXPECT_EQ(result.error->error_number, EIO);
    EXPECT_EQ(fake.ioctl_calls, 1);
    // 申请函数仅借用 fd（文件描述符），失败返回也不能关闭它。
    EXPECT_EQ(fake.close_calls, 0);
  }
  // 退出作用域后，UniqueFd 析构并执行 close（关闭句柄），恰好一次。
  EXPECT_EQ(fake.open_calls, 1);
  EXPECT_EQ(fake.close_calls, 1);
}

TEST(V4l2CaptureTest, QueryBufferReturnsLengthAndOffset) {
  FakeV4l2Syscalls fake;
  fake.querybuffer_response.length = 4096U;
  fake.querybuffer_response.m.offset = 8192U;

  const auto result = camcore::detail::query_v4l2_buffer(7, 1U, fake.table());
  ASSERT_FALSE(result.error.has_value());
  ASSERT_TRUE(result.buffer.has_value());

  EXPECT_EQ(result.buffer->length, 4096U);
  EXPECT_EQ(result.buffer->offset, 8192U);
  EXPECT_EQ(fake.querybuffer_requested.index, 1U);
  EXPECT_EQ(fake.querybuffer_requested.type, V4L2_BUF_TYPE_VIDEO_CAPTURE);
  EXPECT_EQ(fake.querybuffer_requested.memory, V4L2_MEMORY_MMAP);
  ASSERT_EQ(fake.ioctl_calls, 1);
  EXPECT_EQ(fake.ioctl_requests.front(), VIDIOC_QUERYBUF);
  EXPECT_EQ(fake.ioctl_fds.front(), 7);
  EXPECT_EQ(fake.close_calls, 0);
}

TEST(V4l2CaptureTest, QueryBufferPreservesFailureWithoutClosingBorrowedFd) {
  FakeV4l2Syscalls fake;
  fake.ioctl_outcomes = {{-1, EIO}};

  {
    const auto opened =
        camcore::detail::open_v4l2_device("/dev/video7", fake.table());
    ASSERT_FALSE(opened.error.has_value());
    ASSERT_TRUE(opened.fd.has_value());

    const auto result =
        camcore::detail::query_v4l2_buffer(opened.fd->get(), 3U, fake.table());

    ASSERT_TRUE(result.error.has_value());
    EXPECT_FALSE(result.buffer.has_value());
    EXPECT_EQ(result.error->code, "buffer_query_failed");
    EXPECT_EQ(result.error->stage, "query_buffer");
    EXPECT_EQ(result.error->operation, "ioctl");
    EXPECT_EQ(result.error->resource, "fd=7");
    ASSERT_TRUE(result.error->ioctl.has_value());
    EXPECT_EQ(*result.error->ioctl, "VIDIOC_QUERYBUF");
    ASSERT_TRUE(result.error->error_number.has_value());
    EXPECT_EQ(*result.error->error_number, EIO);
    ASSERT_TRUE(result.error->context.size_index.has_value());
    EXPECT_EQ(*result.error->context.size_index, 3U);
    EXPECT_EQ(fake.ioctl_calls, 1);
    EXPECT_EQ(fake.ioctl_requests.front(), VIDIOC_QUERYBUF);
    EXPECT_EQ(fake.ioctl_fds.front(), 7);
    EXPECT_EQ(fake.close_calls, 0);
  }

  EXPECT_EQ(fake.open_calls, 1);
  EXPECT_EQ(fake.close_calls, 1);
}

TEST(V4l2CaptureTest, MapsQueriedBufferAndOwnsRegion) {
  FakeV4l2Syscalls fake;
  const camcore::detail::V4l2BufferInfo buffer{4096U, 8192U};

  {
    const auto result =
        camcore::detail::map_v4l2_buffer(7, 1U, buffer, fake.table());

    ASSERT_FALSE(result.error.has_value());
    ASSERT_TRUE(result.region.has_value());
    EXPECT_TRUE(result.region->valid());
    EXPECT_EQ(result.region->data(), fake.mmap_response);
    EXPECT_EQ(result.region->size(), 4096U);
    EXPECT_EQ(fake.mmap_calls, 1);
    EXPECT_EQ(fake.mmap_requested_address, nullptr);
    EXPECT_EQ(fake.mmap_requested_length, 4096U);
    EXPECT_EQ(fake.mmap_requested_protection, PROT_READ | PROT_WRITE);
    EXPECT_EQ(fake.mmap_requested_flags, MAP_SHARED);
    EXPECT_EQ(fake.mmap_requested_fd, 7);
    EXPECT_EQ(fake.mmap_requested_offset, 8192);
    EXPECT_EQ(fake.munmap_calls, 0);
  }

  EXPECT_EQ(fake.munmap_calls, 1);
}

TEST(V4l2CaptureTest, MapBufferPreservesFailureWithoutUnmapping) {
  FakeV4l2Syscalls fake;
  fake.mmap_outcomes = {{-1, ENOMEM}};
  const camcore::detail::V4l2BufferInfo buffer{4096U, 8192U};

  {
    const auto opened =
        camcore::detail::open_v4l2_device("/dev/video7", fake.table());
    ASSERT_FALSE(opened.error.has_value());
    ASSERT_TRUE(opened.fd.has_value());

    const auto result = camcore::detail::map_v4l2_buffer(opened.fd->get(), 2U,
                                                         buffer, fake.table());

    ASSERT_TRUE(result.error.has_value());
    EXPECT_FALSE(result.region.has_value());
    EXPECT_EQ(result.error->code, "buffer_map_failed");
    EXPECT_EQ(result.error->stage, "map_buffer");
    EXPECT_EQ(result.error->operation, "mmap");
    EXPECT_EQ(result.error->resource, "fd=7");
    ASSERT_TRUE(result.error->error_number.has_value());
    EXPECT_EQ(*result.error->error_number, ENOMEM);
    ASSERT_TRUE(result.error->context.size_index.has_value());
    EXPECT_EQ(*result.error->context.size_index, 2U);
    EXPECT_EQ(fake.mmap_calls, 1);
    EXPECT_EQ(fake.munmap_calls, 0);
  }

  EXPECT_EQ(fake.close_calls, 1);
}

TEST(V4l2CaptureTest, MapBuffersReleasesEarlierRegionsWhenLaterMapFails) {
  FakeV4l2Syscalls fake;
  fake.mmap_outcomes = {{0, 0}, {-1, ENOMEM}};
  const std::vector<camcore::detail::V4l2BufferInfo> buffers{{4096U, 0U},
                                                             {4096U, 4096U}};

  {
    const auto opened =
        camcore::detail::open_v4l2_device("/dev/video7", fake.table());
    ASSERT_FALSE(opened.error.has_value());
    ASSERT_TRUE(opened.fd.has_value());

    const auto result = camcore::detail::map_v4l2_buffers(
        opened.fd->get(), buffers, fake.table());

    ASSERT_TRUE(result.error.has_value());
    EXPECT_FALSE(result.regions.has_value());
    EXPECT_EQ(result.error->error_number, ENOMEM);
    EXPECT_EQ(result.error->context.size_index, 1U);
    EXPECT_EQ(fake.mmap_calls, 2);
    EXPECT_EQ(fake.munmap_calls, 1);
    EXPECT_EQ(fake.close_calls, 0);
  }

  EXPECT_EQ(fake.close_calls, 1);
}

TEST(V4l2CaptureTest, QueuesMmapBuffer) {
  FakeV4l2Syscalls fake;
  const auto result = camcore::detail::queue_v4l2_buffer(7, 2U, fake.table());
  EXPECT_FALSE(result.error.has_value());
  EXPECT_EQ(fake.ioctl_calls, 1);
  EXPECT_EQ(fake.ioctl_requests.front(), VIDIOC_QBUF);
  EXPECT_EQ(fake.qbuffer_requested.index, 2U);
  EXPECT_EQ(fake.qbuffer_requested.type, V4L2_BUF_TYPE_VIDEO_CAPTURE);
  EXPECT_EQ(fake.qbuffer_requested.memory, V4L2_MEMORY_MMAP);
  EXPECT_EQ(fake.close_calls, 0);
}

TEST(V4l2CaptureTest, QueueBufferPreservesFailureWithoutClosingFd) {
  FakeV4l2Syscalls fake;
  fake.ioctl_outcomes = {{-1, EIO}};
  const auto result = camcore::detail::queue_v4l2_buffer(7, 2U, fake.table());
  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->code, "buffer_queue_failed");
  EXPECT_EQ(result.error->error_number, EIO);
  EXPECT_EQ(result.error->context.size_index, 2U);
  EXPECT_EQ(fake.ioctl_calls, 1);
  EXPECT_EQ(fake.close_calls, 0);
}

TEST(V4l2CaptureTest, QueueBufferRetriesInterruptedIoctl) {
  FakeV4l2Syscalls fake;
  fake.ioctl_outcomes = {{-1, EINTR}, {0, 0}};

  const auto result = camcore::detail::queue_v4l2_buffer(7, 2U, fake.table());

  EXPECT_FALSE(result.error.has_value());
  EXPECT_EQ(fake.ioctl_calls, 2);
  ASSERT_EQ(fake.qbuffer_requests.size(), 1U);
  EXPECT_EQ(fake.qbuffer_requests.front().index, 2U);
  EXPECT_EQ(fake.close_calls, 0);
}

TEST(V4l2CaptureTest, StartsCaptureStream) {
  FakeV4l2Syscalls fake;
  const auto result = camcore::detail::stream_on_v4l2_capture(7, fake.table());
  EXPECT_FALSE(result.error.has_value());
  EXPECT_EQ(fake.ioctl_calls, 1);
  EXPECT_EQ(fake.ioctl_requests.front(), VIDIOC_STREAMON);
  EXPECT_EQ(fake.stream_on_requested_type, V4L2_BUF_TYPE_VIDEO_CAPTURE);
  EXPECT_EQ(fake.close_calls, 0);
}

TEST(V4l2CaptureTest, StreamOnPreservesFailureWithoutClosingBorrowedFd) {
  FakeV4l2Syscalls fake;
  fake.ioctl_outcomes = {{-1, EIO}};
  const auto result = camcore::detail::stream_on_v4l2_capture(7, fake.table());
  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->code, "stream_on_failed");
  EXPECT_EQ(result.error->stage, "stream_on");
  EXPECT_EQ(result.error->operation, "ioctl");
  EXPECT_EQ(result.error->ioctl, "VIDIOC_STREAMON");
  EXPECT_EQ(result.error->error_number, EIO);
  EXPECT_EQ(fake.ioctl_calls, 1);
  EXPECT_EQ(fake.close_calls, 0);
}

TEST(V4l2CaptureTest, DequeuesFilledBuffer) {
  FakeV4l2Syscalls fake;
  fake.dqbuffer_response.index = 2U;
  fake.dqbuffer_response.bytesused = 1500U;
  const auto result =
      camcore::detail::dqbuf_v4l2_buffer(7, fake.table());
  ASSERT_FALSE(result.error.has_value());
  ASSERT_TRUE(result.buffer.has_value());
  EXPECT_EQ(result.buffer->index, 2U);
  EXPECT_EQ(result.buffer->bytesused, 1500U);
  EXPECT_EQ(fake.ioctl_calls, 1);
  EXPECT_EQ(fake.ioctl_requests.front(), VIDIOC_DQBUF);
  EXPECT_EQ(fake.ioctl_fds.front(), 7);
  EXPECT_EQ(fake.dqbuffer_requested.type, V4L2_BUF_TYPE_VIDEO_CAPTURE);
  EXPECT_EQ(fake.dqbuffer_requested.memory, V4L2_MEMORY_MMAP);
  EXPECT_EQ(fake.close_calls, 0);
  EXPECT_EQ(fake.munmap_calls, 0);
}

TEST(V4l2CaptureTest, DequeuePreservesFailureWithoutReleasingBorrowedResources) {
  FakeV4l2Syscalls fake;
  fake.ioctl_outcomes = {{-1, EIO}};
  const auto result = camcore::detail::dqbuf_v4l2_buffer(7, fake.table());
  ASSERT_TRUE(result.error.has_value());
  EXPECT_FALSE(result.buffer.has_value());
  EXPECT_EQ(result.error->code, "buffer_dequeue_failed");
  EXPECT_EQ(result.error->stage, "dequeue_buffer");
  EXPECT_EQ(result.error->operation, "ioctl");
  EXPECT_EQ(result.error->ioctl, "VIDIOC_DQBUF");
  EXPECT_EQ(result.error->error_number, EIO);
  EXPECT_FALSE(result.error->context.size_index.has_value());
  EXPECT_EQ(fake.ioctl_calls, 1);
  EXPECT_EQ(fake.ioctl_requests.front(), VIDIOC_DQBUF);
  EXPECT_EQ(fake.ioctl_fds.front(), 7);
  EXPECT_EQ(fake.close_calls, 0);
  EXPECT_EQ(fake.munmap_calls, 0);
}

TEST(V4l2CaptureTest, RejectsDequeuedBytesBeyondMappedRegion) {
  EXPECT_TRUE(camcore::detail::is_v4l2_buffer_bytes_used_valid(4096U, 4096U));
  EXPECT_FALSE(camcore::detail::is_v4l2_buffer_bytes_used_valid(4097U, 4096U));
}

TEST(V4l2CaptureTest, RejectsDequeuedIndexAtMappedRegionCount) {
  EXPECT_TRUE(camcore::detail::is_v4l2_buffer_index_valid(2U, 3U));
  EXPECT_FALSE(camcore::detail::is_v4l2_buffer_index_valid(3U, 3U));
}

TEST(V4l2CaptureTest, WaitTimeoutDoesNotDequeueOrReleaseResources) {
  FakeV4l2Syscalls fake;
  const auto result =
      camcore::detail::wait_v4l2_capture(7, 100, fake.table());
  EXPECT_EQ(result.status, camcore::detail::V4l2WaitStatus::Timeout);
  EXPECT_FALSE(result.error.has_value());
  EXPECT_EQ(fake.poll_calls, 1);
  EXPECT_EQ(fake.poll_requested_timeout, 100);
  EXPECT_EQ(fake.poll_requested_count, 1U);
  EXPECT_EQ(fake.poll_requested_fd, 7);
  EXPECT_EQ(fake.poll_requested_events, POLLIN);
  EXPECT_EQ(fake.ioctl_calls, 0);
  EXPECT_EQ(fake.close_calls, 0);
  EXPECT_EQ(fake.munmap_calls, 0);
}

TEST(V4l2CaptureTest, WaitReadyDoesNotDequeueOrReleaseResources) {
  FakeV4l2Syscalls fake;
  fake.poll_result = 1;
  fake.poll_revents = POLLIN;

  const auto result =
      camcore::detail::wait_v4l2_capture(7, 100, fake.table());

  EXPECT_EQ(result.status, camcore::detail::V4l2WaitStatus::Ready);
  EXPECT_FALSE(result.error.has_value());
  EXPECT_EQ(fake.poll_calls, 1);
  EXPECT_EQ(fake.ioctl_calls, 0);
  EXPECT_EQ(fake.close_calls, 0);
  EXPECT_EQ(fake.munmap_calls, 0);
}

TEST(V4l2CaptureTest, WaitRetriesInterruptedPoll) {
  FakeV4l2Syscalls fake;
  fake.poll_outcomes = {{-1, EINTR, {}}, {1, 0, {POLLIN}}};

  const auto result =
      camcore::detail::wait_v4l2_capture(7, 100, fake.table());

  EXPECT_EQ(result.status, camcore::detail::V4l2WaitStatus::Ready);
  EXPECT_FALSE(result.error.has_value());
  EXPECT_EQ(fake.poll_calls, 2);
  EXPECT_EQ(fake.ioctl_calls, 0);
  EXPECT_EQ(fake.close_calls, 0);
  EXPECT_EQ(fake.munmap_calls, 0);
}

TEST(V4l2CaptureTest, WaitRejectsPollErrorEventWithoutReleasingResources) {
  FakeV4l2Syscalls fake;
  fake.poll_result = 1;
  fake.poll_revents = POLLIN | POLLERR;

  const auto result =
      camcore::detail::wait_v4l2_capture(7, 100, fake.table());

  EXPECT_EQ(result.status, camcore::detail::V4l2WaitStatus::Error);
  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->code, "capture_wait_event_failed");
  EXPECT_EQ(result.error->stage, "wait_capture");
  EXPECT_EQ(result.error->operation, "poll");
  EXPECT_EQ(result.error->resource, "fd=7");
  EXPECT_FALSE(result.error->error_number.has_value());
  EXPECT_EQ(fake.poll_calls, 1);
  EXPECT_EQ(fake.ioctl_calls, 0);
  EXPECT_EQ(fake.close_calls, 0);
  EXPECT_EQ(fake.munmap_calls, 0);
}

TEST(V4l2CaptureTest, WaitPollFailurePreservesErrnoWithoutReleasingResources) {
  FakeV4l2Syscalls fake;
  fake.poll_result = -1;
  fake.poll_errno = EIO;

  const auto result =
      camcore::detail::wait_v4l2_capture(7, 100, fake.table());

  EXPECT_EQ(result.status, camcore::detail::V4l2WaitStatus::Error);
  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->error_number, EIO);
  EXPECT_EQ(fake.poll_calls, 1);
  EXPECT_EQ(fake.ioctl_calls, 0);
  EXPECT_EQ(fake.close_calls, 0);
  EXPECT_EQ(fake.munmap_calls, 0);
}

} // namespace
