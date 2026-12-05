#pragma once

#include "media/gstreamer_h264_writer.hpp"

#include <nlohmann/json.hpp>

#include <cstddef>
#include <string_view>

namespace camcore::detail {

struct H264RecordCliResult final {
  nlohmann::json report;
  int exit_code{5};
};

// Production command entry.  It owns the capture session and the two worker
// threads for the duration of one recording, then returns a schema-v1 JSON
// report and a stable process exit code.
[[nodiscard]] H264RecordCliResult record_h264_report(
    std::string_view device_path,
    std::string_view output_path,
    std::size_t requested_frames);

}  // namespace camcore::detail
