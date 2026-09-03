#pragma once

#include "unique_fd.hpp"

#include <cstddef>
#include <sys/stat.h>
#include <sys/types.h>


namespace camcore::detail {

    struct V4l2Syscalls final {
        using LstatFunction = int (*)(const char*, struct stat*) noexcept;
        using RealpathFunction = char* (*)(const char*, char*) noexcept;
        using FstatFunction = int (*)(int, struct stat*) noexcept;
        using OpenFunction = int (*)(const char*, int) noexcept;
        using CloseFunction = UniqueFd::CloseFunction;
        using IoctlFunction = int (*)(int, unsigned long, void*) noexcept;
        using MmapFunction =
            void* (*)(void*, std::size_t, int, int, int, off_t) noexcept;
        using MunmapFunction = int (*)(void*, std::size_t) noexcept;
  
        const LstatFunction lstat_path{nullptr};
        const RealpathFunction realpath_path{nullptr};
        const FstatFunction fstat_fd{nullptr};
        const OpenFunction open_device{nullptr};
        const CloseFunction close_fd{nullptr};
        const IoctlFunction ioctl_device{nullptr};
        const MmapFunction map_region{nullptr};
        const MunmapFunction unmap_region{nullptr};
    };
  
} // namespace camcore::detail