#include "unique_fd.hpp"
#include <unistd.h>
#include <utility>

namespace camcore::detail {

UniqueFd::UniqueFd() noexcept = default;

UniqueFd::UniqueFd(const int fd) noexcept
    : fd_{fd} {}

UniqueFd::~UniqueFd() noexcept {
    if (fd_ >= 0) {
        (void)::close(fd_);
    }
}

UniqueFd::UniqueFd(UniqueFd&& other) noexcept
: fd_{std::exchange(other.fd_, -1)} {}

int UniqueFd::get() const noexcept {
    return fd_;
}

bool UniqueFd::valid() const noexcept {
    return fd_ >= 0;
}

} // namespace camcore::detail
