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

// 固定容量的先进先出队列，用于存放只能移动的帧租约。
//
// 队列不会拷贝帧租约。try_push 失败时，调用者持有的帧租约保持不变，
// 以便调用者自行统计或主动丢弃该帧。
// close() 会禁止新帧入队，唤醒所有等待线程，同时允许已入队的帧继续出队，
// 直至队列清空。
class BoundedFrameQueue final {
public:
  //explicit防止隐式转换
  explicit BoundedFrameQueue(std::size_t capacity);
  ~BoundedFrameQueue() noexcept;



  //&对应拷贝操作，&&对应移动操作
  //delete：禁止使用指定函数，禁止拷贝构造
  BoundedFrameQueue(const BoundedFrameQueue&) = delete;
  //禁止拷贝赋值
  BoundedFrameQueue& operator=(const BoundedFrameQueue&) = delete;
  //禁止移动构造
  BoundedFrameQueue(BoundedFrameQueue&&) = delete;
  //禁止移动赋值
  BoundedFrameQueue& operator=(BoundedFrameQueue&&) = delete;

  [[nodiscard]] FrameQueuePushStatus try_push(FrameLease&& lease) noexcept;
  [[nodiscard]] FrameQueuePopResult try_pop() noexcept;
  [[nodiscard]] FrameQueuePopResult wait_pop();//无限等待
  // 最多等待 timeout 指定的时长，直到有帧入队或队列关闭。
  // 超时后若队列仍开启且为空，返回 Empty，让消费者处理其他事件。
  [[nodiscard]] FrameQueuePopResult wait_pop_for(std::chrono::milliseconds timeout);//限时等待

  // 可重复调用。首次关闭后不再接收新帧，
  // 已入队的帧仍可继续取出。
  void close() noexcept;

  [[nodiscard]] bool closed() const noexcept;
  [[nodiscard]] std::size_t capacity() const noexcept;
  [[nodiscard]] std::size_t size() const noexcept;

private:
  [[nodiscard]] FrameQueuePopResult pop_locked() noexcept;  // pop_locked：出队函数，调用前需持锁

  mutable std::mutex mutex_;                      // mutex：互斥锁，保护队列状态
  std::condition_variable condition_;             // condition：条件变量，供消费者等待新帧或队列关闭
  std::vector<std::optional<FrameLease>> slots_;  // slots：环形槽位数组，存放帧租约
  //optinal:一个可以为空的容器
  //queue是一个队列对象，内部后很多成员变量，其中slots_是其中的属性，是一个环形数组
  std::size_t head_{0U};                          // head：队头索引，指向下次出队位置
  std::size_t tail_{0U};                          // tail：队尾索引，指向下次入队位置
  std::size_t size_{0U};                          // size：计数器，记录队列中的帧数
  bool closed_{false};                            // closed：关闭标志，为真时禁止入队
};

}  // 命名空间 camcore::detail
