#pragma once

#include "probe_result.hpp"

#include <string>
#include <string_view>

namespace camcore::detail {

    // 采集函数从系统读取的处理器信息快照。
    // 判断和解析函数只使用快照中的值，不读取 /proc 或设备树，也不直接发起系统调用。
    struct CpuObservation final {
        const bool success;
        const std::string cpuinfo;
        const std::string architecture;
        const std::string device_tree_model;
        const int error_number;
    };

    [[nodiscard]] ProbeResult parse_cpu_information(
        std::string_view cpu_info,
        std::string_view architecture_info,
        std::string_view device_tree_model
    );

    using CpuInfoReader = CpuObservation (*)();

    [[nodiscard]] ProbeResult collect_cpu_information(CpuInfoReader reader);
    [[nodiscard]] ProbeResult collect_cpu_information();

};
