#include "gstreamer_probe.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cctype>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using camcore::detail::CommandResult;
using camcore::detail::CommandSpec;
using camcore::detail::GstreamerObservation;
using camcore::detail::ProcessOutcome;

constexpr std::chrono::milliseconds k_command_timeout{2000};
constexpr std::size_t k_command_output_limit = 64U * 1024U;

constexpr std::array<std::string_view, 5> k_required_elements{
    "v4l2src",
    "jpegparse",
    "jpegdec",
    "appsrc",
    "appsink"
};

bool is_element_character(const char character) noexcept {
    const unsigned char value = static_cast<unsigned char>(character);
    return std::isalnum(value) != 0 || character == '_' || character == '-';
}

bool is_element_token(const std::string& token) noexcept {
    if (token.empty()) {
        return false;
    }
    return std::all_of(
        token.begin(),
        token.end(),
        [](const char character) { return is_element_character(character); }
    );
}

bool contains_element(
    const std::string& text,
    const std::string_view element
) {
    std::size_t offset = 0U;
    while ((offset = text.find(element, offset)) != std::string::npos) {
        const bool starts_token =
            offset == 0U || !is_element_character(text.at(offset - 1U));
        const std::size_t end = offset + element.size();
        const bool ends_token =
            end == text.size() || !is_element_character(text.at(end));
        if (starts_token && ends_token) {
            return true;
        }
        offset = end;
    }
    return false;
}

std::string command_output(const CommandResult& result) {
    std::string output = result.stdout_text;
    if (!result.stderr_text.empty()) {
        if (!output.empty()) {
            output.push_back('\n');
        }
        output += result.stderr_text;
    }
    return output;
}

std::vector<std::string> parse_element_inventory(
    const std::string& inventory_output
) {
    std::vector<std::string> available;
    std::istringstream lines{inventory_output};
    std::string line;

    const auto append_unique = [&available](const std::string& value) {
        if (value.empty()) {
            return;
        }
        if (std::find(available.begin(), available.end(), value) == available.end()) {
            available.push_back(value);
        }
    };

    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        std::istringstream tokens{line};
        std::string first;
        std::string second;
        if (!(tokens >> first)) {
            continue;
        }

        if (first == "Element:") {
            if (tokens >> second) {
                append_unique(second);
            }
            continue;
        }

        // Test helpers may emit one element name per line. Real gst-inspect
        // output uses the explicit "Element:" field handled above.
        if (!(tokens >> second) && is_element_token(first)) {
            append_unique(first);
        }
    }

    // Keep the parser tolerant of compact inventory formats while preserving
    // every required name found in the command output. This scan must also
    // run when an unrelated one-token line was already collected above.
    for (const std::string_view element : k_required_elements) {
        if (contains_element(inventory_output, element)) {
            append_unique(std::string{element});
        }
    }

    return available;
}

bool command_timed_out(const CommandResult& result) noexcept {
    return result.outcome == ProcessOutcome::timed_out;
}

bool command_succeeded(const CommandResult& result) noexcept {
    return result.outcome == ProcessOutcome::exited && result.exit_code == 0;
}

} // namespace

namespace camcore::detail {

CommandSpec gstreamer_version_command() {
    return {
        {"gst-launch-1.0", "--version"},
        k_command_timeout,
        k_command_output_limit
    };
}

CommandSpec gstreamer_elements_command() {
    return {
        {
            "gst-inspect-1.0",
            "v4l2src",
            "jpegparse",
            "jpegdec",
            "appsrc",
            "appsink"
        },
        k_command_timeout,
        k_command_output_limit
    };
}

ProbeResult decide_gstreamer_probe(
    const GstreamerObservation& observation
) {
    if (observation.timed_out) {
        return {
            ProbeStatus::unknown,
            "gstreamer probe timed out",
            {},
            "gstreamer_probe_timed_out"
        };
    }

    if (observation.output_limit_exceeded) {
        return {
            ProbeStatus::unknown,
            "gstreamer probe output limit exceeded",
            {},
            "gstreamer_probe_output_limit_exceeded"
        };
    }

    if (observation.dependency_missing ||
        !observation.version_command_succeeded ||
        observation.version.empty()) {
        return {
            ProbeStatus::unknown,
            "gstreamer dependency is unavailable",
            {},
            "gstreamer_dependency_missing"
        };
    }

    std::vector<std::string> missing;
    for (const std::string_view element : k_required_elements) {
        const bool present = std::any_of(
            observation.available_elements.begin(),
            observation.available_elements.end(),
            [element](const std::string& available) {
                return available == element;
            }
        );
        if (!present) {
            missing.emplace_back(element);
        }
    }

    if (!missing.empty()) {
        std::vector<std::string> evidence;
        evidence.reserve(missing.size());
        for (const std::string& element : missing) {
            evidence.push_back(std::string{"missing="} + element);
        }
        return {
            ProbeStatus::unknown,
            "gstreamer elements are missing",
            std::move(evidence),
            "gstreamer_elements_missing"
        };
    }

    std::vector<std::string> evidence;
    evidence.reserve(k_required_elements.size() + 1U);
    evidence.push_back(std::string{"version="} + observation.version);
    for (const std::string_view element : k_required_elements) {
        evidence.push_back(std::string{"element="} + std::string{element});
    }

    return {
        ProbeStatus::verified,
        "gstreamer version and required elements verified",
        std::move(evidence),
        "gstreamer_verified"
    };
}

ProbeResult collect_gstreamer_probe(const GstreamerCommandRunner runner) {
    if (runner == nullptr) {
        return decide_gstreamer_probe({false, {}, {}, true, false});
    }

    const CommandResult version_result = runner(gstreamer_version_command());
    const CommandResult elements_result = runner(gstreamer_elements_command());

    const bool timed_out =
        command_timed_out(version_result) || command_timed_out(elements_result);

    const std::string version = command_output(version_result);
    // stderr may mention a missing element in a diagnostic message. Prefer
    // stdout, and only use stderr when a successful helper emitted no stdout.
    std::string inventory = elements_result.stdout_text;
    if (inventory.empty() && command_succeeded(elements_result)) {
        inventory = elements_result.stderr_text;
    }
    const std::vector<std::string> available_elements =
        parse_element_inventory(inventory);
    const bool all_required_elements_present = std::all_of(
        k_required_elements.begin(),
        k_required_elements.end(),
        [&available_elements](const std::string_view required) {
            return std::find_if(
                available_elements.begin(),
                available_elements.end(),
                [required](const std::string& available) {
                    return available == required;
                }
            ) != available_elements.end();
        }
    );
    const bool version_dependency_missing =
        !command_succeeded(version_result) && !command_timed_out(version_result);
    const bool inventory_dependency_missing =
        elements_result.outcome == ProcessOutcome::launch_failed ||
        elements_result.outcome == ProcessOutcome::output_limit_exceeded ||
        (elements_result.outcome == ProcessOutcome::exited &&
         elements_result.exit_code != 0 &&
         (available_elements.empty() || all_required_elements_present));
    const bool output_limit_exceeded =
        version_result.outcome == ProcessOutcome::output_limit_exceeded ||
        elements_result.outcome == ProcessOutcome::output_limit_exceeded;
    return decide_gstreamer_probe({
        command_succeeded(version_result) && !version.empty(),
        version,
        available_elements,
        version_dependency_missing || inventory_dependency_missing,
        timed_out,
        output_limit_exceeded
    });
}

ProbeResult collect_gstreamer_probe() {
    return collect_gstreamer_probe(run_command);
}

} // namespace camcore::detail
