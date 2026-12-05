#include <gtest/gtest.h>

#include "platform/process_runner.hpp"

#include <chrono>
#include <string>
#include <vector>

namespace {

using camcore::detail::CommandResult;
using camcore::detail::CommandSpec;
using camcore::detail::ProcessOutcome;

CommandSpec echo_spec() {
    return {{"/bin/echo", "camcore-runner-ok"},
            std::chrono::milliseconds{500},
            1024U};
}

} // namespace

TEST(ProcessRunnerTest, RejectsAnEmptyArgv) {
    const CommandSpec spec{{}, std::chrono::milliseconds{500}, 128U};
    const CommandResult result = camcore::detail::run_command(spec);

    EXPECT_EQ(result.outcome, ProcessOutcome::launch_failed);
}

TEST(ProcessRunnerTest, ExecutesFixedEchoArgv) {
    const CommandResult result = camcore::detail::run_command(echo_spec());

    EXPECT_EQ(result.outcome, ProcessOutcome::exited);
    EXPECT_EQ(result.exit_code, 0);
    EXPECT_EQ(result.stdout_text, "camcore-runner-ok\n");
    EXPECT_TRUE(result.stderr_text.empty());
}

TEST(ProcessRunnerTest, ReportsNonZeroExitCode) {
    const CommandSpec spec{{"/bin/false"}, std::chrono::milliseconds{500}, 128U};
    const CommandResult result = camcore::detail::run_command(spec);

    EXPECT_EQ(result.outcome, ProcessOutcome::exited);
    EXPECT_NE(result.exit_code, 0);
}

TEST(ProcessRunnerTest, ReportsAChildTerminatedBySignal) {
    const CommandSpec spec{{"/bin/kill", "-TERM", "0"},
                           std::chrono::milliseconds{500},
                           128U};
    const CommandResult result = camcore::detail::run_command(spec);

    EXPECT_EQ(result.outcome, ProcessOutcome::exited);
    EXPECT_EQ(result.exit_code, 128 + 15);
}

TEST(ProcessRunnerTest, ReportsLaunchFailure) {
    const CommandSpec spec{{"/definitely/not/a/camcore-helper"},
                           std::chrono::milliseconds{500},
                           128U};
    const CommandResult result = camcore::detail::run_command(spec);

    EXPECT_EQ(result.outcome, ProcessOutcome::launch_failed);
    EXPECT_NE(result.exit_code, 0);
}

TEST(ProcessRunnerTest, RejectsShellInvocation) {
    const CommandSpec spec{{"/bin/sh", "-c", "echo unsafe"},
                           std::chrono::milliseconds{500},
                           128U};
    const CommandResult result = camcore::detail::run_command(spec);

    EXPECT_EQ(result.outcome, ProcessOutcome::launch_failed);
}

TEST(ProcessRunnerTest, RejectsAnUnlistedArgumentVector) {
    const CommandSpec spec{{"/bin/echo", "arbitrary-user-input"},
                           std::chrono::milliseconds{500},
                           128U};
    const CommandResult result = camcore::detail::run_command(spec);

    EXPECT_EQ(result.outcome, ProcessOutcome::launch_failed);
}

TEST(ProcessRunnerTest, KillsTimedOutChildAndReapsIt) {
    const CommandSpec spec{{"/bin/sleep", "1"},
                           std::chrono::milliseconds{20},
                           128U};
    const CommandResult result = camcore::detail::run_command(spec);

    EXPECT_EQ(result.outcome, ProcessOutcome::timed_out);
}

TEST(ProcessRunnerTest, StopsWhenOutputLimitIsExceeded) {
    const CommandSpec spec{{"/usr/bin/printf", "0123456789"},
                           std::chrono::milliseconds{500},
                           4U};
    const CommandResult result = camcore::detail::run_command(spec);

    EXPECT_EQ(result.outcome, ProcessOutcome::output_limit_exceeded);
    EXPECT_LE(result.stdout_text.size(), 4U);
}

TEST(ProcessRunnerTest, AppliesTheSameLimitToStderr) {
    const CommandSpec spec{{"/bin/ls", "/definitely/not/a/camcore-file"},
                           std::chrono::milliseconds{500},
                           4U};
    const CommandResult result = camcore::detail::run_command(spec);

    EXPECT_EQ(result.outcome, ProcessOutcome::output_limit_exceeded);
    EXPECT_LE(result.stderr_text.size(), 4U);
}
