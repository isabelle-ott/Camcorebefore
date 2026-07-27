#include "probe_result.hpp"
#include "camcore/doctor.hpp"

#include "camcore/version.hpp"
#include "doctor_status.hpp"

#include <nlohmann/json.hpp>

#include "camera_probe.hpp"
#include "cpu_probe.hpp"
#include "gstreamer_probe.hpp"
#include "kernel_probe.hpp"
#include "mpp_probe.hpp"
#include "os_release.hpp"

namespace {
    const camcore::detail::CameraTarget k_astra_pro_target{
        "2bc5",
        "0501",
        "Astra Pro HD Camera: Astra Pro "
    };
}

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
    const auto os = detail::collect_os_probe();
    const auto kernel = detail::collect_kernel_probe();
    const auto cpu = detail::collect_cpu_information();
    const auto camera = detail::collect_camera_probe(k_astra_pro_target);
    const auto gstreamer = detail::collect_gstreamer_probe();
    const auto mpp = detail::collect_mpp_probe();

    const nlohmann::json report = {
        {"schema_version", 1},
        {"camcore_version", std::string(version())},
        {"probes", {
            {"os", detail::probe_result_to_json(os)},
            {"kernel", detail::probe_result_to_json(kernel)},
            {"cpu", detail::probe_result_to_json(cpu)},
            {"camera", detail::probe_result_to_json(camera)},
            {"gstreamer", detail::probe_result_to_json(gstreamer)},
            {"mpp", detail::probe_result_to_json(mpp)}
        }}
    };

    return report.dump();
    }
} // namespace camcore
