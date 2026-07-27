#include "mpp_probe.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <sstream>
#include <string>
#include <unistd.h>
#include <utility>
#include <vector>

namespace {

using camcore::detail::CommandResult;
using camcore::detail::CommandSpec;
using camcore::detail::MppAvailabilityObservation;
using camcore::detail::MppObservation;
using camcore::detail::ProcessOutcome;
using camcore::detail::ProbeResult;

constexpr char k_mpp_device[] = "/dev/mpp_service";
constexpr char k_mpp_fixture[] =
    "/usr/share/camcore/fixtures/nv12_640x480.yuv";
constexpr char k_mpp_sample[] = "/usr/local/libexec/camcore/mpp_sample";
constexpr std::chrono::milliseconds k_sample_timeout{5000};
constexpr std::size_t k_sample_output_limit = 256U * 1024U;

constexpr std::array<const char*, 4> k_mpp_libraries{
    "/usr/lib/librockchip_mpp.so",
    "/usr/lib/aarch64-linux-gnu/librockchip_mpp.so",
    "/usr/lib/arm-linux-gnueabihf/librockchip_mpp.so",
    "/usr/local/lib/librockchip_mpp.so"
};

MppAvailabilityObservation read_mpp_availability() {
    bool library_available = false;
    for (const char* library : k_mpp_libraries) {
        if (::access(library, R_OK) == 0) {
            library_available = true;
            break;
        }
    }

    return {
        ::access(k_mpp_device, R_OK | W_OK) == 0,
        library_available,
        ::access(k_mpp_fixture, R_OK) == 0
    };
}

std::string fnv1a_hash(const std::string& text) {
    std::uint64_t value = 14695981039346656037ULL;
    for (const unsigned char byte : text) {
        value ^= byte;
        value *= 1099511628211ULL;
    }

    std::ostringstream output;
    output << "fnv1a:" << std::hex << std::setfill('0') << std::setw(16) << value;
    return output.str();
}

ProbeResult dependency_missing_result() {
    return {
        camcore::detail::ProbeStatus::unknown,
        "mpp dependency is unavailable",
        {},
        "mpp_dependency_missing"
    };
}

} // namespace

namespace camcore::detail {

CommandSpec mpp_sample_command() {
    return {
        {k_mpp_sample, "--fixture", k_mpp_fixture},
        k_sample_timeout,
        k_sample_output_limit
    };
}

ProbeResult decide_mpp_probe(const MppObservation& observation) {
    if (!observation.fixture_available) {
        return {
            ProbeStatus::unknown,
            "fixed MPP fixture is not available",
            {},
            "pending_e2_fixture"
        };
    }

    if (!observation.device_accessible || !observation.library_available) {
        return dependency_missing_result();
    }

    if (observation.timed_out) {
        return {
            ProbeStatus::unknown,
            "MPP sample timed out",
            {},
            "mpp_sample_timed_out"
        };
    }

    if (observation.output_limit_exceeded) {
        return {
            ProbeStatus::unknown,
            "MPP sample output limit exceeded",
            {},
            "mpp_sample_output_limit_exceeded"
        };
    }

    if (!observation.sample_executed) {
        return {
            ProbeStatus::unknown,
            "MPP sample was not executed",
            {},
            "mpp_not_executed"
        };
    }

    if (!observation.sample_succeeded) {
        return {
            ProbeStatus::unknown,
            "MPP sample failed",
            {},
            "mpp_sample_failed"
        };
    }

    std::vector<std::string> evidence;
    if (!observation.sample_output_hash.empty()) {
        evidence.push_back(
            std::string{"sample_output_hash="} + observation.sample_output_hash
        );
    }

    return {
        ProbeStatus::verified,
        "MPP sample verified with the fixed fixture",
        std::move(evidence),
        "mpp_sample_verified"
    };
}

ProbeResult collect_mpp_probe(
    const MppCommandRunner runner,
    const MppAvailabilityReader availability_reader
) {
    if (availability_reader == nullptr) {
        return dependency_missing_result();
    }

    const MppAvailabilityObservation availability = availability_reader();

    if (!availability.fixture_available) {
        return decide_mpp_probe({
            availability.device_accessible,
            availability.library_available,
            false,
            false,
            false,
            {}
        });
    }

    if (!availability.device_accessible || !availability.library_available) {
        return dependency_missing_result();
    }

    if (runner == nullptr) {
        return dependency_missing_result();
    }

    const CommandResult sample_result = runner(mpp_sample_command());
    if (sample_result.outcome == ProcessOutcome::launch_failed) {
        return dependency_missing_result();
    }

    const bool timed_out = sample_result.outcome == ProcessOutcome::timed_out;
    const bool output_limit_exceeded =
        sample_result.outcome == ProcessOutcome::output_limit_exceeded;
    const bool sample_executed = sample_result.outcome != ProcessOutcome::launch_failed;
    const bool sample_succeeded =
        sample_result.outcome == ProcessOutcome::exited &&
        sample_result.exit_code == 0;
    const std::string output = sample_result.stdout_text + sample_result.stderr_text;

    return decide_mpp_probe({
        availability.device_accessible,
        availability.library_available,
        sample_executed,
        sample_succeeded,
        availability.fixture_available,
        fnv1a_hash(output),
        timed_out,
        output_limit_exceeded
    });
}

ProbeResult collect_mpp_probe(const MppCommandRunner runner) {
    return collect_mpp_probe(runner, read_mpp_availability);
}

ProbeResult collect_mpp_probe() {
    return collect_mpp_probe(run_command, read_mpp_availability);
}

} // namespace camcore::detail
