#include "v4l2_capture_command.hpp"

#include <linux/videodev2.h>

#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <fstream>
#include <optional>
#include <string>
#include <unistd.h>
#include <utility>

namespace camcore::detail {

namespace {

constexpr V4l2CaptureFormat kCaptureFormat{
    1280U,
    720U,
    V4L2_PIX_FMT_MJPEG,
};
constexpr std::uint32_t kRequestedBufferCount = 4U;
constexpr int kCaptureTimeoutMilliseconds = 3000;

volatile std::sig_atomic_t active_stop_fd = -1;

void notify_active_stop(int) noexcept {
    const int saved_errno = errno;
    const int stop_fd = active_stop_fd;
    if (stop_fd >= 0) {
        const std::uint64_t value = 1U;
        (void)::write(stop_fd, &value, sizeof(value));
    }
    errno = saved_errno;
}

class ScopedCaptureSignalHandlers final {
public:
    ScopedCaptureSignalHandlers() noexcept = default;

    ScopedCaptureSignalHandlers(const ScopedCaptureSignalHandlers&) = delete;
    ScopedCaptureSignalHandlers& operator=(
        const ScopedCaptureSignalHandlers&
    ) = delete;

    ~ScopedCaptureSignalHandlers() noexcept {
        const int saved_errno = errno;
        sigset_t signals{};
        sigset_t old_mask{};
        const bool mask_ready = ::sigemptyset(&signals) == 0 &&
                                ::sigaddset(&signals, SIGINT) == 0 &&
                                ::sigaddset(&signals, SIGTERM) == 0;
        const bool blocked = mask_ready &&
                             ::sigprocmask(SIG_BLOCK, &signals, &old_mask) == 0;
        if (term_installed_) {
            (void)::sigaction(SIGTERM, &old_term_, nullptr);
        }
        if (interrupt_installed_) {
            (void)::sigaction(SIGINT, &old_interrupt_, nullptr);
        }
        active_stop_fd = -1;
        if (blocked) {
            (void)::sigprocmask(SIG_SETMASK, &old_mask, nullptr);
        }
        errno = saved_errno;
    }

    int install(const int stop_fd) noexcept {
        struct sigaction action{};
        action.sa_handler = &notify_active_stop;
        if (::sigemptyset(&action.sa_mask) != 0) {
            return errno;
        }

        sigset_t signals{};
        if (::sigemptyset(&signals) != 0 ||
            ::sigaddset(&signals, SIGINT) != 0 ||
            ::sigaddset(&signals, SIGTERM) != 0) {
            return errno;
        }

        sigset_t old_mask{};
        if (::sigprocmask(SIG_BLOCK, &signals, &old_mask) != 0) {
            return errno;
        }

        active_stop_fd = stop_fd;
        int error_number = 0;
        if (::sigaction(SIGINT, &action, &old_interrupt_) != 0) {
            error_number = errno;
        } else {
            interrupt_installed_ = true;
        }
        if (error_number == 0 &&
            ::sigaction(SIGTERM, &action, &old_term_) != 0) {
            error_number = errno;
        } else if (error_number == 0) {
            term_installed_ = true;
        }

        if (error_number != 0) {
            if (term_installed_) {
                (void)::sigaction(SIGTERM, &old_term_, nullptr);
                term_installed_ = false;
            }
            if (interrupt_installed_) {
                (void)::sigaction(SIGINT, &old_interrupt_, nullptr);
                interrupt_installed_ = false;
            }
            active_stop_fd = -1;
        }

        if (::sigprocmask(SIG_SETMASK, &old_mask, nullptr) != 0 &&
            error_number == 0) {
            error_number = errno;
            (void)::sigaction(SIGTERM, &old_term_, nullptr);
            (void)::sigaction(SIGINT, &old_interrupt_, nullptr);
            interrupt_installed_ = false;
            term_installed_ = false;
            active_stop_fd = -1;
        }
        return error_number;
    }

private:
    struct sigaction old_interrupt_{};
    struct sigaction old_term_{};
    bool interrupt_installed_{false};
    bool term_installed_{false};
};

nlohmann::json error_to_json(const SystemError& error) {
    return {
        {"code", error.code},
        {"stage", error.stage},
        {"operation", error.operation},
        {"resource", error.resource},
        {"ioctl", error.ioctl.has_value()
                      ? nlohmann::json(*error.ioctl)
                      : nlohmann::json(nullptr)},
        {"errno", error.error_number.has_value()
                      ? nlohmann::json(*error.error_number)
                      : nlohmann::json(nullptr)},
        {"message", error.message},
    };
}

SystemError make_command_error(
    const std::string& code,
    const std::string& stage,
    const std::string& operation,
    const std::string& resource,
    const std::string& message
) {
    return {
        code,
        stage,
        operation,
        resource,
        std::nullopt,
        std::nullopt,
        message,
        ErrorContext{},
    };
}

int exit_code_for_error(const SystemError& error) noexcept {
    if (error.code == "invalid_device_path") {
        return 3;
    }
    if (error.code == "device_open_failed") {
        return 4;
    }
    if (error.code == "capture_timeout") {
        return 6;
    }
    if (error.code == "capture_stopped") {
        return 7;
    }
    if (error.code == "capture_output_open_failed" ||
        error.code == "capture_output_write_failed") {
        return 8;
    }
    return 5;
}

nlohmann::json make_report(
    const std::string_view device_path,
    const std::string_view output_path,
    const std::string_view status,
    const std::optional<V4l2CapturedFrame>& frame,
    const std::optional<SystemError>& error,
    const std::optional<SystemError>& cleanup_error,
    const std::int64_t wait_microseconds
) {
    nlohmann::json frame_json = nullptr;
    if (frame.has_value()) {
        frame_json = {
            {"bytes", frame->bytes.size()},
            {"buffer_index", frame->buffer_index},
            {"sequence", frame->sequence},
            {"timestamp_microseconds", frame->timestamp_microseconds},
            {"width", frame->format.width},
            {"height", frame->format.height},
            {"pixel_format", "MJPG"},
        };
    }

    return {
        {"schema_version", 1},
        {"command", "capture-one"},
        {"status", status},
        {"device", device_path},
        {"output", output_path},
        {"wait_microseconds", wait_microseconds},
        {"frame", std::move(frame_json)},
        {"error", error.has_value() ? error_to_json(*error)
                                    : nlohmann::json(nullptr)},
        {"cleanup_error", cleanup_error.has_value()
                              ? error_to_json(*cleanup_error)
                              : nlohmann::json(nullptr)},
    };
}

std::optional<SystemError> write_frame(
    const std::string_view output_path,
    const std::vector<std::uint8_t>& bytes
) {
    const std::string path{output_path};
    std::ofstream output{path, std::ios::binary | std::ios::trunc};
    if (!output.is_open()) {
        return make_command_error(
            "capture_output_open_failed",
            "write_output",
            "open",
            path,
            "failed to open capture output"
        );
    }

    output.write(
        reinterpret_cast<const char*>(bytes.data()),
        static_cast<std::streamsize>(bytes.size())
    );
    output.close();
    if (output.fail()) {
        return make_command_error(
            "capture_output_write_failed",
            "write_output",
            "write",
            path,
            "failed to write complete capture output"
        );
    }
    return std::nullopt;
}

V4l2CaptureOneCliResult capture_one_v4l2_frame_report_impl(
    const std::string_view device_path,
    const std::string_view output_path,
    const V4l2Syscalls& syscalls,
    const bool enable_signal_stop
) {
    auto initialized = initialize_v4l2_capture(
        device_path,
        kCaptureFormat,
        kRequestedBufferCount,
        syscalls
    );
    if (initialized.error.has_value()) {
        return {
            make_report(
                device_path,
                output_path,
                "error",
                std::nullopt,
                initialized.error,
                std::nullopt,
                0
            ),
            exit_code_for_error(*initialized.error),
        };
    }

    std::optional<V4l2CaptureStopSignal> stop_signal;
    ScopedCaptureSignalHandlers signal_handlers;
    if (enable_signal_stop) {
        auto created_stop_signal = create_v4l2_capture_stop_signal(syscalls);
        if (created_stop_signal.error.has_value()) {
            const auto cleanup_error = initialized.session->shutdown();
            return {
                make_report(
                    device_path,
                    output_path,
                    "error",
                    std::nullopt,
                    created_stop_signal.error,
                    cleanup_error,
                    0
                ),
                exit_code_for_error(*created_stop_signal.error),
            };
        }

        stop_signal.emplace(std::move(*created_stop_signal.signal));
        const int signal_error_number = signal_handlers.install(
            stop_signal->fd()
        );
        if (signal_error_number != 0) {
            const auto cleanup_error = initialized.session->shutdown();
            const auto error = make_command_error(
                "capture_signal_setup_failed",
                "capture_frame",
                "sigaction",
                std::string{device_path},
                "failed to install capture stop signal handlers"
            );
            const auto error_with_errno = SystemError{
                error.code,
                error.stage,
                error.operation,
                error.resource,
                error.ioctl,
                signal_error_number,
                error.message,
                error.context,
            };
            return {
                make_report(
                    device_path,
                    output_path,
                    "error",
                    std::nullopt,
                    error_with_errno,
                    cleanup_error,
                    0
                ),
                exit_code_for_error(error_with_errno),
            };
        }
    }

    const auto wait_started = std::chrono::steady_clock::now();
    auto captured = capture_one_v4l2_frame(
        *initialized.session,
        kCaptureTimeoutMilliseconds,
        stop_signal.has_value()
            ? std::optional<int>{stop_signal->fd()}
            : std::nullopt
    );
    const auto wait_elapsed = std::chrono::steady_clock::now() - wait_started;
    const auto wait_microseconds =
        std::chrono::duration_cast<std::chrono::microseconds>(wait_elapsed)
            .count();
    auto cleanup_error = initialized.session->shutdown();
    if (!cleanup_error.has_value() && captured.cleanup_error.has_value()) {
        cleanup_error.emplace(std::move(*captured.cleanup_error));
    }

    if (captured.status == V4l2FrameCaptureStatus::Timeout) {
        const auto error = make_command_error(
            "capture_timeout",
            "capture_frame",
            "poll",
            std::string{device_path},
            "timed out waiting for one capture frame"
        );
        return {
            make_report(
                device_path,
                output_path,
                "timeout",
                std::nullopt,
                error,
                cleanup_error,
                wait_microseconds
            ),
            exit_code_for_error(error),
        };
    }
    if (captured.status == V4l2FrameCaptureStatus::Stopped) {
        const auto error = make_command_error(
            "capture_stopped",
            "capture_frame",
            "eventfd",
            std::string{device_path},
            "capture stopped before a frame was returned"
        );
        return {
            make_report(
                device_path,
                output_path,
                "stopped",
                std::nullopt,
                error,
                cleanup_error,
                wait_microseconds
            ),
            exit_code_for_error(error),
        };
    }
    if (captured.status == V4l2FrameCaptureStatus::Error ||
        !captured.frame.has_value()) {
        const auto missing_error = make_command_error(
            "capture_frame_missing",
            "capture_frame",
            "validate",
            std::string{device_path},
            "capture returned no owned frame"
        );
        const auto& error = captured.error.has_value()
                                ? *captured.error
                                : missing_error;
        return {
            make_report(
                device_path,
                output_path,
                "error",
                std::nullopt,
                error,
                cleanup_error,
                wait_microseconds
            ),
            exit_code_for_error(error),
        };
    }

    const auto output_error = write_frame(output_path, captured.frame->bytes);
    if (output_error.has_value()) {
        return {
            make_report(
                device_path,
                output_path,
                "error",
                captured.frame,
                output_error,
                cleanup_error,
                wait_microseconds
            ),
            exit_code_for_error(*output_error),
        };
    }
    if (cleanup_error.has_value()) {
        return {
            make_report(
                device_path,
                output_path,
                "error",
                captured.frame,
                cleanup_error,
                cleanup_error,
                wait_microseconds
            ),
            exit_code_for_error(*cleanup_error),
        };
    }

    return {
        make_report(
            device_path,
            output_path,
            "captured",
            captured.frame,
            std::nullopt,
            std::nullopt,
            wait_microseconds
        ),
        0,
    };
}

} // namespace

V4l2CaptureOneCliResult capture_one_v4l2_frame_report(
    const std::string_view device_path,
    const std::string_view output_path
) {
    return capture_one_v4l2_frame_report_impl(
        device_path,
        output_path,
        system_v4l2_syscalls(),
        true
    );
}

V4l2CaptureOneCliResult capture_one_v4l2_frame_report(
    const std::string_view device_path,
    const std::string_view output_path,
    const V4l2Syscalls& syscalls
) {
    return capture_one_v4l2_frame_report_impl(
        device_path,
        output_path,
        syscalls,
        false
    );
}

} // namespace camcore::detail
