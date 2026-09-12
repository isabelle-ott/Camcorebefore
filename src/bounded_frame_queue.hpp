#pragma once

#include "frame_pool.hpp"

#include <cstddef>
#include <condition_variable>
#include <chrono>
#include <mutex>
#include <optional>
#include <vector>

namespace camcore::detail {

enum class FrameQueuePushStatus {
  Accepted,
  Full,
  Closed,
};

enum class FrameQueuePopStatus {
  Item,
  Empty,
  Closed,
};

struct FrameQueuePopResult final {
  FrameQueuePopStatus status{FrameQueuePopStatus::Empty};
  std::optional<FrameLease> lease{};
};

// Fixed-capacity FIFO for move-only frame leases.
//
// The queue never copies a lease.  A failed try_push leaves the caller's
// lease untouched so the caller can count/drop it explicitly.  close() stops
// new pushes, wakes waiters, and still allows already queued frames to drain.
class BoundedFrameQueue final {
public:
  explicit BoundedFrameQueue(std::size_t capacity);
  ~BoundedFrameQueue() noexcept;

  BoundedFrameQueue(const BoundedFrameQueue&) = delete;
  BoundedFrameQueue& operator=(const BoundedFrameQueue&) = delete;
  BoundedFrameQueue(BoundedFrameQueue&&) = delete;
  BoundedFrameQueue& operator=(BoundedFrameQueue&&) = delete;

  [[nodiscard]] FrameQueuePushStatus try_push(FrameLease&& lease) noexcept;
  [[nodiscard]] FrameQueuePopResult try_pop() noexcept;
  [[nodiscard]] FrameQueuePopResult wait_pop();
  // Waits at most timeout for an item or close().  An open, empty queue after
  // the deadline returns Empty so consumers can service other event sources.
  [[nodiscard]] FrameQueuePopResult wait_pop_for(std::chrono::milliseconds timeout);

  // Idempotent.  Existing items remain available to pop; no new item may be
  // accepted after the first close.
  void close() noexcept;

  [[nodiscard]] bool closed() const noexcept;
  [[nodiscard]] std::size_t capacity() const noexcept;
  [[nodiscard]] std::size_t size() const noexcept;

private:
  [[nodiscard]] FrameQueuePopResult pop_locked() noexcept;

  mutable std::mutex mutex_;
  std::condition_variable condition_;
  std::vector<std::optional<FrameLease>> slots_;
  std::size_t head_{0U};
  std::size_t tail_{0U};
  std::size_t size_{0U};
  bool closed_{false};
};

}  // namespace camcore::detail
