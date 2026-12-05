#pragma once

#include <nlohmann/json.hpp>

#include <string_view>
#include "capture/v4l2_probe.hpp"

namespace camcore::detail {

struct V4l2ProbeCliResult final {
    nlohmann::json report;
    int exit_code;
};

[[nodiscard]] V4l2ProbeCliResult probe_v4l2_device_report(
    std::string_view device_path
);

[[nodiscard]] V4l2ProbeCliResult probe_v4l2_device_report(
    std::string_view device_path,
    const V4l2Syscalls& syscalls
);

} // namespace camcore::detail
