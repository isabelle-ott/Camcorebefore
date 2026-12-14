#pragma once

#include "probe_result.hpp"
#include "platform/process_runner.hpp"

#include <string>
#include <vector>

namespace camcore::detail {

struct GstreamerObservation final {
    const bool version_command_succeeded;
    const std::string version;
    const std::vector<std::string> available_elements;
    const bool dependency_missing;
    const bool timed_out;
    // 命令输出达到字节上限时单独标记，避免误判为缺少依赖。
    const bool output_limit_exceeded = false;
};

using GstreamerCommandRunner = ProcessRunner;

[[nodiscard]] ProbeResult decide_gstreamer_probe(
    const GstreamerObservation& observation
);

[[nodiscard]] ProbeResult collect_gstreamer_probe(
    GstreamerCommandRunner runner
);

[[nodiscard]] ProbeResult collect_gstreamer_probe();

// 公开固定的命令参数列表，供测试和诊断逐项核对。
[[nodiscard]] CommandSpec gstreamer_version_command();
[[nodiscard]] CommandSpec gstreamer_elements_command();

} // 命名空间 camcore::detail
