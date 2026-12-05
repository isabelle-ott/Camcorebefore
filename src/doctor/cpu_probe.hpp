#pragma once

#include "probe_result.hpp"

#include <string>
#include <string_view>

namespace camcore::detail {

    // collector 从系统边界取得的一次 CPU 元数据快照。
    // decision/parser 只消费这些值，不直接访问 /proc、syscall 或设备树。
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
