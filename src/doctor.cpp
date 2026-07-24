#include "camcore/doctor.hpp"

#include "camcore/version.hpp"

#include <nlohmann/json.hpp>

namespace camcore {

std::string doctor_report_json() {
    const nlohmann::json unknown_probe = {
        {"status", "unknown"}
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
