#pragma once

#include "probe_result.hpp"
#include "platform/process_runner.hpp"

#include <string>

namespace camcore::detail {

struct MppObservation final {
    const bool device_accessible;
    const bool library_available;
    const bool sample_executed;
    const bool sample_succeeded;
    const bool fixture_available;
    const std::string sample_output_hash;
    // Kept separate so a timeout is not mistaken for a normal sample failure.
    const bool timed_out = false;
    // Kept separate so the runner's byte cap is visible to the decision.
    const bool output_limit_exceeded = false;
};

struct MppAvailabilityObservation final {
    const bool device_accessible;
    const bool library_available;
    const bool fixture_available;
};

using MppCommandRunner = ProcessRunner;
using MppAvailabilityReader = MppAvailabilityObservation (*)();

[[nodiscard]] ProbeResult decide_mpp_probe(
    const MppObservation& observation
);

[[nodiscard]] ProbeResult collect_mpp_probe(
    MppCommandRunner runner,
    MppAvailabilityReader availability_reader
);

[[nodiscard]] ProbeResult collect_mpp_probe(MppCommandRunner runner);
[[nodiscard]] ProbeResult collect_mpp_probe();

// Exposed so tests can assert that the sample command remains fixed.
[[nodiscard]] CommandSpec mpp_sample_command();

} // namespace camcore::detail
