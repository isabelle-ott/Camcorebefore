#include "v4l2_probe.hpp"

#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <utility>

namespace camcore::detail {

V4l2OpenResult open_v4l2_device(std::string_view device_path,
                                const V4l2Syscalls &syscalls) {

  constexpr std::string_view direct_device_prefix{"/dev/video"};

  const bool has_direct_device_prefix =
      device_path.compare(0, direct_device_prefix.size(),
                          direct_device_prefix) == 0;

  const bool has_device_suffix =
      device_path.size() > direct_device_prefix.size();

  if (!has_direct_device_prefix || !has_device_suffix) {

    return {
        SystemError{
            "invalid_device_path",
            "path",
            "validate_path",
            std::string{device_path},
            std::nullopt,
        },
        std::nullopt,
    };
  }

  const std::string path{device_path};

  struct stat path_status{};
  if (syscalls.lstat_path(path.c_str(), &path_status) != 0) {
    const int error_number = errno;
    return {
        SystemError{
            "invalid_device_path",
            "path",
            "lstat",
            path,
            error_number,
        },
        std::nullopt,
    };
  }

  if (!S_ISCHR(path_status.st_mode)) {
    return {
        SystemError{
            "invalid_device_path",
            "path",
            "validate_device_type",
            path,
            std::nullopt,
        },
        std::nullopt,
    };
  }

  constexpr int open_flags = O_RDWR | O_NONBLOCK | O_CLOEXEC;

  const int raw_fd = syscalls.open_device(path.c_str(), open_flags);

  if (raw_fd < 0) {
    const int error_number = errno;
    return {
        SystemError{
            "device_open_failed",
            "open",
            "open",
            path,
            error_number,
        },
        std::nullopt,
    };
  }

  UniqueFd owned_fd{raw_fd, syscalls.close_fd};

  struct stat opened_status{};
  if (syscalls.fstat_fd(owned_fd.get(), &opened_status) != 0) {
    const int error_number = errno;
    return {
        SystemError{
            "invalid_device_path",
            "path",
            "fstat",
            path,
            error_number,
        },
        std::nullopt,
    };
  }

  if (!S_ISCHR(opened_status.st_mode)) {
    return {
        SystemError{
            "invalid_device_path",
            "path",
            "validate_opened_device_type",
            path,
            std::nullopt,
        },
        std::nullopt,
    };
  }

  return {
      std::nullopt,
      std::move(owned_fd),
  };
}

} // namespace camcore::detail
