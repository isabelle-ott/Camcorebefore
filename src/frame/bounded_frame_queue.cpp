#include "bounded_frame_queue.hpp"

#include <utility>

namespace camcore::detail {

BoundedFrameQueue::BoundedFrameQueue(const std::size_t capacity)
    : slots_(capacity) {}

BoundedFrameQueue::~BoundedFrameQueue() noexcept {
  // 销毁队列前，必须先用 join 等待所有生产者和消费者线程退出，
  // 确保没有线程仍在等待。若在析构函数中才唤醒线程，
  // 线程恢复执行时，条件变量可能已被销毁。
  std::lock_guard<std::mutex> lock{mutex_};
  closed_ = true;
  // 持锁清空每个槽位，确保队列中的每份租约只归还一次。
  // 随后槽位数组会自动析构。
  for (auto& slot : slots_) {
    slot.reset();
  }
  size_ = 0U;
}

FrameQueuePushStatus BoundedFrameQueue::try_push(FrameLease&& lease) noexcept {
  std::lock_guard<std::mutex> lock{mutex_};
  if (closed_) {
    return FrameQueuePushStatus::Closed;
  }
  if (size_ == slots_.size()) {
    return FrameQueuePushStatus::Full;
  }

  slots_[tail_].emplace(std::move(lease));
  tail_ = slots_.empty() ? 0U : (tail_ + 1U) % slots_.size();
  ++size_;
  condition_.notify_one();
  return FrameQueuePushStatus::Accepted;
}

FrameQueuePopResult BoundedFrameQueue::pop_locked() noexcept {
  if (size_ == 0U) {
    return {closed_ ? FrameQueuePopStatus::Closed
                    : FrameQueuePopStatus::Empty,
            std::nullopt};
  }

  std::optional<FrameLease> lease{std::move(slots_[head_])};
  slots_[head_].reset();
  head_ = slots_.empty() ? 0U : (head_ + 1U) % slots_.size();
  --size_;
  return {FrameQueuePopStatus::Item, std::move(lease)};
}

FrameQueuePopResult BoundedFrameQueue::try_pop() noexcept {
  std::lock_guard<std::mutex> lock{mutex_};
  return pop_locked();
}

FrameQueuePopResult BoundedFrameQueue::wait_pop() {
  std::unique_lock<std::mutex> lock{mutex_};
  condition_.wait(lock, [this] { return size_ != 0U || closed_; });
  return pop_locked();
}

FrameQueuePopResult BoundedFrameQueue::wait_pop_for(
    const std::chrono::milliseconds timeout) {
  std::unique_lock<std::mutex> lock{mutex_};
  (void)condition_.wait_for(lock, timeout,
                            [this] { return size_ != 0U || closed_; });
  return pop_locked();
}

void BoundedFrameQueue::close() noexcept {
  {
    std::lock_guard<std::mutex> lock{mutex_};
    if (closed_) {
      return;
    }
    closed_ = true;
  }
  condition_.notify_all();
}

bool BoundedFrameQueue::closed() const noexcept {
  std::lock_guard<std::mutex> lock{mutex_};
  return closed_;
}

std::size_t BoundedFrameQueue::capacity() const noexcept {
  return slots_.size();
}

std::size_t BoundedFrameQueue::size() const noexcept {
  std::lock_guard<std::mutex> lock{mutex_};
  return size_;
}

}  // 命名空间 camcore::detail
