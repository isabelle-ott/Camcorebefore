#pragma once

#include <optional>

namespace camcore::detail {

// 独占一个 POSIX 文件描述符，只能移动。构造时接管描述符，
// 析构时只尝试关闭一次，且不抛出异常。
class UniqueFd {
public:
    using CloseFunction = int (*)(int) noexcept;
    using CleanupFailureSink = void (*)(int fd, int error_number) noexcept;

    // 创建不持有文件描述符的对象，此时 get() 返回 -1。
    UniqueFd() noexcept;
    // 直接接管文件描述符 fd，无需复制。负值表示描述符无效。
    explicit UniqueFd(int fd) noexcept;
    // 可传入自定义关闭函数和错误回调，便于稳定地测试清理和失败路径。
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

    // 只读取文件描述符，所有权仍归当前对象。
    [[nodiscard]] int get() const noexcept;
    [[nodiscard]] bool valid() const noexcept;

    // 将所有权交给调用方，保留描述符的打开状态。
    [[nodiscard]] int release() noexcept;
    // 关闭当前描述符一次，再接管 new_fd。
    void reset(int new_fd = -1) noexcept;
    // 显式关闭描述符。即使 close 失败也放弃所有权，并返回系统错误号。
    [[nodiscard]] std::optional<int> close_with_error() noexcept;

private:
    [[nodiscard]] std::optional<int> close_owned_fd() noexcept;

    int fd_{-1};
    CloseFunction close_function_{nullptr};
    CleanupFailureSink failure_sink_{nullptr};
};

} // 命名空间 camcore::detail
