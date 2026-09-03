#pragma once

#include "unique_fd.hpp"
#include "v4l2_syscalls.hpp"

#include <optional>
#include <string>
#include <string_view>
#include "unique_fd.hpp"

namespace camcore::detail {

struct SystemError final {
  const std::string code;
  const std::string stage;
  const std::string operation;
  const std::string resource;
  const std::optional<int> error_number;
};

struct V4l2OpenResult final {
    std::optional<SystemError> error;
    std::optional<UniqueFd> fd;
};

[[nodiscard]] V4l2OpenResult open_v4l2_device(std::string_view device_path,
                                              const V4l2Syscalls &syscalls);

} // namespace camcore::detail
