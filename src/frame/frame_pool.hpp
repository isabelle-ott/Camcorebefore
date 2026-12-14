#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>

namespace camcore::detail {

// 随采集帧一起传递的元数据。
// bytes_used 表示当前槽位中有效数据的字节数，
// 与槽位的固定容量分开记录。
struct FrameMetadata final {
  std::size_t bytes_used{0U};
  std::uint32_t sequence{0U};
  std::int64_t timestamp_microseconds{0};
  std::uint32_t width{0U};
  std::uint32_t height{0U};
  std::uint32_t pixel_format{0U};
};

struct FramePoolState;

// 帧租约独占帧池中的一个固定槽位，只能移动。
//
// 租约在调用 release() 或析构时归还槽位。
// 共享的控制状态会维持槽位存储的生命周期，
// 即使帧池对象意外提前析构，租约也能继续访问该槽位。
// 正常关闭管线时，仍须先归还所有租约，再销毁帧池。
class FrameLease final {
public:
  FrameLease() noexcept = default;
  ~FrameLease() noexcept;

  FrameLease(const FrameLease&) = delete;
  FrameLease& operator=(const FrameLease&) = delete;

  FrameLease(FrameLease&& other) noexcept;
  FrameLease& operator=(FrameLease&& other) noexcept;

  [[nodiscard]] bool valid() const noexcept;
  [[nodiscard]] std::uint8_t* data() noexcept;
  [[nodiscard]] const std::uint8_t* data() const noexcept;
  [[nodiscard]] std::size_t capacity() const noexcept;
  [[nodiscard]] std::size_t size() const noexcept;
  [[nodiscard]] const FrameMetadata& metadata() const noexcept;

  // 将一帧数据复制到租约持有的槽位。仅当 bytes_used 为 0 时源指针才可为空。
  // 元数据中的有效字节数必须与实际复制的字节数一致。
  [[nodiscard]] bool copy_from(const void* source, std::size_t bytes_used,
                               const FrameMetadata& metadata) noexcept;

  // 写入接口与复制接口等价，供生产者使用。
  [[nodiscard]] bool write(const void* source, std::size_t bytes_used,
                           const FrameMetadata& metadata) noexcept;

  // 显式归还槽位，可重复调用。
  // 若调用方未主动归还，析构函数会自动归还。
  void release() noexcept;

private:
  friend class FramePool;

  FrameLease(std::shared_ptr<FramePoolState> state,
             std::size_t slot_index) noexcept;

  std::shared_ptr<FramePoolState> state_{};
  std::size_t slot_index_{0U};
  bool active_{false};
};

// 固定容量的帧池。构造时一次性分配所有槽位的存储空间，
// 每个槽位的地址在帧池存续期间保持不变。
class FramePool final {
public:
  FramePool(std::size_t slot_count, std::size_t slot_capacity);
  ~FramePool() noexcept = default;

  FramePool(const FramePool&) = delete;
  FramePool& operator=(const FramePool&) = delete;
  FramePool(FramePool&&) noexcept = default;
  FramePool& operator=(FramePool&&) noexcept = default;

  [[nodiscard]] std::optional<FrameLease> try_acquire() noexcept;

  [[nodiscard]] std::size_t slot_count() const noexcept;
  [[nodiscard]] std::size_t slot_capacity() const noexcept;
  [[nodiscard]] std::size_t available_count() const noexcept;
  [[nodiscard]] std::size_t in_use_count() const noexcept;

private:
  std::shared_ptr<FramePoolState> state_{};
};

}  // 命名空间 camcore::detail
