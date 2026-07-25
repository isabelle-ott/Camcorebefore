#pragma once

#include <string_view>

namespace camcore::detail {

enum class ProbeStatus {
    verified,
    unsupported,
    unknown
};

enum class ProbeConclusion {
    success_conditions_met,          // 探测成功，满足预期条件
    current_environment_unsupported, // 当前环境不支持
    not_probed,                      // 尚未执行探测
    insufficient_evidence,           // 证据不足，无法判断
    conflicting_evidence,            // 证据相互冲突
    probe_failed,                    // 探测执行失败
    dependency_missing,              // 缺少必要依赖
    permission_denied,               // 权限不足
    timed_out,                       // 探测超时
    historical_success_only,         // 仅有历史成功记录
    plausible_filename_only          // 仅文件名看似相关，内容未经验证
};

[[nodiscard]] ProbeStatus classify_probe_conclusion(
    ProbeConclusion conclusion
) noexcept;

[[nodiscard]] std::string_view probe_status_name(ProbeStatus status) noexcept;

} // namespace camcore::detail
