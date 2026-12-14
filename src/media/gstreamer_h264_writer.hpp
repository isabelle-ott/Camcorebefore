#pragma once

#include "frame/bounded_frame_queue.hpp"
#include "capture/v4l2_probe.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

namespace camcore::detail {

enum class H264WriterStatus {
  Completed,
  Error,
};

struct H264WriterOptions final {
  std::string output_path;
  std::string encoder_factory{"x264enc"};
  std::uint32_t width{1280U};
  std::uint32_t height{720U};
  std::uint32_t framerate_numerator{30U};
  std::uint32_t framerate_denominator{1U};
  std::size_t appsrc_max_buffers{3U};
  std::size_t appsrc_max_bytes{16U * 1024U * 1024U};
  // 设为 0 时，一直读到队列关闭且排空。
  // 否则，推送返回 GST_FLOW_OK 的次数达到指定值时停止。
  std::size_t target_frames{0U};
  std::chrono::milliseconds state_timeout{5000};
  std::chrono::milliseconds push_timeout{5000};
  std::chrono::milliseconds eos_timeout{10000};
};

struct H264WriterResult final {
  H264WriterStatus status{H264WriterStatus::Error};
  std::size_t pushed_to_appsrc{0U};
  std::optional<SystemError> error{};
  std::optional<SystemError> cleanup_error{};
};

using MediaStopRequest = std::function<std::optional<SystemError>()>;

// 依次处理只能移动的帧租约，直到队列关闭且排空。
// 将每份租约中的帧数据复制到新的 GstBuffer，再交给 appsrc 接管。
// 推送调用返回后，将租约归还给 FramePool。
// 本次调用创建的所有 GStreamer 对象均由消费者线程持有。
[[nodiscard]] H264WriterResult write_h264_mp4(
    BoundedFrameQueue& queue,
    const H264WriterOptions& options,
    MediaStopRequest request_stop = {});

}  // 命名空间 camcore::detail
