#pragma once

#include "frame/bounded_frame_queue.hpp"
#include "v4l2_capture.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace camcore::detail {

enum class CaptureProducerStatus {
  TargetReached,
  Stopped,
  Error,
};

struct CaptureProducerOptions final {
  std::size_t target_enqueued_frames{0U};
  int wait_timeout_ms{1000};
  std::optional<int> stop_fd{};
};

struct CaptureProducerStats final {
  std::size_t dequeued{0U};
  std::size_t enqueued{0U};
  std::size_t dropped_pool{0U};
  std::size_t dropped_queue{0U};
  std::size_t dropped_invalid{0U};
  std::size_t sequence_gaps{0U};
};

struct CaptureProducerResult final {
  CaptureProducerStatus status{CaptureProducerStatus::Error};
  CaptureProducerStats stats{};
  std::optional<SystemError> error{};
  std::optional<SystemError> cleanup_error{};
};

// Runs one producer loop.  The V4L2 session remains the owner of driver
// buffers; this function copies each valid DQBUF payload into a FrameLease,
// QBUF's the driver buffer, then publishes the lease to the bounded queue.
// A timeout is retryable.  Every terminal path closes the queue so a waiting
// consumer can exit.
[[nodiscard]] CaptureProducerResult run_capture_producer(
    V4l2CaptureSession& session,
    FramePool& frame_pool,
    BoundedFrameQueue& queue,
    const CaptureProducerOptions& options);

}  // namespace camcore::detail
