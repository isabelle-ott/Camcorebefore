#pragma once

#include <chrono>
#include <cstddef>
#include <string>
#include <vector>

namespace camcore::detail {

// 进程执行结束的分类结果。
enum class ProcessOutcome {
    // 子进程已结束，exit_code 保存正常退出码或信号转换后的退出码。
    exited,
    // 命令不合法、未在允许列表内，或 fork/exec 等启动步骤失败。
    launch_failed,
    // 子进程超过 CommandSpec::timeout，runner 已终止并回收该子进程。
    timed_out,
    // 标准输出或标准错误达到 CommandSpec::output_limit，runner 已停止子进程。
    output_limit_exceeded
};

// 描述一次受控执行所需的固定命令参数。
struct CommandSpec final {
    // 以 argv 形式传递的程序路径及参数，不经过 shell 解析。
    // 首个元素是可执行文件；整组参数必须命中 runner 的内部允许列表。
    const std::vector<std::string> argv;
    // 允许子进程运行的最长时间。负数会被拒绝；零表示立即到期。
    const std::chrono::milliseconds timeout;
    // stdout 和 stderr 各自允许保留的最大字节数，超过时会终止子进程。
    const std::size_t output_limit;
};

// 保存一次执行的状态、退出信息以及捕获到的两个输出流。
struct CommandResult final {
    // 执行结果分类，应先据此判断本次命令是否完整执行。
    const ProcessOutcome outcome;
    // outcome 为 exited 时：正常退出码，或被信号终止时的 128 + 信号编号。
    // 对超时、输出超限或无法启动的命令，此值通常为 -1。
    const int exit_code;
    // 已捕获的标准输出；若达到字节上限，内容可能被截断。
    const std::string stdout_text;
    // 已捕获的标准错误；启动失败的诊断信息也会写入这里。
    const std::string stderr_text;
};

// 可注入的命令执行函数类型，供探测逻辑在生产环境或测试环境中使用。
// 这里CommadResult作为函数指针的返回值类型，commandspec作为参数，只读引用
using ProcessRunner = CommandResult (*)(const CommandSpec&);

// 执行一条位于内部固定允许列表中的命令，并捕获 stdout 与 stderr。
// spec.argv 不能为空，且不支持通过 shell 解释参数；失败原因通过 CommandResult 返回。
[[nodiscard]] CommandResult run_command(const CommandSpec& spec);

// 与 run_command 行为完全相同，仅为调用方提供更偏向“执行”语义的别名。
[[nodiscard]] CommandResult execute_command(const CommandSpec& spec);

} // namespace camcore::detail
