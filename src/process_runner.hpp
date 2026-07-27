#pragma once

#include <chrono>
#include <cstddef>
#include <string>
#include <vector>

namespace camcore::detail {

enum class ProcessOutcome {
    exited,
    launch_failed,
    timed_out,
    output_limit_exceeded
};

struct CommandSpec final {
    const std::vector<std::string> argv;
    const std::chrono::milliseconds timeout;
    const std::size_t output_limit;
};

struct CommandResult final {
    const ProcessOutcome outcome;
    const int exit_code;
    const std::string stdout_text;
    const std::string stderr_text;
};

using ProcessRunner = CommandResult (*)(const CommandSpec&);

// Executes one command from the runner's compiled-in allowlist.
[[nodiscard]] CommandResult run_command(const CommandSpec& spec);

// Descriptive alias for callers that prefer an execution-oriented name.
[[nodiscard]] CommandResult execute_command(const CommandSpec& spec);

} // namespace camcore::detail
