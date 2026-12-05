#pragma once

#include "probe_result.hpp"
#include "platform/process_runner.hpp"

#include <string>
#include <vector>

namespace camcore::detail {

struct GstreamerObservation final {
    const bool version_command_succeeded;
    const std::string version;
    const std::vector<std::string> available_elements;
    const bool dependency_missing;
    const bool timed_out;
    // Distinct from a missing dependency: the runner stopped at its byte cap.
    const bool output_limit_exceeded = false;
};

using GstreamerCommandRunner = ProcessRunner;

[[nodiscard]] ProbeResult decide_gstreamer_probe(
    const GstreamerObservation& observation
);

[[nodiscard]] ProbeResult collect_gstreamer_probe(
    GstreamerCommandRunner runner
);

[[nodiscard]] ProbeResult collect_gstreamer_probe();

// Exposed so tests and diagnostics can verify the exact fixed argv contract.
[[nodiscard]] CommandSpec gstreamer_version_command();
[[nodiscard]] CommandSpec gstreamer_elements_command();

} // namespace camcore::detail
