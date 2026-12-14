#pragma once

#include "probe_result.hpp"
#include "platform/process_runner.hpp"

#include <string>

namespace camcore::detail {

struct MppObservation final {
    const bool device_accessible;
    const bool library_available;
    const bool sample_executed;
    const bool sample_succeeded;
    const bool fixture_available;
    const std::string sample_output_hash;
    // 单独记录超时，避免将其误判为示例程序的一般错误。
    const bool timed_out = false;
    // 单独标记输出超限，供判断函数识别。
    const bool output_limit_exceeded = false;
};

struct MppAvailabilityObservation final {
    const bool device_accessible;
    const bool library_available;
    const bool fixture_available;
};

using MppCommandRunner = ProcessRunner;
using MppAvailabilityReader = MppAvailabilityObservation (*)();

[[nodiscard]] ProbeResult decide_mpp_probe(
    const MppObservation& observation
);

[[nodiscard]] ProbeResult collect_mpp_probe(
    MppCommandRunner runner,
    MppAvailabilityReader availability_reader
);

[[nodiscard]] ProbeResult collect_mpp_probe(MppCommandRunner runner);
[[nodiscard]] ProbeResult collect_mpp_probe();

// 公开示例程序的命令，便于测试核对其内容是否保持不变。
[[nodiscard]] CommandSpec mpp_sample_command();

} // 命名空间 camcore::detail
