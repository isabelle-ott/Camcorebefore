#include "probe_result.hpp"

#include <nlohmann/json.hpp>

namespace camcore :: detail {
    nlohmann::json probe_result_to_json(const ProbeResult& result) {
        if (result.recheck_after.has_value()) {
            return {
                {"status", std::string(probe_status_name(result.status))},//这里为什么要加上std::string，不能够直接协商probe——status吗
                {"summary", result.summary},
                {"evidence", result.evidence},
                {"reason", result.reason},
                {"recheck_after", *result.recheck_after}
            };
        }
        return {
            {"status", std::string(probe_status_name(result.status))},
            {"summary", result.summary},
            {"evidence", result.evidence},
            {"reason", result.reason}
        };
    }
}
