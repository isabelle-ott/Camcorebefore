#include "mapped_region.hpp"

#include <cstddef>
#include <sys/mman.h>

#include <utility>

#include <cerrno>

namespace {

int default_unmap(void *const address, const std::size_t length) noexcept {
  return ::munmap(address, length);
}

void ignore_cleanup_failure(void *, std::size_t, int) noexcept {}

} // namespace

namespace camcore::detail {

MappedRegion::MappedRegion() noexcept = default;

MappedRegion::MappedRegion(void *const address,
                           const std::size_t length) noexcept
    : MappedRegion{address, length, &default_unmap, nullptr} {}

MappedRegion::MappedRegion(void *const address, const std::size_t length,
                           const UnmapFunction unmap_function,
                           const CleanupFailureSink failure_sink) noexcept {
  if (address != nullptr && address != MAP_FAILED && length != 0U) {
    address_ = address;
    length_ = length;
    unmap_function_ =
        unmap_function != nullptr ? unmap_function : &default_unmap;
    failure_sink_ =
        failure_sink != nullptr ? failure_sink : &ignore_cleanup_failure;
  }
}

MappedRegion::~MappedRegion() noexcept { reset(); }

void *MappedRegion::data() const noexcept { return address_; }

std::size_t MappedRegion::size() const noexcept { return length_; }

bool MappedRegion::valid() const noexcept {
  return address_ != nullptr && length_ != 0U;
}

void MappedRegion::reset() noexcept {
  (void)unmap_with_error();
}

std::optional<int> MappedRegion::unmap_with_error() noexcept {
  if (!valid()) {
    return std::nullopt;
  }

  void *const old_address = std::exchange(address_, nullptr);
  const std::size_t old_length = std::exchange(length_, 0U);
  const UnmapFunction old_unmap_function =
      std::exchange(unmap_function_, nullptr);
  const CleanupFailureSink old_failure_sink =
      std::exchange(failure_sink_, nullptr);

  const int result = old_unmap_function(old_address, old_length);

  if (result != 0) {
    const int error_number = errno;
    old_failure_sink(old_address, old_length, error_number);
    return error_number;
  }
  return std::nullopt;
}

MappedRegion::MappedRegion(MappedRegion &&other) noexcept
    : address_{std::exchange(other.address_, nullptr)}, length_{std::exchange(
                                                            other.length_, 0U)},
      unmap_function_{std::exchange(other.unmap_function_, nullptr)},
      failure_sink_{std::exchange(other.failure_sink_, nullptr)} {}

MappedRegion &MappedRegion::operator=(MappedRegion &&other) noexcept {
  if (this != &other) {
    reset();

    address_ = std::exchange(other.address_, nullptr);
    length_ = std::exchange(other.length_, 0U);
    unmap_function_ = std::exchange(other.unmap_function_, nullptr);
    failure_sink_ = std::exchange(other.failure_sink_, nullptr);
  }

  return *this;
}

} // namespace camcore::detail
