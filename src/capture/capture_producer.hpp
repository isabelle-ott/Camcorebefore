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

// 运行生产者循环。V4L2（Linux 视频采集接口）会话始终持有驱动缓冲区。
// 每次通过 DQBUF 取出缓冲区后，将有效帧数据复制到帧租约中，
// 再通过 QBUF 归还驱动缓冲区，最后把租约放入有界队列。
// 等待超时后可重试。无论循环因何退出，都会关闭队列，
// 让正在等待的消费者也能退出。
[[nodiscard]] CaptureProducerResult run_capture_producer(
    V4l2CaptureSession& session,
    FramePool& frame_pool,
    BoundedFrameQueue& queue,
    const CaptureProducerOptions& options);

}  // 命名空间 camcore::detail
