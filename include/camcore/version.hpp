// 防止这个头文件在同一个源文件中被重复包含。
// 如果多个文件都需要使用 version()，每个文件都可以直接 include 它。
#pragma once

// std::string_view 表示“只读的字符串视图”。
// 它通常不会复制字符串内容，因此适合返回固定的版本号。
#include <string_view>

// camcore 命名空间用于避免和其他库中的同名函数或类型发生冲突。
namespace camcore {

// 返回当前 camcore 库的版本号，例如 "1.0.0"。
//
// [[nodiscard]]：提醒调用者不要忽略返回值；调用 version() 却不使用结果
// 通常没有意义，编译器可能会对此给出警告。
// std::string_view：返回一个只读的字符串视图，不负责修改或释放字符串内存。
// noexcept：承诺这个函数不会抛出异常。
// 这里是函数声明，具体实现位于对应的 .cpp 文件中。
[[nodiscard]] std::string_view version() noexcept;

// 结束 camcore 命名空间。
} // namespace camcore
