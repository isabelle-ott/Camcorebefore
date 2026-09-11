#include "unique_fd.hpp"

#include <cerrno>
#include <unistd.h>
#include <utility>

namespace {

int default_close(const int fd) noexcept {
    return ::close(fd);
}

void ignore_cleanup_failure(const int, const int) noexcept {}

} // namespace

namespace camcore::detail {

UniqueFd::UniqueFd() noexcept
    : close_function_{&default_close},
      failure_sink_{&ignore_cleanup_failure} {}

UniqueFd::UniqueFd(const int fd) noexcept
    : fd_{fd},
      close_function_{&default_close},
      failure_sink_{&ignore_cleanup_failure} {}

UniqueFd::UniqueFd(
    const int fd,
    const CloseFunction close_function,
    const CleanupFailureSink failure_sink
) noexcept
    : fd_{fd},
      close_function_{
          close_function != nullptr ? close_function : &default_close
      },
      failure_sink_{
          failure_sink != nullptr ? failure_sink : &ignore_cleanup_failure
      } {}

UniqueFd::~UniqueFd() noexcept {
    (void)close_owned_fd();
}

UniqueFd::UniqueFd(UniqueFd&& other) noexcept
    : fd_{std::exchange(other.fd_, -1)},
      close_function_{other.close_function_},
      failure_sink_{other.failure_sink_} {}

int UniqueFd::get() const noexcept {
    return fd_;
}

bool UniqueFd::valid() const noexcept {
    return fd_ >= 0;
}

UniqueFd& UniqueFd::operator=(UniqueFd&& other) noexcept {
    if (this != &other) {
        (void)close_owned_fd();
        fd_ = std::exchange(other.fd_, -1);
        close_function_ = other.close_function_;
        failure_sink_ = other.failure_sink_;
    }

    return *this;
}

int UniqueFd::release() noexcept {
    return std::exchange(fd_, -1);
}

void UniqueFd::reset(const int new_fd) noexcept {
    if (fd_ == new_fd) {
        return;
    }

    (void)close_owned_fd();
    fd_ = new_fd;
}

std::optional<int> UniqueFd::close_with_error() noexcept {
    return close_owned_fd();
}

std::optional<int> UniqueFd::close_owned_fd() noexcept {
    if (fd_ < 0) {
        return std::nullopt;
    }

    const int owned_fd = std::exchange(fd_, -1);
    if (close_function_(owned_fd) != 0) {
        const int error_number = errno;
        failure_sink_(owned_fd, error_number);
        return error_number;
    }
    return std::nullopt;
}

} // namespace camcore::detail
