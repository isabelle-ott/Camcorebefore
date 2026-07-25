#pragma once

#include "doctor_status.hpp"
#include <nlohmann/json_fwd.hpp>

#include <optional>
#include <string>
#include <vector>

namespace camcore :: detail {
    struct ProbeResult final {
        const ProbeStatus status;
        const std::string summary;
        const std::vector<std::string> evidence;
        const std::string reason;
        const std::optional<std::string> recheck_after = std::nullopt;//之后了解一下这是什么数据类型
    };

    [[nodiscard]] nlohmann::json probe_result_to_json(
        const ProbeResult& result
    );
};

//不可变性：所有字段都是const,结果有自己的字符串和数组，不保存collector缓冲区的应用