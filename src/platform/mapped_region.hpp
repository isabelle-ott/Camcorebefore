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
  // 显式解除内存映射。即使 munmap 失败也放弃所有权，并返回系统错误号。
  [[nodiscard]] std::optional<int> unmap_with_error() noexcept;

  MappedRegion(void *address, std::size_t length, UnmapFunction unmap_function,
               CleanupFailureSink failure_sink = nullptr) noexcept;

private:
  void *address_{nullptr};
  std::size_t length_{0};
  UnmapFunction unmap_function_{nullptr};
  CleanupFailureSink failure_sink_{nullptr};
};

} // 命名空间 camcore::detail
