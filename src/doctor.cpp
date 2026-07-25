#include "camcore/doctor.hpp"

#include "camcore/version.hpp"
#include "doctor_status.hpp"

#include <nlohmann/json.hpp>

namespace camcore {

namespace detail {

ProbeStatus classify_probe_conclusion(const ProbeConclusion conclusion) noexcept {
    switch (conclusion) {
    case ProbeConclusion::success_conditions_met:
        return ProbeStatus::verified;
    case ProbeConclusion::current_environment_unsupported:
        return ProbeStatus::unsupported;
    case ProbeConclusion::not_probed:
    case ProbeConclusion::insufficient_evidence:
    case ProbeConclusion::conflicting_evidence:
    case ProbeConclusion::probe_failed:
    case ProbeConclusion::dependency_missing:
    case ProbeConclusion::permission_denied:
    case ProbeConclusion::timed_out:
    case ProbeConclusion::historical_success_only:
    case ProbeConclusion::plausible_filename_only:
        return ProbeStatus::unknown;
    }

    return ProbeStatus::unknown;
}

std::string_view probe_status_name(const ProbeStatus status) noexcept {
    switch (status) {
    case ProbeStatus::verified:
        return "verified";
    case ProbeStatus::unsupported:
        return "unsupported";
    case ProbeStatus::unknown:
        return "unknown";
    }

    return "unknown";
}

} // namespace detail

std::string doctor_report_json() {
    const detail::ProbeStatus initial_status = detail::classify_probe_conclusion(
        detail::ProbeConclusion::not_probed
    );
    const nlohmann::json unknown_probe = {
        {"status", std::string(detail::probe_status_name(initial_status))},
        {"summary", "probe not completed"},
        {"evidence", nlohmann::json::array()},
        {"reason", "not_implemented"}
    };

    const nlohmann::json report = {
        {"schema_version", 1},
        {"camcore_version", std::string(version())},
        {"probes", {
            {"os", unknown_probe},
            {"kernel", unknown_probe},
            {"cpu", unknown_probe},
            {"camera", unknown_probe},
            {"gstreamer", unknown_probe},
            {"mpp", unknown_probe}
        }}
    };

    return report.dump();//作用是把 JSON 对象转换成字符串
}

} // namespace camcore
