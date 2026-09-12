#include "v4l2_capture.hpp"

#include <cerrno>
#include <cstring>
#include <linux/videodev2.h>
#include <new>
#include <string>
#include <sys/eventfd.h>
#include <sys/mman.h>
#include <utility>

namespace camcore::detail {

namespace {

std::optional<SystemError> stop_after_frame_lease_error(
    V4l2CaptureSession &session) {
  return session.shutdown();
}

} // namespace

V4l2CaptureFormatResult
set_v4l2_capture_format(const int fd,
                        const V4l2CaptureFormat &requested_format,
                        const V4l2Syscalls &syscalls) {
  v4l2_format format{};
  format.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
  format.fmt.pix.width = requested_format.width;
  format.fmt.pix.height = requested_format.height;
  format.fmt.pix.pixelformat = requested_format.pixel_format;
  format.fmt.pix.field = V4L2_FIELD_ANY;

  // VIDIOC_S_FMT（设置并确认采集格式）会在同一结构体中回填实际格式。
  if (syscalls.ioctl_device(fd, VIDIOC_S_FMT, &format) == -1) {
    const int error_number = errno;
    return {SystemError{"capture_format_set_failed", "set_capture_format",
                        "ioctl", "fd=" + std::to_string(fd),
                        std::string{"VIDIOC_S_FMT"}, error_number,
                        "VIDIOC_S_FMT failed", ErrorContext{}},
            std::nullopt};
  }

  return {std::nullopt,
          V4l2CaptureFormat{format.fmt.pix.width, format.fmt.pix.height,
                            format.fmt.pix.pixelformat}};
}

V4l2CaptureDeviceConfigurationResult configure_v4l2_capture_device(
    const std::string_view device_path,
    const V4l2CaptureFormat &requested_format,
    const V4l2Syscalls &syscalls) {
  auto opened = open_v4l2_device(device_path, syscalls);
  if (opened.error.has_value()) {
    return {opened.error, std::nullopt};
  }

  const int fd = opened.fd->get();
  const auto configured =
      set_v4l2_capture_format(fd, requested_format, syscalls);
  if (configured.error.has_value()) {
    return {configured.error, std::nullopt};
  }

  const V4l2CaptureFormat &accepted_format = *configured.format;
  if (accepted_format.width != requested_format.width ||
      accepted_format.height != requested_format.height ||
      accepted_format.pixel_format != requested_format.pixel_format) {
    return {SystemError{"capture_format_mismatch", "validate_capture_format",
                        "validate", "fd=" + std::to_string(fd), std::nullopt,
                        std::nullopt,
                        "driver did not accept the requested capture format",
                        ErrorContext{}},
            std::nullopt};
  }

  return {std::nullopt,
          V4l2ConfiguredCaptureDevice{std::move(*opened.fd), accepted_format}};
}

V4l2BufferRequestResult
request_v4l2_mmap_buffers(const int fd, const std::uint32_t requested_count,
                          const V4l2Syscalls &syscalls) {
  v4l2_requestbuffers request{};

  // count 是期望数量；驱动会通过同一个结构体回填实际数量。
  request.count = requested_count;
  request.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
  request.memory = V4L2_MEMORY_MMAP;
  // ioctl（设备控制调用）执行 VIDIOC_REQBUFS（申请视频缓冲区）。
  const int result = syscalls.ioctl_device(fd, VIDIOC_REQBUFS, &request);
  if (result == -1) {
    // 先保存 errno（失败原因），避免后续调用覆盖它。
    const int error_number = errno;
    // 原写法 SystemError::from_errno(errno) 不适用：项目没有这个函数。
    // SystemError 是聚合结构，按声明顺序填写错误及发生位置。
    return {SystemError{
                "buffer_request_failed",       // code：错误类别
                "request_buffers",             // stage：发生阶段
                "ioctl",                       // operation：操作
                "fd=" + std::to_string(fd),    // resource：设备句柄
                std::string{"VIDIOC_REQBUFS"}, // ioctl：具体请求
                error_number,                  // 原始错误值
                "VIDIOC_REQBUFS failed",       // message：说明
                ErrorContext{},                // 无枚举索引
            },
            std::nullopt}; // 失败时不报告成功分配数量。
  }
  // 成功后不读取 errno；返回驱动回填的 count，而非 requested_count。
  // fd（文件描述符）由调用方拥有，本函数借用它，不负责关闭。
  return {std::nullopt, request.count};
}

V4l2BufferQueryResult query_v4l2_buffer(const int fd, const std::uint32_t index,
                                        const V4l2Syscalls &syscalls) {
  v4l2_buffer buffer{};
  buffer.index = index;
  buffer.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
  buffer.memory = V4L2_MEMORY_MMAP;

  // VIDIOC_QUERYBUF（查询指定视频缓冲区参数）会回填 length 和 offset。
  const int result = syscalls.ioctl_device(fd, VIDIOC_QUERYBUF, &buffer);
  if (result == -1) {
    const int error_number = errno;
    return {SystemError{
                "buffer_query_failed",
                "query_buffer",
                "ioctl",
                "fd=" + std::to_string(fd),
                std::string{"VIDIOC_QUERYBUF"},
                error_number,
                "VIDIOC_QUERYBUF failed",
                ErrorContext{std::nullopt, index, std::nullopt},
            },
            std::nullopt};
  }

  return {std::nullopt, V4l2BufferInfo{buffer.length, buffer.m.offset}};
}

V4l2BufferMapResult map_v4l2_buffer(const int fd, const std::uint32_t index,
                                    const V4l2BufferInfo &buffer,
                                    const V4l2Syscalls &syscalls) {
  void *const address =
      syscalls.map_region(nullptr, buffer.length, PROT_READ | PROT_WRITE,
                          MAP_SHARED, fd, static_cast<off_t>(buffer.offset));
  if (address == MAP_FAILED) {
    const int error_number = errno;
    return {SystemError{
                "buffer_map_failed",
                "map_buffer",
                "mmap",
                "fd=" + std::to_string(fd),
                std::nullopt,
                error_number,
                "mmap failed",
                ErrorContext{std::nullopt, index, std::nullopt},
            },
            std::nullopt};
  }

  return {std::nullopt,
          MappedRegion{address, buffer.length, syscalls.unmap_region}};
}

V4l2BufferMapCollectionResult
map_v4l2_buffers(const int fd, const std::vector<V4l2BufferInfo> &buffers,
                 const V4l2Syscalls &syscalls) {
  std::vector<MappedRegion> regions;
  regions.reserve(buffers.size());

  for (std::size_t index = 0; index < buffers.size(); ++index) {
    auto mapped = map_v4l2_buffer(fd, static_cast<std::uint32_t>(index),
                                  buffers[index], syscalls);
    if (mapped.error.has_value()) {
      return {mapped.error, std::nullopt};
    }
    regions.push_back(std::move(*mapped.region));
  }

  return {std::nullopt, std::move(regions)};
}

V4l2BufferQueueResult queue_v4l2_buffer(const int fd, const std::uint32_t index,
                                        const V4l2Syscalls &syscalls) {
  v4l2_buffer buffer{};
  buffer.index = index;
  buffer.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
  buffer.memory = V4L2_MEMORY_MMAP;
  constexpr int maximum_attempts = 3;
  for (int attempt = 0; attempt < maximum_attempts; ++attempt) {
    if (syscalls.ioctl_device(fd, VIDIOC_QBUF, &buffer) == 0) {
      return {std::nullopt};
    }
    const int error_number = errno;
    if (error_number != EINTR || attempt + 1 == maximum_attempts) {
      return {SystemError{"buffer_queue_failed", "queue_buffer", "ioctl",
                           "fd=" + std::to_string(fd),
                           std::string{"VIDIOC_QBUF"}, error_number,
                           "VIDIOC_QBUF failed",
                           ErrorContext{std::nullopt, index, std::nullopt}}};
    }
  }
  return {SystemError{"buffer_queue_failed", "queue_buffer", "ioctl",
                       "fd=" + std::to_string(fd),
                       std::string{"VIDIOC_QBUF"}, EINTR,
                       "VIDIOC_QBUF retry limit reached",
                       ErrorContext{std::nullopt, index, std::nullopt}}};
}

V4l2StreamOnResult stream_on_v4l2_capture(const int fd,
                                          const V4l2Syscalls &syscalls) {
  v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
  if (syscalls.ioctl_device(fd, VIDIOC_STREAMON, &type) == -1) {
    const int error_number = errno;
    return {SystemError{"stream_on_failed", "stream_on", "ioctl",
                         "fd=" + std::to_string(fd),
                         std::string{"VIDIOC_STREAMON"}, error_number,
                         "VIDIOC_STREAMON failed", ErrorContext{}}};
  }
  return {std::nullopt};
}

V4l2StreamOffResult stream_off_v4l2_capture(
    const int fd, const V4l2Syscalls &syscalls) {
  v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
  if (syscalls.ioctl_device(fd, VIDIOC_STREAMOFF, &type) == -1) {
    const int error_number = errno;
    return {SystemError{"stream_off_failed", "stream_off", "ioctl",
                        "fd=" + std::to_string(fd),
                        std::string{"VIDIOC_STREAMOFF"}, error_number,
                        "VIDIOC_STREAMOFF failed", ErrorContext{}}};
  }
  return {std::nullopt};
}

V4l2BufferDequeueResult dqbuf_v4l2_buffer(const int fd,
                                       const V4l2Syscalls &syscalls) {
  v4l2_buffer buffer{};
  buffer.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
  buffer.memory = V4L2_MEMORY_MMAP;
  // VIDIOC_DQBUF（注释：取回已填充缓冲区）由驱动回填索引与有效长度。
  if (syscalls.ioctl_device(fd, VIDIOC_DQBUF, &buffer) == -1) {
    const int error_number = errno;
    return {SystemError{"buffer_dequeue_failed", "dequeue_buffer", "ioctl",
                        "fd=" + std::to_string(fd),
                        std::string{"VIDIOC_DQBUF"}, error_number,
                        "VIDIOC_DQBUF failed", ErrorContext{}},
            std::nullopt};
  }
  const std::int64_t timestamp_microseconds =
      static_cast<std::int64_t>(buffer.timestamp.tv_sec) * 1000000LL +
      static_cast<std::int64_t>(buffer.timestamp.tv_usec);
  return {std::nullopt,
          V4l2DequeuedBuffer{buffer.index, buffer.bytesused, buffer.sequence,
                             timestamp_microseconds, buffer.flags}};
}

bool is_v4l2_buffer_bytes_used_valid(const std::uint32_t bytesused,
                                     const std::size_t mapped_length) noexcept {
  return static_cast<std::size_t>(bytesused) <= mapped_length;
}

bool is_v4l2_buffer_index_valid(const std::uint32_t index,
                                const std::size_t mapped_count) noexcept {
  return static_cast<std::size_t>(index) < mapped_count;
}

V4l2WaitResult wait_v4l2_capture(const int fd, const int timeout_ms,
                                 const V4l2Syscalls &syscalls) {
  pollfd descriptor{fd, POLLIN, 0};
  int result = -1;
  do {
    descriptor.revents = 0;
    result = syscalls.poll_device(&descriptor, 1, timeout_ms);
  } while (result == -1 && errno == EINTR);
  if (result == -1) {
    const int error_number = errno;
    return {V4l2WaitStatus::Error,
            SystemError{"capture_wait_failed", "wait_capture", "poll",
                        "fd=" + std::to_string(fd), std::nullopt,
                        error_number, "poll failed", ErrorContext{}}};
  }
  if (result == 0) {
    return {V4l2WaitStatus::Timeout, std::nullopt};
  }
  constexpr short error_events = POLLERR | POLLHUP | POLLNVAL;
  if ((descriptor.revents & error_events) != 0 ||
      (descriptor.revents & POLLIN) == 0) {
    return {V4l2WaitStatus::Error,
            SystemError{"capture_wait_event_failed", "wait_capture", "poll",
                        "fd=" + std::to_string(fd), std::nullopt, std::nullopt,
                        "poll returned without readable capture data",
                        ErrorContext{}}};
  }
  return {V4l2WaitStatus::Ready, std::nullopt};
}

V4l2WaitResult wait_v4l2_capture_or_stop(
    const int capture_fd, const int stop_fd, const int timeout_ms,
    const V4l2Syscalls &syscalls) {
  pollfd descriptors[2]{{capture_fd, POLLIN, 0}, {stop_fd, POLLIN, 0}};
  int result = -1;
  do {
    descriptors[0].revents = 0;
    descriptors[1].revents = 0;
    result = syscalls.poll_device(descriptors, 2U, timeout_ms);
  } while (result == -1 && errno == EINTR);
  if (result == -1) {
    const int error_number = errno;
    return {V4l2WaitStatus::Error,
            SystemError{"capture_wait_failed", "wait_capture", "poll",
                        "capture_fd=" + std::to_string(capture_fd) +
                            ",stop_fd=" + std::to_string(stop_fd),
                        std::nullopt, error_number, "poll failed",
                        ErrorContext{}}};
  }
  if (result == 0) {
    return {V4l2WaitStatus::Timeout, std::nullopt};
  }

  constexpr short error_events = POLLERR | POLLHUP | POLLNVAL;
  if ((descriptors[1].revents & error_events) != 0) {
    return {V4l2WaitStatus::Error,
            SystemError{"capture_stop_wait_event_failed", "wait_capture",
                        "poll", "fd=" + std::to_string(stop_fd),
                        std::nullopt, std::nullopt,
                        "poll reported an invalid stop event", ErrorContext{}}};
  }
  if ((descriptors[1].revents & POLLIN) != 0) {
    return {V4l2WaitStatus::Stopped, std::nullopt};
  }
  if ((descriptors[0].revents & error_events) != 0 ||
      (descriptors[0].revents & POLLIN) == 0) {
    return {V4l2WaitStatus::Error,
            SystemError{"capture_wait_event_failed", "wait_capture", "poll",
                        "fd=" + std::to_string(capture_fd), std::nullopt,
                        std::nullopt,
                        "poll returned without readable capture data",
                        ErrorContext{}}};
  }
  return {V4l2WaitStatus::Ready, std::nullopt};
}

V4l2CaptureSession::V4l2CaptureSession(
    UniqueFd fd, std::vector<MappedRegion> buffers,
    const V4l2CaptureFormat format, const V4l2Syscalls &syscalls) noexcept
    : fd_{std::move(fd)}, buffers_{std::move(buffers)}, format_{format},
      syscalls_{syscalls} {}

V4l2CaptureSession::~V4l2CaptureSession() noexcept {
  if (streaming_ && fd_.valid()) {
    v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    (void)syscalls_.ioctl_device(fd_.get(), VIDIOC_STREAMOFF, &type);
    streaming_ = false;
  }
}

V4l2CaptureSession::V4l2CaptureSession(
    V4l2CaptureSession &&other) noexcept
    : fd_{std::move(other.fd_)}, buffers_{std::move(other.buffers_)},
      format_{other.format_}, syscalls_{other.syscalls_},
      streaming_{std::exchange(other.streaming_, false)} {}

int V4l2CaptureSession::fd() const noexcept { return fd_.get(); }

std::size_t V4l2CaptureSession::buffer_count() const noexcept {
  return buffers_.size();
}

const void *V4l2CaptureSession::buffer_data(
    const std::size_t index) const noexcept {
  return index < buffers_.size() ? buffers_[index].data() : nullptr;
}

std::size_t V4l2CaptureSession::buffer_size(
    const std::size_t index) const noexcept {
  return index < buffers_.size() ? buffers_[index].size() : 0U;
}

const V4l2CaptureFormat &V4l2CaptureSession::format() const noexcept {
  return format_;
}

const V4l2Syscalls &V4l2CaptureSession::syscalls() const noexcept {
  return syscalls_;
}

bool V4l2CaptureSession::streaming() const noexcept { return streaming_; }

std::optional<SystemError> V4l2CaptureSession::shutdown() {
  std::optional<SystemError> cleanup_error;
  if (streaming_ && fd_.valid()) {
    auto stopped = stream_off_v4l2_capture(fd_.get(), syscalls_);
    streaming_ = false;
    if (stopped.error.has_value()) {
      cleanup_error.emplace(std::move(*stopped.error));
    }
  }

  for (std::size_t index = buffers_.size(); index > 0U; --index) {
    const std::size_t buffer_index = index - 1U;
    const auto unmap_error = buffers_[buffer_index].unmap_with_error();
    if (unmap_error.has_value() && !cleanup_error.has_value()) {
      cleanup_error.emplace(SystemError{
          "capture_buffer_unmap_failed", "shutdown_capture", "munmap",
          "fd=" + std::to_string(fd_.get()), std::nullopt, *unmap_error,
          "failed to unmap a capture buffer",
          ErrorContext{std::nullopt,
                       static_cast<std::uint32_t>(buffer_index), std::nullopt}});
    }
  }
  buffers_.clear();

  const int device_fd = fd_.get();
  const auto close_error = fd_.close_with_error();
  if (close_error.has_value() && !cleanup_error.has_value()) {
    cleanup_error.emplace(SystemError{
        "capture_device_close_failed", "shutdown_capture", "close",
        "fd=" + std::to_string(device_fd), std::nullopt, *close_error,
        "failed to close the capture device", ErrorContext{}});
  }
  return cleanup_error;
}

V4l2CaptureInitializationResult initialize_v4l2_capture(
    const std::string_view device_path,
    const V4l2CaptureFormat &requested_format,
    const std::uint32_t requested_buffer_count,
    const V4l2Syscalls &syscalls) {
  constexpr std::uint32_t maximum_capture_buffers = 32U;
  if (requested_buffer_count == 0U ||
      requested_buffer_count > maximum_capture_buffers) {
    return {SystemError{"capture_buffer_request_invalid", "request_buffers",
                        "validate", std::string{device_path}, std::nullopt,
                        std::nullopt,
                        "requested capture buffer count is out of range",
                        ErrorContext{}},
            std::nullopt};
  }

  auto configured =
      configure_v4l2_capture_device(device_path, requested_format, syscalls);
  if (configured.error.has_value()) {
    return {configured.error, std::nullopt};
  }
  if (!configured.device.has_value()) {
    return {SystemError{"capture_configuration_missing", "configure_capture",
                        "validate", std::string{device_path}, std::nullopt,
                        std::nullopt,
                        "capture configuration returned no device",
                        ErrorContext{}},
            std::nullopt};
  }

  auto device = std::move(*configured.device);
  const auto requested = request_v4l2_mmap_buffers(
      device.fd.get(), requested_buffer_count, syscalls);
  if (requested.error.has_value()) {
    return {requested.error, std::nullopt};
  }
  if (!requested.buffer_count.has_value() ||
      *requested.buffer_count == 0U ||
      *requested.buffer_count > maximum_capture_buffers) {
    return {SystemError{"capture_buffer_count_invalid", "request_buffers",
                        "validate", "fd=" + std::to_string(device.fd.get()),
                        std::string{"VIDIOC_REQBUFS"}, std::nullopt,
                        "driver returned an invalid capture buffer count",
                        ErrorContext{}},
            std::nullopt};
  }

  std::vector<V4l2BufferInfo> buffer_infos;
  buffer_infos.reserve(*requested.buffer_count);
  for (std::uint32_t index = 0U; index < *requested.buffer_count; ++index) {
    const auto queried = query_v4l2_buffer(device.fd.get(), index, syscalls);
    if (queried.error.has_value()) {
      return {queried.error, std::nullopt};
    }
    if (!queried.buffer.has_value() || queried.buffer->length == 0U) {
      return {SystemError{"capture_buffer_length_invalid", "query_buffer",
                          "validate",
                          "fd=" + std::to_string(device.fd.get()),
                          std::string{"VIDIOC_QUERYBUF"}, std::nullopt,
                          "driver returned an empty capture buffer",
                          ErrorContext{std::nullopt, index, std::nullopt}},
              std::nullopt};
    }
    buffer_infos.push_back(*queried.buffer);
  }

  auto mapped = map_v4l2_buffers(device.fd.get(), buffer_infos, syscalls);
  if (mapped.error.has_value()) {
    return {mapped.error, std::nullopt};
  }
  if (!mapped.regions.has_value()) {
    return {SystemError{"capture_mappings_missing", "map_buffers", "validate",
                        "fd=" + std::to_string(device.fd.get()), std::nullopt,
                        std::nullopt,
                        "capture mapping returned no regions", ErrorContext{}},
            std::nullopt};
  }

  for (std::uint32_t index = 0U; index < *requested.buffer_count; ++index) {
    const auto queued = queue_v4l2_buffer(device.fd.get(), index, syscalls);
    if (queued.error.has_value()) {
      return {queued.error, std::nullopt};
    }
  }

  const auto started = stream_on_v4l2_capture(device.fd.get(), syscalls);
  if (started.error.has_value()) {
    return {started.error, std::nullopt};
  }

  return {std::nullopt,
          std::optional<V4l2CaptureSession>{
              std::in_place, std::move(device.fd),
              std::move(*mapped.regions), device.format, syscalls}};
}

V4l2CaptureStopSignal::V4l2CaptureStopSignal(
    UniqueFd fd, const V4l2Syscalls::WriteFunction write_function) noexcept
    : fd_{std::move(fd)}, write_function_{write_function} {}

int V4l2CaptureStopSignal::fd() const noexcept { return fd_.get(); }

std::optional<SystemError> V4l2CaptureStopSignal::request_stop() const {
  if (!fd_.valid() || write_function_ == nullptr) {
    return SystemError{"capture_stop_notify_invalid", "request_stop",
                       "validate", "stop_signal", std::nullopt, std::nullopt,
                       "capture stop signal is not usable", ErrorContext{}};
  }

  const std::uint64_t value = 1U;
  ssize_t result = -1;
  do {
    result = write_function_(fd_.get(), &value, sizeof(value));
  } while (result == -1 && errno == EINTR);

  if (result != static_cast<ssize_t>(sizeof(value))) {
    const int error_number = result == -1 ? errno : EIO;
    return SystemError{"capture_stop_notify_failed", "request_stop", "write",
                       "fd=" + std::to_string(fd_.get()), std::nullopt,
                       error_number, "failed to write capture stop signal",
                       ErrorContext{}};
  }
  return std::nullopt;
}

V4l2CaptureStopSignalResult
create_v4l2_capture_stop_signal(const V4l2Syscalls &syscalls) {
  if (syscalls.create_event_fd == nullptr || syscalls.close_fd == nullptr ||
      syscalls.write_fd == nullptr) {
    return {SystemError{"capture_stop_create_invalid", "create_stop_signal",
                        "validate", "syscalls", std::nullopt, std::nullopt,
                        "capture stop syscall table is incomplete",
                        ErrorContext{}},
            std::nullopt};
  }

  const int fd = syscalls.create_event_fd(0U, EFD_CLOEXEC | EFD_NONBLOCK);
  if (fd == -1) {
    const int error_number = errno;
    return {SystemError{"capture_stop_create_failed", "create_stop_signal",
                        "eventfd", "eventfd", std::nullopt, error_number,
                        "failed to create capture stop signal",
                        ErrorContext{}},
            std::nullopt};
  }
  return {std::nullopt,
          V4l2CaptureStopSignal{
              UniqueFd{fd, syscalls.close_fd}, syscalls.write_fd}};
}

V4l2FrameCaptureResult capture_one_v4l2_frame(
    V4l2CaptureSession &session, const int timeout_ms,
    const std::optional<int> stop_fd) {
  if (!session.streaming()) {
    return {V4l2FrameCaptureStatus::Error,
            SystemError{"capture_session_not_streaming", "capture_frame",
                        "validate", "fd=" + std::to_string(session.fd()),
                        std::nullopt, std::nullopt,
                        "capture session is not streaming", ErrorContext{}},
            std::nullopt,
            std::nullopt};
  }

  const V4l2WaitResult waited =
      stop_fd.has_value()
          ? wait_v4l2_capture_or_stop(session.fd(), *stop_fd, timeout_ms,
                                      session.syscalls())
          : wait_v4l2_capture(session.fd(), timeout_ms, session.syscalls());
  if (waited.status == V4l2WaitStatus::Timeout) {
    return {V4l2FrameCaptureStatus::Timeout, std::nullopt, std::nullopt,
            std::nullopt};
  }
  if (waited.status == V4l2WaitStatus::Stopped) {
    return {V4l2FrameCaptureStatus::Stopped, std::nullopt, std::nullopt,
            std::nullopt};
  }
  if (waited.status == V4l2WaitStatus::Error) {
    return {V4l2FrameCaptureStatus::Error, waited.error, std::nullopt,
            std::nullopt};
  }

  const auto dequeued = dqbuf_v4l2_buffer(session.fd(), session.syscalls());
  if (dequeued.error.has_value()) {
    return {V4l2FrameCaptureStatus::Error, dequeued.error, std::nullopt,
            std::nullopt};
  }
  if (!dequeued.buffer.has_value()) {
    return {V4l2FrameCaptureStatus::Error,
            SystemError{"capture_buffer_missing", "capture_frame", "validate",
                        "fd=" + std::to_string(session.fd()),
                        std::string{"VIDIOC_DQBUF"}, std::nullopt,
                        "dequeue returned no buffer", ErrorContext{}},
            std::nullopt,
            std::nullopt};
  }

  const V4l2DequeuedBuffer &buffer = *dequeued.buffer;
  if (!is_v4l2_buffer_index_valid(buffer.index, session.buffer_count())) {
    const std::string resource = "fd=" + std::to_string(session.fd());
    const auto cleanup_error = stop_after_frame_lease_error(session);
    return {V4l2FrameCaptureStatus::Error,
            SystemError{"capture_buffer_index_invalid", "capture_frame",
                        "validate", resource,
                        std::string{"VIDIOC_DQBUF"}, std::nullopt,
                        "driver returned an invalid capture buffer index",
                        ErrorContext{std::nullopt, buffer.index, std::nullopt}},
            std::nullopt,
            cleanup_error};
  }

  const std::size_t mapped_length = session.buffer_size(buffer.index);
  if ((buffer.flags & V4L2_BUF_FLAG_ERROR) != 0U) {
    const auto requeued =
        queue_v4l2_buffer(session.fd(), buffer.index, session.syscalls());
    if (requeued.error.has_value()) {
      const auto cleanup_error = stop_after_frame_lease_error(session);
      return {V4l2FrameCaptureStatus::Error, requeued.error, std::nullopt,
              cleanup_error};
    }
    return {V4l2FrameCaptureStatus::Error,
            SystemError{"capture_frame_corrupt", "capture_frame", "validate",
                        "fd=" + std::to_string(session.fd()),
                        std::string{"VIDIOC_DQBUF"}, std::nullopt,
                        "driver marked the captured frame as corrupt",
                        ErrorContext{std::nullopt, buffer.index, std::nullopt}},
            std::nullopt,
            std::nullopt};
  }
  if (buffer.bytesused == 0U ||
      !is_v4l2_buffer_bytes_used_valid(buffer.bytesused, mapped_length)) {
    const auto requeued =
        queue_v4l2_buffer(session.fd(), buffer.index, session.syscalls());
    const char *const code = buffer.bytesused == 0U
                                 ? "capture_frame_empty"
                                 : "capture_frame_size_invalid";
    if (requeued.error.has_value()) {
      const auto cleanup_error = stop_after_frame_lease_error(session);
      return {V4l2FrameCaptureStatus::Error,
              requeued.error,
              std::nullopt,
              cleanup_error};
    }
    return {V4l2FrameCaptureStatus::Error,
            SystemError{code, "capture_frame", "validate",
                        "fd=" + std::to_string(session.fd()),
                        std::string{"VIDIOC_DQBUF"}, std::nullopt,
                        "driver returned an invalid frame size",
                        ErrorContext{std::nullopt, buffer.index, std::nullopt}},
            std::nullopt,
            std::nullopt};
  }

  std::vector<std::uint8_t> bytes;
  try {
    bytes.resize(buffer.bytesused);
  } catch (const std::bad_alloc &) {
    const auto requeued =
        queue_v4l2_buffer(session.fd(), buffer.index, session.syscalls());
    if (requeued.error.has_value()) {
      const auto cleanup_error = stop_after_frame_lease_error(session);
      return {V4l2FrameCaptureStatus::Error,
              requeued.error,
              std::nullopt,
              cleanup_error};
    }
    return {V4l2FrameCaptureStatus::Error,
            SystemError{"capture_frame_allocation_failed", "capture_frame",
                        "allocate", "bytes=" + std::to_string(buffer.bytesused),
                        std::nullopt, ENOMEM,
                        "failed to allocate owned frame storage",
                        ErrorContext{std::nullopt, buffer.index, std::nullopt}},
            std::nullopt,
            std::nullopt};
  }

  std::memcpy(bytes.data(), session.buffer_data(buffer.index), bytes.size());
  const auto requeued =
      queue_v4l2_buffer(session.fd(), buffer.index, session.syscalls());
  if (requeued.error.has_value()) {
    const auto cleanup_error = stop_after_frame_lease_error(session);
    return {V4l2FrameCaptureStatus::Error,
            requeued.error,
            std::nullopt,
            cleanup_error};
  }

  return {V4l2FrameCaptureStatus::Captured, std::nullopt,
          V4l2CapturedFrame{std::move(bytes), buffer.index, buffer.sequence,
                            buffer.timestamp_microseconds, session.format()},
          std::nullopt};
}

} // namespace camcore::detail
