#pragma once

#include "v4l2_probe.hpp"
#include "platform/mapped_region.hpp"

#include <cstdint>
#include <cstddef>
#include <optional>
#include <string_view>
#include <vector>

namespace camcore::detail {

struct V4l2BufferRequestResult final {
  std::optional<SystemError> error;
  std::optional<std::uint32_t> buffer_count;
};

// 申请驱动缓冲区供后续内存映射使用；借用 fd，返回驱动实际分配数量。
[[nodiscard]] V4l2BufferRequestResult
request_v4l2_mmap_buffers(int fd, std::uint32_t requested_count,
                          const V4l2Syscalls &syscalls);

struct V4l2BufferInfo final {
  std::uint32_t length;
  std::uint32_t offset;
};

struct V4l2BufferQueryResult final {
  std::optional<SystemError> error;
  std::optional<V4l2BufferInfo> buffer;
};

// 借用设备句柄，查询缓冲区长度与映射偏移；不执行映射或关闭操作。
[[nodiscard]] V4l2BufferQueryResult
query_v4l2_buffer(int fd, std::uint32_t index, const V4l2Syscalls &syscalls);

struct V4l2BufferMapResult final {
  std::optional<SystemError> error;
  std::optional<MappedRegion> region;
};

// 借用设备句柄，将一个已查询的缓冲区映射到进程地址空间；映射区域由返回值拥有。
[[nodiscard]] V4l2BufferMapResult
map_v4l2_buffer(int fd, std::uint32_t index, const V4l2BufferInfo &buffer,
                const V4l2Syscalls &syscalls);

struct V4l2BufferMapCollectionResult final {
  std::optional<SystemError> error;
  std::optional<std::vector<MappedRegion>> regions;
};

// 依次映射多个已查询缓冲区；失败时释放本函数已取得的全部映射。
[[nodiscard]] V4l2BufferMapCollectionResult
map_v4l2_buffers(int fd, const std::vector<V4l2BufferInfo> &buffers,
                 const V4l2Syscalls &syscalls);

struct V4l2BufferQueueResult final { std::optional<SystemError> error; };
[[nodiscard]] V4l2BufferQueueResult
queue_v4l2_buffer(int fd, std::uint32_t index, const V4l2Syscalls &syscalls);

struct V4l2StreamOnResult final { std::optional<SystemError> error; };
[[nodiscard]] V4l2StreamOnResult
stream_on_v4l2_capture(int fd, const V4l2Syscalls &syscalls);

struct V4l2StreamOffResult final { std::optional<SystemError> error; };
[[nodiscard]] V4l2StreamOffResult
stream_off_v4l2_capture(int fd, const V4l2Syscalls &syscalls);

struct V4l2DequeuedBuffer final {
  std::uint32_t index;
  std::uint32_t bytesused;
  std::uint32_t sequence;
  std::int64_t timestamp_microseconds;
  std::uint32_t flags;
};

struct V4l2BufferDequeueResult final {
  std::optional<SystemError> error;
  std::optional<V4l2DequeuedBuffer> buffer;
};

// 借用设备句柄；成功返回索引及有效字节数，不复制帧或释放资源。
// 调用方处理完数据后负责归还缓冲区；失败不返回可用缓冲区。
[[nodiscard]] V4l2BufferDequeueResult
dqbuf_v4l2_buffer(int fd, const V4l2Syscalls &syscalls);

// 校验驱动报告的有效字节数是否落在对应映射区域内。
[[nodiscard]] bool
is_v4l2_buffer_bytes_used_valid(std::uint32_t bytesused,
                                std::size_t mapped_length) noexcept;

[[nodiscard]] bool
is_v4l2_buffer_index_valid(std::uint32_t index,
                           std::size_t mapped_count) noexcept;

enum class V4l2WaitStatus {
  Ready,
  Timeout,
  Stopped,
  Error,
};

struct V4l2WaitResult final {
  V4l2WaitStatus status;
  std::optional<SystemError> error;
};

// 借用设备句柄，等待采集缓冲区可读；超时和错误都不取帧或释放资源。
[[nodiscard]] V4l2WaitResult
wait_v4l2_capture(int fd, int timeout_ms, const V4l2Syscalls &syscalls);

// 同时等待相机帧和停止通知；停止事件优先，不会在此函数中取帧。
[[nodiscard]] V4l2WaitResult
wait_v4l2_capture_or_stop(int capture_fd, int stop_fd, int timeout_ms,
                          const V4l2Syscalls &syscalls);

struct V4l2CaptureFormat final {
  std::uint32_t width;
  std::uint32_t height;
  std::uint32_t pixel_format;
};

struct V4l2CaptureFormatResult final {
  std::optional<SystemError> error;
  std::optional<V4l2CaptureFormat> format;
};

// 借用设备句柄，通过 VIDIOC_S_FMT（设置并确认采集格式）返回驱动实际接受的格式。
[[nodiscard]] V4l2CaptureFormatResult
set_v4l2_capture_format(int fd, const V4l2CaptureFormat &requested_format,
                        const V4l2Syscalls &syscalls);

struct V4l2ConfiguredCaptureDevice final {
  UniqueFd fd;
  V4l2CaptureFormat format;
};

struct V4l2CaptureDeviceConfigurationResult final {
  std::optional<SystemError> error;
  std::optional<V4l2ConfiguredCaptureDevice> device;
};

// 打开设备并确认驱动接受固定格式；成功时把 fd 唯一所有权交给返回值。
[[nodiscard]] V4l2CaptureDeviceConfigurationResult
configure_v4l2_capture_device(std::string_view device_path,
                              const V4l2CaptureFormat &requested_format,
                              const V4l2Syscalls &syscalls);

class V4l2CaptureSession final {
public:
  V4l2CaptureSession(UniqueFd fd, std::vector<MappedRegion> buffers,
                     V4l2CaptureFormat format,
                     const V4l2Syscalls &syscalls) noexcept;
  ~V4l2CaptureSession() noexcept;

  V4l2CaptureSession(const V4l2CaptureSession &) = delete;
  V4l2CaptureSession &operator=(const V4l2CaptureSession &) = delete;
  V4l2CaptureSession(V4l2CaptureSession &&other) noexcept;
  V4l2CaptureSession &operator=(V4l2CaptureSession &&) = delete;

  [[nodiscard]] int fd() const noexcept;
  [[nodiscard]] std::size_t buffer_count() const noexcept;
  [[nodiscard]] const void *buffer_data(std::size_t index) const noexcept;
  [[nodiscard]] std::size_t buffer_size(std::size_t index) const noexcept;
  [[nodiscard]] const V4l2CaptureFormat &format() const noexcept;
  [[nodiscard]] const V4l2Syscalls &syscalls() const noexcept;
  [[nodiscard]] bool streaming() const noexcept;

  // 幂等停止：先 STREAMOFF，再解除全部映射，最后关闭设备 fd。
  [[nodiscard]] std::optional<SystemError> shutdown();

private:
  UniqueFd fd_;
  std::vector<MappedRegion> buffers_;
  V4l2CaptureFormat format_;
  V4l2Syscalls syscalls_;
  bool streaming_{true};
};

struct V4l2CaptureInitializationResult final {
  std::optional<SystemError> error;
  std::optional<V4l2CaptureSession> session;
};

[[nodiscard]] V4l2CaptureInitializationResult
initialize_v4l2_capture(std::string_view device_path,
                        const V4l2CaptureFormat &requested_format,
                        std::uint32_t requested_buffer_count,
                        const V4l2Syscalls &syscalls);

class V4l2CaptureStopSignal final {
public:
  V4l2CaptureStopSignal(UniqueFd fd,
                        V4l2Syscalls::WriteFunction write_function) noexcept;

  V4l2CaptureStopSignal(const V4l2CaptureStopSignal &) = delete;
  V4l2CaptureStopSignal &operator=(const V4l2CaptureStopSignal &) = delete;
  V4l2CaptureStopSignal(V4l2CaptureStopSignal &&) noexcept = default;
  V4l2CaptureStopSignal &
  operator=(V4l2CaptureStopSignal &&) noexcept = default;

  [[nodiscard]] int fd() const noexcept;
  [[nodiscard]] std::optional<SystemError> request_stop() const;

private:
  UniqueFd fd_;
  V4l2Syscalls::WriteFunction write_function_{nullptr};
};

struct V4l2CaptureStopSignalResult final {
  std::optional<SystemError> error;
  std::optional<V4l2CaptureStopSignal> signal;
};

[[nodiscard]] V4l2CaptureStopSignalResult
create_v4l2_capture_stop_signal(const V4l2Syscalls &syscalls);

struct V4l2CapturedFrame final {
  std::vector<std::uint8_t> bytes;
  std::uint32_t buffer_index;
  std::uint32_t sequence;
  std::int64_t timestamp_microseconds;
  V4l2CaptureFormat format;
};

enum class V4l2FrameCaptureStatus {
  Captured,
  Timeout,
  Stopped,
  Error,
};

struct V4l2FrameCaptureResult final {
  V4l2FrameCaptureStatus status;
  std::optional<SystemError> error;
  std::optional<V4l2CapturedFrame> frame;
  // 若为不可恢复的帧租约错误，记录停止流时的附加清理错误。
  std::optional<SystemError> cleanup_error;
};

// 在 QBUF 前复制驱动数据，返回帧不再借用 MMAP 区域。
[[nodiscard]] V4l2FrameCaptureResult
capture_one_v4l2_frame(V4l2CaptureSession &session, int timeout_ms,
                       std::optional<int> stop_fd);

} // namespace camcore::detail
