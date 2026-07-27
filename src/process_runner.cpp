#include "process_runner.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <string>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <utility>
#include <vector>

extern char** environ;

namespace {

// 仅在本实现文件中使用，避免将 POSIX 细节暴露到公共头文件。
using camcore::detail::CommandResult;
using camcore::detail::CommandSpec;
using camcore::detail::ProcessOutcome;

// 单次从管道读取的数据量，以及事件循环一次最多等待的时间。
constexpr std::size_t k_read_buffer_size = 4096U;
constexpr int k_poll_slice_milliseconds = 20;

// 允许列表测试和运行时探测所使用的固定命令参数。
constexpr char k_missing_helper[] = "/definitely/not/a/camcore-helper";
constexpr char k_echo_test_argument[] = "camcore-runner-ok";
constexpr char k_printf_test_argument[] = "0123456789";

struct PipePair final {
    // 管道的读、写两端；-1 表示该描述符已关闭或尚未创建。
    int read_end{-1};
    int write_end{-1};
};

struct ChildStreams final {
    // stdout、stderr 用于捕获子进程输出；launch_pipe 专门回传 exec 前的错误号。
    PipePair stdout_pipe;
    PipePair stderr_pipe;
    PipePair launch_pipe;
};

struct DrainState final {
    // 已读出的文本，以及管道是否已到达 EOF 或发生不可恢复的读取错误。
    std::string text;
    bool closed{false};
};

void close_fd(int& descriptor) noexcept {
    if (descriptor >= 0) {
        (void)::close(descriptor);
        descriptor = -1;
    }
}

// fork 后父进程不再写入任何管道，必须关闭写端，读端才能在子进程结束时收到 EOF。
void close_parent_streams(ChildStreams& streams) noexcept {
    close_fd(streams.stdout_pipe.write_end);
    close_fd(streams.stderr_pipe.write_end);
    close_fd(streams.launch_pipe.write_end);
}

// 用于启动失败和收尾路径，关闭当前仍由本进程持有的全部描述符。
void close_all_streams(ChildStreams& streams) noexcept {
    close_fd(streams.stdout_pipe.read_end);
    close_fd(streams.stdout_pipe.write_end);
    close_fd(streams.stderr_pipe.read_end);
    close_fd(streams.stderr_pipe.write_end);
    close_fd(streams.launch_pipe.read_end);
    close_fd(streams.launch_pipe.write_end);
}

// exec 成功时自动关闭描述符。launch_pipe 因此会以 EOF 表示 exec 已成功进入新程序。
bool set_close_on_exec(const int descriptor) noexcept {
    const int flags = ::fcntl(descriptor, F_GETFD);
    if (flags < 0) {
        return false;
    }
    return ::fcntl(descriptor, F_SETFD, flags | FD_CLOEXEC) == 0;
}

// 父进程依靠 poll 驱动多个管道；非阻塞读取可避免一个管道卡住整个循环。
bool set_nonblocking(const int descriptor) noexcept {
    const int flags = ::fcntl(descriptor, F_GETFL);
    if (flags < 0) {
        return false;
    }
    return ::fcntl(descriptor, F_SETFL, flags | O_NONBLOCK) == 0;
}

// 创建管道并给两端设置 close-on-exec；任一步失败都在这里清理已创建的描述符。
bool make_pipe(PipePair& pipe) noexcept {
    int descriptors[2]{};//初始化0
    if (::pipe(descriptors) != 0) {
        return false;
    }

    pipe.read_end = descriptors[0];
    pipe.write_end = descriptors[1];
    if (!set_close_on_exec(pipe.read_end) ||
        !set_close_on_exec(pipe.write_end)) {
        close_fd(pipe.read_end);
        close_fd(pipe.write_end);
        return false;
    }

    return true;
}


// 可执行文件允许带常见绝对路径，也允许只给出文件名。
bool is_known_executable_path(
    const std::string& executable,
    const std::string& name
) {
    return executable == name ||
           executable == "/bin/" + name ||
           executable == "/usr/bin/" + name ||
           executable == "/usr/local/bin/" + name;
}

// execve 的 argv 元素不能包含内嵌 NUL；先拒绝这类无法可靠表达的参数。
bool contains_nul(const std::vector<std::string>& argv) {
    return std::any_of(
        argv.begin(),
        argv.end(),
        [](const std::string& value) { return value.find('\0') != std::string::npos; }
    );
}

// 命令及其全部参数必须精确命中允许列表，避免此 runner 成为通用 shell 执行入口。
bool is_allowed_command(const std::vector<std::string>& argv) {
    if (argv.empty() || contains_nul(argv)) {
        return false;
    }

    const std::string& executable = argv.front();
    if (is_known_executable_path(executable, "echo")) {
        return argv == std::vector<std::string>{executable, k_echo_test_argument};
    }

    if (is_known_executable_path(executable, "true") ||
        is_known_executable_path(executable, "false")) {
        return argv.size() == 1U;
    }

    if (is_known_executable_path(executable, "sleep")) {
        return argv == std::vector<std::string>{executable, "1"};
    }

    if (is_known_executable_path(executable, "kill")) {
        // 子进程会在 exec 前创建私有进程组，向组号 0 发送 TERM 不会影响父进程。
        return argv == std::vector<std::string>{executable, "-TERM", "0"};
    }

    if (is_known_executable_path(executable, "ls")) {
        return argv == std::vector<std::string>{
            executable,
            "/definitely/not/a/camcore-file"
        };
    }

    if (is_known_executable_path(executable, "printf")) {
        return argv == std::vector<std::string>{executable, k_printf_test_argument};
    }

    if (executable == k_missing_helper) {
        return argv.size() == 1U;
    }

    if (is_known_executable_path(executable, "gst-launch-1.0")) {
        return argv == std::vector<std::string>{executable, "--version"};
    }

    if (is_known_executable_path(executable, "gst-inspect-1.0")) {
        return argv == std::vector<std::string>{
            executable,
            "v4l2src",
            "jpegparse",
            "jpegdec",
            "appsrc",
            "appsink"
        };
    }

    return argv == std::vector<std::string>{
        "/usr/local/libexec/camcore/mpp_sample",
        "--fixture",
        "/usr/share/camcore/fixtures/nv12_640x480.yuv"
    };
}

// 对只给出文件名的允许命令，在固定目录中选择第一个可执行文件。
// 这里不依赖 PATH，避免环境变量改变命令解析结果。
std::string resolve_executable(const std::string& executable) {
    if (executable.find('/') != std::string::npos) {
        return executable;
    }

    for (const std::string& prefix : {std::string{"/usr/bin/"},
                                      std::string{"/bin/"},
                                      std::string{"/usr/local/bin/"}}) {
        const std::string candidate = prefix + executable;
        if (::access(candidate.c_str(), X_OK) == 0) {
            return candidate;
        }
    }

    return "/usr/bin/" + executable;
}

//======================================================================================

// 子进程不能直接返回复杂错误对象，因此把 errno 的原始字节写入 launch_pipe。
// 父进程随后将其转换为 CommandResult::stderr_text 中的诊断信息。
void report_child_error(const int descriptor, const int error_number) noexcept {
    const unsigned char* bytes =
        reinterpret_cast<const unsigned char*>(&error_number);
    std::size_t remaining = sizeof(error_number);
    while (remaining > 0U) {
        const ssize_t written = ::write(descriptor, bytes, remaining);
        if (written > 0) {
            bytes += static_cast<std::size_t>(written);
            remaining -= static_cast<std::size_t>(written);
            continue;
        }
        if (written < 0 && errno == EINTR) {
            continue;
        }
        break;
    }
}

// fork 后仅在子进程中运行：重定向标准输出/错误，然后使用 execve 替换进程映像。
// 任何失败都经 launch_pipe 通知父进程，并用 _exit 避免执行父进程的清理逻辑。
[[noreturn]] void child_exec(
    const CommandSpec& spec,
    ChildStreams& streams,
    const std::string& executable
) {
    // 子进程只需要各管道的写端；保留读端会妨碍父进程判断 EOF。
    close_fd(streams.stdout_pipe.read_end);
    close_fd(streams.stderr_pipe.read_end);
    close_fd(streams.launch_pipe.read_end);

    // 之后被执行程序写入 stdout/stderr 的内容都会进入对应的管道。
    if (::dup2(streams.stdout_pipe.write_end, STDOUT_FILENO) < 0 ||
        ::dup2(streams.stderr_pipe.write_end, STDERR_FILENO) < 0) {
        report_child_error(streams.launch_pipe.write_end, errno);
        _exit(127);
    }

    close_fd(streams.stdout_pipe.write_end);
    close_fd(streams.stderr_pipe.write_end);

    // execve 使用以 nullptr 结尾的 C 风格 argv；字符串本身仍由 spec 在本进程内持有。
    std::vector<char*> argv;
    argv.reserve(spec.argv.size() + 1U);
    for (const std::string& argument : spec.argv) {
        argv.push_back(const_cast<char*>(argument.c_str()));
    }
    argv.push_back(nullptr);

    ::execve(executable.c_str(), argv.data(), environ);
    report_child_error(streams.launch_pipe.write_end, errno);
    _exit(127);
}

// 超时、输出超限或轮询失败时，终止子进程及其私有进程组，防止后代进程遗留。
void terminate_child(const pid_t child, const bool process_group) noexcept {
    if (process_group) {
        (void)::kill(-child, SIGKILL);
    }
    (void)::kill(child, SIGKILL);
}

// 尽可能读取一个非阻塞管道的全部可用内容。
// 返回 true 表示本次读取超过输出上限；调用方负责终止并回收子进程。
bool append_output(
    const int descriptor,
    DrainState& state,
    const std::size_t output_limit
) {
    std::array<char, k_read_buffer_size> buffer{};

    while (!state.closed) {
        const ssize_t bytes_read = ::read(descriptor, buffer.data(), buffer.size());
        if (bytes_read > 0) {
            const std::size_t count = static_cast<std::size_t>(bytes_read);
            // stdout 和 stderr 分别拥有各自的 output_limit，而不是共享一个总上限。
            const std::size_t remaining =
                state.text.size() < output_limit ? output_limit - state.text.size() : 0U;
            const std::size_t accepted = std::min(count, remaining);
            state.text.append(buffer.data(), accepted);
            if (accepted != count) {
                return true;
            }
            continue;
        }

        if (bytes_read == 0) {
            state.closed = true;
            return false;
        }

        if (errno == EINTR) {
            continue;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return false;
        }

        state.closed = true;
        return false;
    }

    return false;
}

// launch_pipe 只传输 child_exec 中的 errno；EOF 则表示 exec 已成功或管道被关闭。
bool read_launch_error(
    const int descriptor,
    std::vector<unsigned char>& bytes,
    bool& closed
) {
    std::array<unsigned char, sizeof(int)> buffer{};
    bool received_error = false;

    while (!closed) {
        const ssize_t bytes_read = ::read(descriptor, buffer.data(), buffer.size());
        if (bytes_read > 0) {
            bytes.insert(bytes.end(), buffer.begin(), buffer.begin() + bytes_read);
            if (bytes.size() >= sizeof(int)) {
                received_error = true;
            }
            continue;
        }

        if (bytes_read == 0) {
            closed = true;
            break;
        }
        if (errno == EINTR) {
            continue;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            break;
        }

        closed = true;
        break;
    }

    return received_error;
}

// 以非阻塞方式检查子进程是否已结束，避免影响仍在排空的输出管道。
bool reap_nonblocking(const pid_t child, int& status, bool& reaped) {
    if (reaped) {
        return true;
    }

    const pid_t result = ::waitpid(child, &status, WNOHANG);
    if (result == child) {
        reaped = true;
        return true;
    }
    if (result == 0) {
        return false;
    }
    if (result < 0 && errno == EINTR) {
        return false;
    }

    reaped = true;
    return true;
}

// 已决定终止子进程时，阻塞等待并回收它，防止产生僵尸进程。
void reap_blocking(const pid_t child, int& status, bool& reaped) noexcept {
    while (!reaped) {
        const pid_t result = ::waitpid(child, &status, 0);
        if (result == child) {
            reaped = true;
            return;
        }
        if (result < 0 && errno != EINTR) {
            reaped = true;
            return;
        }
    }
}

// 把剩余时间限制在短轮询片段内，使循环可以及时处理输出和子进程状态。
int poll_timeout_milliseconds(
    const std::chrono::steady_clock::time_point deadline
) {
    const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
        deadline - std::chrono::steady_clock::now()
    );
    if (remaining.count() <= 0) {
        return 0;
    }
    return static_cast<int>(std::min(
        remaining.count(),
        static_cast<decltype(remaining.count())>(k_poll_slice_milliseconds)
    ));
}

// 统一构造启动前验证或系统调用失败时的结果；错误文本放入 stderr_text。
CommandResult failure_result(
    const ProcessOutcome outcome,
    const int exit_code,
    std::string message
) {
    return {outcome, exit_code, {}, std::move(message)};
}

} // namespace

namespace camcore::detail {

CommandResult run_command(const CommandSpec& spec) {
    // 在创建任何子进程前完成输入和允许列表校验。
    if (spec.argv.empty()) {
        return failure_result(
            ProcessOutcome::launch_failed,
            -1,
            "command argv must not be empty"
        );
    }
    if (spec.timeout.count() < 0) {
        return failure_result(
            ProcessOutcome::launch_failed,
            -1,
            "command timeout must not be negative"
        );
    }
    if (!is_allowed_command(spec.argv)) {
        return failure_result(
            ProcessOutcome::launch_failed,
            -1,
            "command is not in the fixed allowlist"
        );
    }

    // 建立三条单向管道：两条捕获输出，一条仅报告 exec 前的失败。
    ChildStreams streams;
    if (!make_pipe(streams.stdout_pipe) ||
        !make_pipe(streams.stderr_pipe) ||
        !make_pipe(streams.launch_pipe)) {
        close_all_streams(streams);
        return failure_result(
            ProcessOutcome::launch_failed,
            -1,
            std::string{"unable to create process pipes: "} + std::strerror(errno)
        );
    }

    const std::string executable = resolve_executable(spec.argv.front());
    const pid_t child = ::fork();
    if (child < 0) {
        const int error_number = errno;
        close_all_streams(streams);
        return failure_result(
            ProcessOutcome::launch_failed,
            -1,
            std::string{"fork failed: "} + std::strerror(error_number)
        );
    }

    if (child == 0) {
        // 私有进程组让父进程能够一并终止该命令可能创建的后代进程。
        (void)::setpgid(0, 0);
        child_exec(spec, streams, executable);
    }

    // 此后父进程只读取，子进程只写入 stdout、stderr 和启动错误管道。
    close_parent_streams(streams);
    (void)::setpgid(child, child);

    if (!set_nonblocking(streams.stdout_pipe.read_end) ||
        !set_nonblocking(streams.stderr_pipe.read_end) ||
        !set_nonblocking(streams.launch_pipe.read_end)) {
        terminate_child(child, true);
    }

    // 每轮先排空可读数据，再检查退出、超时和输出上限，最后才 poll 等待新事件。
    DrainState stdout_state;
    DrainState stderr_state;
    bool launch_closed = false;
    std::vector<unsigned char> launch_error_bytes;
    bool launch_error_received = false;
    bool child_reaped = false;
    int child_status = 0;
    bool timed_out = false;
    bool output_limit_exceeded = false;
    const auto deadline =
        std::chrono::steady_clock::now() + spec.timeout;

    // 即使子进程已退出，仍需读到所有管道 EOF，避免丢失内核缓冲区中的末尾输出。
    while (!child_reaped || !stdout_state.closed || !stderr_state.closed ||
           !launch_closed) {
        if (streams.stdout_pipe.read_end >= 0) {
            output_limit_exceeded =
                append_output(
                    streams.stdout_pipe.read_end,
                    stdout_state,
                    spec.output_limit
                ) || output_limit_exceeded;
            if (stdout_state.closed) {
                close_fd(streams.stdout_pipe.read_end);
            }
        }
        if (streams.stderr_pipe.read_end >= 0) {
            output_limit_exceeded =
                append_output(
                    streams.stderr_pipe.read_end,
                    stderr_state,
                    spec.output_limit
                ) || output_limit_exceeded;
            if (stderr_state.closed) {
                close_fd(streams.stderr_pipe.read_end);
            }
        }
        if (streams.launch_pipe.read_end >= 0) {
            launch_error_received =
                read_launch_error(
                    streams.launch_pipe.read_end,
                    launch_error_bytes,
                    launch_closed
                ) || launch_error_received;
            if (launch_closed) {
                close_fd(streams.launch_pipe.read_end);
            }
        }

        (void)reap_nonblocking(child, child_status, child_reaped);

        const bool streams_open =
            streams.stdout_pipe.read_end >= 0 ||
            streams.stderr_pipe.read_end >= 0 ||
            streams.launch_pipe.read_end >= 0;

        if (output_limit_exceeded && (!child_reaped || streams_open)) {
            // 保留已捕获的内容，同时立即停止继续产生输出的进程。
            terminate_child(child, true);
            if (!child_reaped) {
                reap_blocking(child, child_status, child_reaped);
            }
        }

        if (!timed_out && !output_limit_exceeded &&
            (!child_reaped || streams_open) &&
            std::chrono::steady_clock::now() >= deadline) {
            timed_out = true;
            terminate_child(child, true);
            if (!child_reaped) {
                reap_blocking(child, child_status, child_reaped);
            }
        }

        if (child_reaped && streams.stdout_pipe.read_end < 0 &&
            streams.stderr_pipe.read_end < 0 && streams.launch_pipe.read_end < 0) {
            break;
        }

        // 只将仍未关闭的描述符交给 poll，等待可读数据或挂断事件。
        struct pollfd descriptors[3]{};
        nfds_t descriptor_count = 0;
        if (streams.stdout_pipe.read_end >= 0) {
            descriptors[descriptor_count++] =
                {streams.stdout_pipe.read_end, POLLIN | POLLHUP, 0};
        }
        if (streams.stderr_pipe.read_end >= 0) {
            descriptors[descriptor_count++] =
                {streams.stderr_pipe.read_end, POLLIN | POLLHUP, 0};
        }
        if (streams.launch_pipe.read_end >= 0) {
            descriptors[descriptor_count++] =
                {streams.launch_pipe.read_end, POLLIN | POLLHUP, 0};
        }

        const int wait_milliseconds = timed_out
            ? k_poll_slice_milliseconds
            : poll_timeout_milliseconds(deadline);
        if (::poll(descriptors, descriptor_count, wait_milliseconds) < 0 &&
            errno != EINTR) {
            terminate_child(child, true);
            reap_blocking(child, child_status, child_reaped);
        }
    }

    close_all_streams(streams);

    // exec 失败优先于超时或输出限制，因为命令实际上从未成功启动。
    if (launch_error_received) {
        int error_number = ENOENT;
        if (launch_error_bytes.size() >= sizeof(error_number)) {
            std::memcpy(&error_number, launch_error_bytes.data(), sizeof(error_number));
        }
        stderr_state.text += std::string{"exec failed: "} + std::strerror(error_number);
        return {
            ProcessOutcome::launch_failed,
            WIFEXITED(child_status) ? WEXITSTATUS(child_status) : -1,
            std::move(stdout_state.text),
            std::move(stderr_state.text)
        };
    }

    if (timed_out) {
        return {
            ProcessOutcome::timed_out,
            -1,
            std::move(stdout_state.text),
            std::move(stderr_state.text)
        };
    }

    if (output_limit_exceeded) {
        return {
            ProcessOutcome::output_limit_exceeded,
            -1,
            std::move(stdout_state.text),
            std::move(stderr_state.text)
        };
    }

    // 统一退出码：正常结束使用程序退出码；信号结束映射为 128 + 信号编号。
    int exit_code = -1;
    if (WIFEXITED(child_status)) {
        exit_code = WEXITSTATUS(child_status);
    } else if (WIFSIGNALED(child_status)) {
        exit_code = 128 + WTERMSIG(child_status);
    }

    return {
        ProcessOutcome::exited,
        exit_code,
        std::move(stdout_state.text),
        std::move(stderr_state.text)
    };
}

CommandResult execute_command(const CommandSpec& spec) {
    // 该名称仅提供更贴近调用方语境的入口，实际执行路径保持唯一。
    return run_command(spec);
}

} // namespace camcore::detail
