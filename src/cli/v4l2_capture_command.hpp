#pragma once

#include "capture/v4l2_capture.hpp"

#include <nlohmann/json.hpp>

#include <string_view>

namespace camcore::detail {

struct V4l2CaptureOneCliResult final {
    nlohmann::json report;
    int exit_code;
};

[[nodiscard]] V4l2CaptureOneCliResult capture_one_v4l2_frame_report(
    std::string_view device_path,
    std::string_view output_path
);

[[nodiscard]] V4l2CaptureOneCliResult capture_one_v4l2_frame_report(
    std::string_view device_path,
    std::string_view output_path,
    const V4l2Syscalls& syscalls
);

} // namespace camcore::detail
