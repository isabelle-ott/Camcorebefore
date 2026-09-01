#include "mapped_region.hpp"

  #include <sys/mman.h>

  #include <utility>

  namespace camcore::detail {

  MappedRegion::MappedRegion() noexcept =
  default;

  MappedRegion::MappedRegion(
      void* const address,
      const std::size_t length
  ) noexcept {
      if (address != nullptr &&
          address != MAP_FAILED &&
          length != 0U) {
          address_ = address;
          length_ = length;
      }
  }

  MappedRegion::~MappedRegion() noexcept {
      reset();
  }

  void* MappedRegion::data() const noexcept {
      return address_;
  }

  std::size_t MappedRegion::size() const
  noexcept {
      return length_;
  }

  bool MappedRegion::valid() const noexcept {
      return address_ != nullptr && length_ !=
      0U;
  }

  void MappedRegion::reset() noexcept {
      if (!valid()) {
          return;
      }

      void* const old_address =
          std::exchange(address_, nullptr);
      const std::size_t old_length =
          std::exchange(length_, 0U);

      (void)::munmap(old_address, old_length);
  }

  } // namespace camcore::detail