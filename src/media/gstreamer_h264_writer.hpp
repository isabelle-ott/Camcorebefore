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
  // Zero means drain until queue closure; otherwise stop after exactly this
  // many successful GST_FLOW_OK pushes.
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

using MediaStopRequest =
    std::function<std::optional<SystemError>()>;

// Consumes move-only leases until the queue is closed and drained. Each lease
// is copied into a new GstBuffer; appsrc takes that buffer, while the lease is
// returned to FramePool after push returns. The consumer thread owns all
// GStreamer objects created by this call.
[[nodiscard]] H264WriterResult write_h264_mp4(
    BoundedFrameQueue& queue,
    const H264WriterOptions& options,
    MediaStopRequest request_stop = {});

}  // namespace camcore::detail
