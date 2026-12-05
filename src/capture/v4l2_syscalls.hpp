#pragma once

#include "platform/unique_fd.hpp"

#include <cstddef>
#include <poll.h>
#include <sys/stat.h>
#include <sys/types.h>
namespace camcore::detail {

// 集中保存 V4L2 采集所需的系统调用，便于测试时替换为桩函数。
struct V4l2Syscalls final {
  // 系统调用对应的函数指针类型。
  using LstatFunction = int (*)(const char *, struct stat *) noexcept;
  using RealpathFunction = char *(*)(const char *, char *) noexcept;
  using FstatFunction = int (*)(int, struct stat *) noexcept;
  using OpenFunction = int (*)(const char *, int) noexcept;
  using CloseFunction = UniqueFd::CloseFunction;
  using IoctlFunction = int (*)(int, unsigned long, void *) noexcept;
  using MmapFunction = void *(*)(void *, std::size_t, int, int, int,
                                 off_t) noexcept;
  using MunmapFunction = int (*)(void *, std::size_t) noexcept;
  using PollFunction = int (*)(struct pollfd *, nfds_t, int) noexcept;
  using EventfdFunction = int (*)(unsigned int, int) noexcept;
  using WriteFunction = ssize_t (*)(int, const void *, std::size_t) noexcept;

  // 生产环境绑定真实系统调用，单元测试可传入模拟实现。
  const LstatFunction lstat_path{nullptr};        // 获取路径信息
  const RealpathFunction realpath_path{nullptr}; // 解析真实路径
  const FstatFunction fstat_fd{nullptr};          // 获取已打开文件的信息
  const OpenFunction open_device{nullptr};        // 打开 V4L2 设备
  const CloseFunction close_fd{nullptr};          // 关闭文件描述符
  const IoctlFunction ioctl_device{nullptr};      // 执行设备控制命令
  const MmapFunction map_region{nullptr};          // 映射设备缓冲区
  const MunmapFunction unmap_region{nullptr};      // 解除缓冲区映射
  const PollFunction poll_device{nullptr};         // 等待设备事件；测试可替换
  const EventfdFunction create_event_fd{nullptr};  // 创建停止通知描述符
  const WriteFunction write_fd{nullptr};           // 写入停止通知
};

[[nodiscard]] const V4l2Syscalls &system_v4l2_syscalls() noexcept;

} // namespace camcore::detail
