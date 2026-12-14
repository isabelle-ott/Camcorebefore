#pragma once

#include "probe_result.hpp"

#include <string>

namespace camcore::detail {

    struct KernelObservation final {
        const bool success;
        const std::string release;
        const std::string machine;
        const int error_number;
    };

    using UnameReader = KernelObservation (*)();

    [[nodiscard]] ProbeResult decide_kernel_probe(
        const KernelObservation& observation //表示只读引用，不复制对象，也不修改输入
    );//纯判断函数不读取真实系统

    [[nodiscard]] ProbeResult collect_kernel_probe(UnameReader reader);// 测试入口：调用传入的读取函数，将内核信息交给判断函数并返回结果。
    [[nodiscard]] ProbeResult collect_kernel_probe();//（真实入口）读取机器文件

} // 命名空间 camcore::detail
