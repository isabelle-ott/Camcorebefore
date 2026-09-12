#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include <array>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <fcntl.h>
#include <poll.h>
#include <stdexcept>
#include <string>
#include <system_error>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <utility>
#include <vector>

#ifndef CAMCORE_CLI_PATH
#error "CAMCORE_CLI_PATH must be provided by CMake"
#endif

namespace {

constexpr std::chrono::seconds kCliTimeout{30};
constexpr int kPollIntervalMilliseconds = 20;
constexpr std::size_t kMaximumCapturedBytes = 1024U * 1024U;

struct ProcessResult final {
    const std::string stdout_text;
    const std::string stderr_text;
    const int exit_code;
    const bool signaled;
    const bool timed_out;
};

struct CapturedStream final {
    int descriptor;
    std::string text;
    bool closed;
};

void close_descriptor(const int descriptor) noexcept {
    if (descriptor >= 0) {
        (void)::close(descriptor);
    }
}

void close_stream(CapturedStream& stream) noexcept {
    if (!stream.closed) {
        close_descriptor(stream.descriptor);
        stream.descriptor = -1;
        stream.closed = true;
    }
}

bool set_nonblocking(const int descriptor) noexcept {
    const int flags = ::fcntl(descriptor, F_GETFL);
    return flags >= 0 &&
           ::fcntl(descriptor, F_SETFL, flags | O_NONBLOCK) == 0;
}

void read_available(CapturedStream& stream) {
    if (stream.closed) {
        return;
    }

    std::array<char, 4096> buffer{};
    while (true) {
        const ssize_t bytes_read =
            ::read(stream.descriptor, buffer.data(), buffer.size());

        if (bytes_read > 0) {
            const auto count = static_cast<std::size_t>(bytes_read);
            if (stream.text.size() > kMaximumCapturedBytes - count) {
                throw std::runtime_error("CLI output exceeded capture limit");
            }
            stream.text.append(buffer.data(), count);
            continue;
        }

        if (bytes_read == 0) {
            close_stream(stream);
            return;
        }

        if (errno == EINTR) {
            continue;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return;
        }

        const int error_number = errno;
        close_stream(stream);
        throw std::system_error(
            error_number,
            std::generic_category(),
            "unable to read CLI output"
        );
    }
}

void update_child_status(
    const pid_t child,
    int& status,
    bool& child_reaped
) {
    while (!child_reaped) {
        const pid_t result = ::waitpid(child, &status, WNOHANG);
        if (result == child) {
            child_reaped = true;
            return;
        }
        if (result == 0) {
            return;
        }
        if (errno == EINTR) {
            continue;
        }

        throw std::system_error(
            errno,
            std::generic_category(),
            "waitpid failed"
        );
    }
}

void terminate_and_reap(const pid_t child, int& status) noexcept {
    (void)::kill(-child, SIGKILL);
    (void)::kill(child, SIGKILL);

    while (::waitpid(child, &status, 0) < 0) {
        if (errno != EINTR) {
            return;
        }
    }
}

[[noreturn]] void execute_child(
    const std::array<int, 2>& stdout_pipe,
    const std::array<int, 2>& stderr_pipe,
    std::vector<char*>& child_argv
) noexcept {
    (void)::setpgid(0, 0);

    close_descriptor(stdout_pipe[0]);
    close_descriptor(stderr_pipe[0]);

    if (::dup2(stdout_pipe[1], STDOUT_FILENO) < 0 ||
        ::dup2(stderr_pipe[1], STDERR_FILENO) < 0) {
        _exit(126);
    }

    close_descriptor(stdout_pipe[1]);
    close_descriptor(stderr_pipe[1]);

    ::execv(CAMCORE_CLI_PATH, child_argv.data());

    constexpr char message[] = "execv camcore failed\n";
    (void)::write(STDERR_FILENO, message, sizeof(message) - 1U);
    _exit(127);
}

ProcessResult run_camcore(const std::vector<std::string>& arguments) {
    std::vector<std::string> argument_storage;
    argument_storage.reserve(arguments.size() + 1U);
    argument_storage.emplace_back(CAMCORE_CLI_PATH);
    argument_storage.insert(
        argument_storage.end(),
        arguments.begin(),
        arguments.end()
    );

    std::vector<char*> child_argv;
    child_argv.reserve(argument_storage.size() + 1U);
    for (std::string& argument : argument_storage) {
        child_argv.push_back(argument.data());
    }
    child_argv.push_back(nullptr);

    std::array<int, 2> stdout_pipe{-1, -1};
    std::array<int, 2> stderr_pipe{-1, -1};
    if (::pipe(stdout_pipe.data()) != 0) {
        throw std::system_error(
            errno,
            std::generic_category(),
            "unable to create stdout pipe"
        );
    }
    if (::pipe(stderr_pipe.data()) != 0) {
        const int error_number = errno;
        close_descriptor(stdout_pipe[0]);
        close_descriptor(stdout_pipe[1]);
        throw std::system_error(
            error_number,
            std::generic_category(),
            "unable to create stderr pipe"
        );
    }

    const pid_t child = ::fork();
    if (child < 0) {
        const int error_number = errno;
        close_descriptor(stdout_pipe[0]);
        close_descriptor(stdout_pipe[1]);
        close_descriptor(stderr_pipe[0]);
        close_descriptor(stderr_pipe[1]);
        throw std::system_error(
            error_number,
            std::generic_category(),
            "fork failed"
        );
    }
    if (child == 0) {
        execute_child(stdout_pipe, stderr_pipe, child_argv);
    }

    (void)::setpgid(child, child);
    close_descriptor(stdout_pipe[1]);
    close_descriptor(stderr_pipe[1]);

    CapturedStream stdout_stream{stdout_pipe[0], {}, false};
    CapturedStream stderr_stream{stderr_pipe[0], {}, false};
    int child_status = 0;
    bool child_reaped = false;
    bool timed_out = false;

    if (!set_nonblocking(stdout_stream.descriptor) ||
        !set_nonblocking(stderr_stream.descriptor)) {
        const int error_number = errno;
        close_stream(stdout_stream);
        close_stream(stderr_stream);
        terminate_and_reap(child, child_status);
        throw std::system_error(
            error_number,
            std::generic_category(),
            "unable to configure CLI output pipes"
        );
    }

    const auto deadline = std::chrono::steady_clock::now() + kCliTimeout;

    try {
        while (!child_reaped || !stdout_stream.closed || !stderr_stream.closed) {
            read_available(stdout_stream);
            read_available(stderr_stream);
            update_child_status(child, child_status, child_reaped);

            if (child_reaped && stdout_stream.closed && stderr_stream.closed) {
                break;
            }

            if (std::chrono::steady_clock::now() >= deadline) {
                timed_out = true;
                (void)::kill(-child, SIGKILL);
                if (!child_reaped) {
                    terminate_and_reap(child, child_status);
                    child_reaped = true;
                }
                close_stream(stdout_stream);
                close_stream(stderr_stream);
                break;
            }

            std::array<struct pollfd, 2> descriptors{};
            nfds_t descriptor_count = 0;
            if (!stdout_stream.closed) {
                descriptors[descriptor_count++] = {
                    stdout_stream.descriptor,
                    static_cast<short>(POLLIN | POLLHUP),
                    0
                };
            }
            if (!stderr_stream.closed) {
                descriptors[descriptor_count++] = {
                    stderr_stream.descriptor,
                    static_cast<short>(POLLIN | POLLHUP),
                    0
                };
            }

            if (::poll(
                    descriptors.data(),
                    descriptor_count,
                    kPollIntervalMilliseconds
                ) < 0 && errno != EINTR) {
                throw std::system_error(
                    errno,
                    std::generic_category(),
                    "poll failed"
                );
            }
        }
    } catch (...) {
        close_stream(stdout_stream);
        close_stream(stderr_stream);
        if (!child_reaped) {
            terminate_and_reap(child, child_status);
        }
        throw;
    }

    const bool signaled = child_reaped && WIFSIGNALED(child_status);
    const int exit_code =
        child_reaped && WIFEXITED(child_status)
            ? WEXITSTATUS(child_status)
            : -1;

    return {
        std::move(stdout_stream.text),
        std::move(stderr_stream.text),
        exit_code,
        signaled,
        timed_out
    };
}

TEST(DoctorCliTest, ValidJsonUsesStdoutAndReturnsZero) {
    const ProcessResult result = run_camcore({"doctor", "--json"});

    ASSERT_FALSE(result.timed_out);
    ASSERT_FALSE(result.signaled);
    ASSERT_EQ(result.exit_code, 0) << result.stderr_text;
    ASSERT_TRUE(result.stderr_text.empty()) << result.stderr_text;
    ASSERT_FALSE(result.stdout_text.empty());

    nlohmann::json report;
    ASSERT_NO_THROW(
        report = nlohmann::json::parse(result.stdout_text)
    );

    ASSERT_TRUE(report.is_object());
    EXPECT_EQ(report.at("schema_version").get<int>(), 1);
}

TEST(DoctorCliTest, InvalidArgumentsUseStderrAndReturnTwo) {
    const ProcessResult result = run_camcore({"doctor"});

    ASSERT_FALSE(result.timed_out);
    ASSERT_FALSE(result.signaled);
    EXPECT_EQ(result.exit_code, 2);
    EXPECT_TRUE(result.stdout_text.empty()) << result.stdout_text;
    EXPECT_NE(
        result.stderr_text.find("Usage: camcore doctor --json"),
        std::string::npos
    ) << result.stderr_text;
}

TEST(ProbeCliTest, MissingDeviceUsesStderrAndReturnsTwo) {
    const ProcessResult result = run_camcore({"probe", "--json"});

    ASSERT_FALSE(result.timed_out);
    ASSERT_FALSE(result.signaled);
    EXPECT_EQ(result.exit_code, 2);
    EXPECT_TRUE(result.stdout_text.empty()) << result.stdout_text;
    EXPECT_NE(
        result.stderr_text.find(
            "Usage: camcore probe --device PATH --json"
        ),
        std::string::npos
    ) << result.stderr_text;
}

TEST(ProbeCliTest, RejectedPathReturnsSchemaJsonAndExitThree) {
    const ProcessResult result = run_camcore({
        "probe",
        "--device",
        "/tmp/not-a-v4l2-device",
        "--json"
    });

    ASSERT_FALSE(result.timed_out);
    ASSERT_FALSE(result.signaled);
    ASSERT_EQ(result.exit_code, 3) << result.stderr_text;
    EXPECT_TRUE(result.stderr_text.empty()) << result.stderr_text;

    nlohmann::json report;
    ASSERT_NO_THROW(
        report = nlohmann::json::parse(result.stdout_text)
    );
    ASSERT_TRUE(report.is_object());
    EXPECT_EQ(report.at("schema_version").get<int>(), 1);
    EXPECT_EQ(report.at("command").get<std::string>(), "probe");
    EXPECT_EQ(report.at("probe_status").get<std::string>(), "unknown");
    EXPECT_EQ(report.at("reason").get<std::string>(), "invalid_device_path");
    ASSERT_TRUE(report.at("device").is_object());
    EXPECT_EQ(
        report.at("device").at("requested").get<std::string>(),
        "/tmp/not-a-v4l2-device"
    );
    EXPECT_TRUE(report.at("errors").is_array());
}

TEST(ProbeCliTest, MissingDirectDeviceReturnsPathError) {
    // Arrange/Act: the path shape is valid, but the device node is absent.
    const ProcessResult result = run_camcore({
        "probe",
        "--device",
        "/dev/video999999",
        "--json"
    });

    // Assert: replace this placeholder with the expected exit-code assertion.
    EXPECT_EQ(result.exit_code, 3);
}

TEST(CaptureOneCliTest, MissingDeviceReturnsJsonPathError) {
    const ProcessResult result = run_camcore({
        "capture-one",
        "--device",
        "/dev/video999999",
        "--output",
        "/tmp/camcore-unused-frame.mjpg",
        "--json"
    });

    ASSERT_FALSE(result.timed_out);
    ASSERT_FALSE(result.signaled);
    ASSERT_EQ(result.exit_code, 3) << result.stderr_text;
    EXPECT_TRUE(result.stderr_text.empty()) << result.stderr_text;

    nlohmann::json report;
    ASSERT_NO_THROW(report = nlohmann::json::parse(result.stdout_text));
    EXPECT_EQ(report.at("schema_version").get<int>(), 1);
    EXPECT_EQ(report.at("command").get<std::string>(), "capture-one");
    EXPECT_EQ(report.at("status").get<std::string>(), "error");
    EXPECT_EQ(report.at("error").at("code").get<std::string>(),
              "invalid_device_path");
}

TEST(RecordH264CliTest, RejectsZeroFrameCountBeforeOpeningDevice) {
    const ProcessResult result = run_camcore({
        "record-h264",
        "--device",
        "/dev/video999999",
        "--output",
        "/tmp/camcore-record-invalid.mp4",
        "--frames",
        "0",
        "--json"
    });

    ASSERT_FALSE(result.timed_out);
    ASSERT_FALSE(result.signaled);
    EXPECT_EQ(result.exit_code, 2);
    EXPECT_TRUE(result.stdout_text.empty());
    EXPECT_NE(result.stderr_text.find("record-h264"), std::string::npos);
}

TEST(RecordH264CliTest, MissingDeviceReturnsStructuredPathError) {
    const ProcessResult result = run_camcore({
        "record-h264",
        "--device",
        "/dev/video999999",
        "--output",
        "/tmp/camcore-record-missing.mp4",
        "--frames",
        "3",
        "--json"
    });

    ASSERT_FALSE(result.timed_out);
    ASSERT_FALSE(result.signaled);
    ASSERT_EQ(result.exit_code, 3) << result.stderr_text;
    ASSERT_TRUE(result.stderr_text.empty());
    nlohmann::json report;
    ASSERT_NO_THROW(report = nlohmann::json::parse(result.stdout_text));
    EXPECT_EQ(report.at("command").get<std::string>(), "record-h264");
    EXPECT_EQ(report.at("status").get<std::string>(), "error");
    EXPECT_EQ(report.at("error").at("code").get<std::string>(),
              "invalid_device_path");
    EXPECT_EQ(report.at("stats").at("pushed_to_appsrc").get<std::size_t>(),
              0U);
}

} // namespace
