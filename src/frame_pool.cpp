#include "frame_pool.hpp"

#include <algorithm>
#include <cstring>
#include <limits>
#include <mutex>
#include <utility>
#include <vector>

namespace camcore::detail {

namespace {

struct FrameSlot final {
  explicit FrameSlot(const std::size_t capacity) : storage(capacity) {}

  std::vector<std::uint8_t> storage;
  FrameMetadata metadata{};
  std::size_t size{0U};
  bool in_use{false};
};

}  // namespace

struct FramePoolState final {
  explicit FramePoolState(const std::size_t slot_count,
                          const std::size_t slot_capacity)
      : slot_capacity(slot_capacity) {
    slots.reserve(slot_count);
    for (std::size_t index = 0U; index < slot_count; ++index) {
      slots.push_back(std::make_unique<FrameSlot>(slot_capacity));
    }
  }

  mutable std::mutex mutex;
  std::vector<std::unique_ptr<FrameSlot>> slots;
  std::size_t slot_capacity{0U};
};

namespace {

const FrameMetadata& empty_metadata() noexcept {
  static const FrameMetadata empty{};
  return empty;
}

FrameSlot* slot_for(const std::shared_ptr<FramePoolState>& state,
                    const std::size_t index) noexcept {
  if (state == nullptr || index >= state->slots.size() ||
      state->slots[index] == nullptr) {
    return nullptr;
  }
  return state->slots[index].get();
}

}  // namespace

FrameLease::FrameLease(std::shared_ptr<FramePoolState> state,
                       const std::size_t slot_index) noexcept
    : state_(std::move(state)), slot_index_(slot_index), active_(true) {}

FrameLease::~FrameLease() noexcept { release(); }

FrameLease::FrameLease(FrameLease&& other) noexcept
    : state_(std::move(other.state_)),
      slot_index_(other.slot_index_),
      active_(std::exchange(other.active_, false)) {}

FrameLease& FrameLease::operator=(FrameLease&& other) noexcept {
  if (this != &other) {
    release();
    state_ = std::move(other.state_);
    slot_index_ = other.slot_index_;
    active_ = std::exchange(other.active_, false);
  }
  return *this;
}

bool FrameLease::valid() const noexcept {
  return active_ && slot_for(state_, slot_index_) != nullptr;
}

std::uint8_t* FrameLease::data() noexcept {
  FrameSlot* const slot = slot_for(state_, slot_index_);
  return valid() && slot != nullptr && !slot->storage.empty()
             ? slot->storage.data()
             : nullptr;
}

const std::uint8_t* FrameLease::data() const noexcept {
  const FrameSlot* const slot = slot_for(state_, slot_index_);
  return valid() && slot != nullptr && !slot->storage.empty()
             ? slot->storage.data()
             : nullptr;
}

std::size_t FrameLease::capacity() const noexcept {
  const FrameSlot* const slot = slot_for(state_, slot_index_);
  return valid() && slot != nullptr ? slot->storage.size() : 0U;
}

std::size_t FrameLease::size() const noexcept {
  const FrameSlot* const slot = slot_for(state_, slot_index_);
  return valid() && slot != nullptr ? slot->size : 0U;
}

const FrameMetadata& FrameLease::metadata() const noexcept {
  const FrameSlot* const slot = slot_for(state_, slot_index_);
  return valid() && slot != nullptr ? slot->metadata : empty_metadata();
}

bool FrameLease::copy_from(const void* const source,
                           const std::size_t bytes_used,
                           const FrameMetadata& frame_metadata) noexcept {
  FrameSlot* const slot = slot_for(state_, slot_index_);
  if (!valid() || slot == nullptr || bytes_used > slot->storage.size() ||
      (bytes_used != 0U && source == nullptr) ||
      frame_metadata.bytes_used != bytes_used) {
    return false;
  }

  // A lease is the sole owner of its slot.  The pool mutex is still taken so
  // diagnostic calls such as available_count() cannot observe a half-written
  // metadata/size pair while a producer copies a frame.
  std::lock_guard<std::mutex> lock{state_->mutex};
  if (!active_ || !slot->in_use) {
    return false;
  }
  if (bytes_used != 0U) {
    std::memcpy(slot->storage.data(), source, bytes_used);
  }
  slot->metadata = frame_metadata;
  slot->size = bytes_used;
  return true;
}

bool FrameLease::write(const void* const source, const std::size_t bytes_used,
                       const FrameMetadata& frame_metadata) noexcept {
  return copy_from(source, bytes_used, frame_metadata);
}

void FrameLease::release() noexcept {
  if (!active_) {
    return;
  }

  const std::shared_ptr<FramePoolState> state = state_;
  if (state != nullptr) {
    std::lock_guard<std::mutex> lock{state->mutex};
    FrameSlot* const slot = slot_for(state, slot_index_);
    if (slot != nullptr && slot->in_use) {
      slot->in_use = false;
      slot->size = 0U;
      slot->metadata = FrameMetadata{};
    }
  }
  active_ = false;
  state_.reset();
}

FramePool::FramePool(const std::size_t slot_count,
                     const std::size_t slot_capacity)
    : state_(std::make_shared<FramePoolState>(slot_count, slot_capacity)) {}

std::optional<FrameLease> FramePool::try_acquire() noexcept {
  if (state_ == nullptr) {
    return std::nullopt;
  }

  std::lock_guard<std::mutex> lock{state_->mutex};
  for (std::size_t index = 0U; index < state_->slots.size(); ++index) {
    FrameSlot& slot = *state_->slots[index];
    if (!slot.in_use) {
      slot.in_use = true;
      slot.size = 0U;
      slot.metadata = FrameMetadata{};
      FrameLease lease{state_, index};
      return std::optional<FrameLease>{std::move(lease)};
    }
  }
  return std::nullopt;
}

std::size_t FramePool::slot_count() const noexcept {
  return state_ == nullptr ? 0U : state_->slots.size();
}

std::size_t FramePool::slot_capacity() const noexcept {
  return state_ == nullptr ? 0U : state_->slot_capacity;
}

std::size_t FramePool::available_count() const noexcept {
  if (state_ == nullptr) {
    return 0U;
  }
  std::lock_guard<std::mutex> lock{state_->mutex};
  std::size_t available = 0U;
  for (const auto& slot : state_->slots) {
    if (!slot->in_use) {
      ++available;
    }
  }
  return available;
}

std::size_t FramePool::in_use_count() const noexcept {
  if (state_ == nullptr) {
    return 0U;
  }
  std::lock_guard<std::mutex> lock{state_->mutex};
  std::size_t in_use = 0U;
  for (const auto& slot : state_->slots) {
    if (slot->in_use) {
      ++in_use;
    }
  }
  return in_use;
}

}  // namespace camcore::detail
