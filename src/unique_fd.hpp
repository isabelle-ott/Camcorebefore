#pragma once

#include <optional>

namespace camcore::detail {

// Move-only owner for one POSIX file descriptor. Construction takes ownership;
// destruction attempts cleanup exactly once and never throws.
class UniqueFd {
public:
    using CloseFunction = int (*)(int) noexcept;
    using CleanupFailureSink = void (*)(int fd, int error_number) noexcept;

    // Creates an invalid owner whose get() value is -1.
    UniqueFd() noexcept;
    // Takes ownership of fd without duplicating it. Negative values are invalid.
    explicit UniqueFd(int fd) noexcept;
    // Injection seam for deterministic cleanup and failure-path tests.
    UniqueFd(
        int fd,
        CloseFunction close_function,
        CleanupFailureSink failure_sink = nullptr
    ) noexcept;
    ~UniqueFd() noexcept;

    UniqueFd(const UniqueFd&) = delete;
    UniqueFd& operator=(const UniqueFd&) = delete;

    UniqueFd(UniqueFd&& other) noexcept;
    UniqueFd& operator=(UniqueFd&& other) noexcept;

    // Returns the observed descriptor without transferring ownership.
    [[nodiscard]] int get() const noexcept;
    [[nodiscard]] bool valid() const noexcept;

    // Transfers ownership to the caller without closing the descriptor.
    [[nodiscard]] int release() noexcept;
    // Closes the current descriptor once, then takes ownership of new_fd.
    void reset(int new_fd = -1) noexcept;
    // Explicit cleanup path that reports close errno while still dropping ownership.
    [[nodiscard]] std::optional<int> close_with_error() noexcept;

private:
    [[nodiscard]] std::optional<int> close_owned_fd() noexcept;

    int fd_{-1};
    CloseFunction close_function_{nullptr};
    CleanupFailureSink failure_sink_{nullptr};
};

} // namespace camcore::detail
