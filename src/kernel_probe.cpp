#include "kernel_probe.hpp"

#include <cerrno>
#include <string>
#include <sys/utsname.h>

namespace {

    [[nodiscard]] camcore::detail::KernelObservation read_uname_from_system() {
        struct utsname buffer{};

        // 直接调用 libc 的 uname syscall 接口，不启动 shell 或外部 uname 命令。
        if (::uname(&buffer) != 0) {
            // errno 是线程局部错误信息，必须在其他可能改写它的调用之前保存。
            const int error_number{errno};
            return {false, {}, {}, error_number};
        }

        return {
            true,
            std::string{buffer.release},
            std::string{buffer.machine},
            0
        };
    }

} // namespace

namespace camcore::detail {

    ProbeResult decide_kernel_probe(const KernelObservation& observation) {
        // 这是纯判断函数：只解释传入的观察值，不读取当前机器。
        if (!observation.success) {
            return {
                ProbeStatus::unknown,
                "unable to read kernel observation",
                {std::string{"errno="} + std::to_string(observation.error_number)},
                "uname_failed"
            };
        }

        if (observation.release.empty() || observation.machine.empty()) {
            return {
                ProbeStatus::unknown,
                "kernel metadata incomplete",
                {},
                "uname_incomplete"
            };
        }

        return {
            ProbeStatus::verified,
            "kernel observation verified",
            {observation.release, observation.machine},
            "uname_fields_present"
        };
    }

    ProbeResult collect_kernel_probe(const UnameReader reader) {
        // 测试传入 fake reader；生产入口传入真实的 uname reader。
        return decide_kernel_probe(reader());
    }

    ProbeResult collect_kernel_probe() {
        return collect_kernel_probe(read_uname_from_system);
    }

} // namespace camcore::detail
