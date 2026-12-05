#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>

namespace camcore::detail {

// Metadata that travels with one captured frame.  bytes_used is the number of
// bytes currently valid in the associated slot; it is deliberately separate
// from the fixed slot capacity.
struct FrameMetadata final {
  std::size_t bytes_used{0U};
  std::uint32_t sequence{0U};
  std::int64_t timestamp_microseconds{0};
  std::uint32_t width{0U};
  std::uint32_t height{0U};
  std::uint32_t pixel_format{0U};
};

struct FramePoolState;

// Move-only ownership token for one fixed frame-pool slot.
//
// A lease owns the slot until release() or destruction.  Its shared control
// state keeps the slot storage alive if a caller accidentally lets the pool
// object leave scope first; normal pipeline shutdown must still release all
// leases before destroying the pool.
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

  // Copies one frame into this lease.  The source may be null only when
  // bytes_used is zero.  Metadata must agree with the copied byte count.
  [[nodiscard]] bool copy_from(const void* source, std::size_t bytes_used,
                               const FrameMetadata& metadata) noexcept;

  // Synonym used by producers that model the operation as a write.
  [[nodiscard]] bool write(const void* source, std::size_t bytes_used,
                           const FrameMetadata& metadata) noexcept;

  // Idempotent explicit release.  The destructor performs the same operation
  // when the caller does not release explicitly.
  void release() noexcept;

private:
  friend class FramePool;

  FrameLease(std::shared_ptr<FramePoolState> state,
             std::size_t slot_index) noexcept;

  std::shared_ptr<FramePoolState> state_{};
  std::size_t slot_index_{0U};
  bool active_{false};
};

// Fixed-capacity pool of byte slots.  Slot storage is allocated once during
// construction and each slot address remains stable for the pool lifetime.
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

}  // namespace camcore::detail
