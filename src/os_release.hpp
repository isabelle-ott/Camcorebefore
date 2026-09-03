#pragma once

#include "probe_result.hpp"
#include <string_view>
//#include <string.h>


namespace camcore::detail {

    struct OsReleaseReadResult final { //这里加上final说明不能够被继承
        const bool success;
        const std::string content;
        const std::string reason;
    };

    using OsReleaseReader = OsReleaseReadResult (*)();//运行的时候依赖注入的函数指针
    //绝对的内存安全
    //极致的性能
    //与C语言底层库的完美结合
    //纯粹只读的类型，不修改，不添加，不删除

    [[nodiscard]] ProbeResult parse_os_release(std::string_view content);

    [[nodiscard]] ProbeResult collect_os_probe(OsReleaseReader reader);

    [[nodiscard]] ProbeResult collect_os_probe();
  
} // namespace camcore::detail