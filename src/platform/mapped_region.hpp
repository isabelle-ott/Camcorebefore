#pragma once

#include <cstddef>
#include <optional>

namespace camcore::detail {

class MappedRegion {
public:
  using UnmapFunction = int (*)(void *address, std::size_t length) noexcept;

  using CleanupFailureSink = void (*)(void *, std::size_t, int) noexcept;
  MappedRegion() noexcept;
  MappedRegion(void *address, std::size_t length) noexcept;
  ~MappedRegion() noexcept;

  MappedRegion(const MappedRegion &) = delete;
  MappedRegion &operator=(const MappedRegion &) = delete;
  MappedRegion(MappedRegion &&other) noexcept;
  MappedRegion &operator=(MappedRegion &&other) noexcept;

  [[nodiscard]] void *data() const noexcept;
  [[nodiscard]] std::size_t size() const noexcept;
  [[nodiscard]] bool valid() const noexcept;
  void reset() noexcept;
  // Explicit cleanup path that reports munmap errno while still dropping ownership.
  [[nodiscard]] std::optional<int> unmap_with_error() noexcept;

  MappedRegion(void *address, std::size_t length, UnmapFunction unmap_function,
               CleanupFailureSink failure_sink = nullptr) noexcept;

private:
  void *address_{nullptr};
  std::size_t length_{0};
  UnmapFunction unmap_function_{nullptr};
  CleanupFailureSink failure_sink_{nullptr};
};

} // namespace camcore::detail
