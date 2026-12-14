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

// 录制命令入口。每次录制期间，由该函数管理采集会话和两个工作线程。
// 录制结束后，返回符合第 1 版格式的 JSON 报告，
// 以及含义固定的进程退出码。
[[nodiscard]] H264RecordCliResult record_h264_report(
    std::string_view device_path,
    std::string_view output_path,
    std::size_t requested_frames);

}  // 命名空间 camcore::detail
