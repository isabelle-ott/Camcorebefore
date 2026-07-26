#pragma once

#include "probe_result.hpp"

#include <string_view>

namespace camcore::detail {

    [[nodiscard]] ProbeResult parse_cpu_information(
        std::string_view cpu_info,
        std::string_view architecture_info,
        std::string_view device_tree_model
    );

    using CpuInfoReader = ProbeResult (*)();

    [[nodiscard]] ProbeResult collect_cpu_information(CpuInfoReader reader);
    [[nodiscard]] ProbeResult collect_cpu_information();

};