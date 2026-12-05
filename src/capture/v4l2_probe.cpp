#include "v4l2_probe.hpp"

#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <optional>
#include <sys/stat.h>
#include <utility>

#include <linux/videodev2.h>

#include <cstddef>

namespace camcore::detail {

namespace {

// N 自动取传入数组的长度，读取范围不会超过数组边界。
template <std::size_t N>
std::string copy_bounded_string(const unsigned char (&buffer)[N]) {
  std::size_t length = 0;

  while (length < N && buffer[length] != '\0') {
    ++length;
  }

  return std::string{
      reinterpret_cast<const char *>(buffer),
      length,
  };
}

std::string fourcc_to_string(const std::uint32_t value) {
  std::string result(4, '\0');

  result[0] = static_cast<char>(value & 0xffU);
  result[1] = static_cast<char>((value >> 8U) & 0xffU);
  result[2] = static_cast<char>((value >> 16U) & 0xffU);
  result[3] = static_cast<char>((value >> 24U) & 0xffU);

  return result;
}

} // namespace

std::optional<SystemError>
validate_direct_v4l2_device_path(const std::string_view device_path) {
  constexpr std::string_view direct_device_prefix{"/dev/video"};

  const bool has_direct_device_prefix =
      device_path.compare(0, direct_device_prefix.size(),
                          direct_device_prefix) == 0;

  const bool has_device_suffix =
      device_path.size() > direct_device_prefix.size();

  if (!has_direct_device_prefix || !has_device_suffix) {
    return SystemError{
            "invalid_device_path",
            "path",
            "validate_path",
            std::string{device_path},
            std::nullopt, // ioctl
            std::nullopt, // error_number
            "Invalid V4L2 device path",
            ErrorContext{},
        };
  }

  const std::string_view device_suffix =
      device_path.substr(direct_device_prefix.size());
  const bool has_numeric_device_suffix = std::all_of(
      device_suffix.begin(), device_suffix.end(), [](const char character) {
        return character >= '0' && character <= '9';
      });

  if (!has_numeric_device_suffix) {
    return SystemError{
            "invalid_device_path",
            "path",
            "validate_path",
            std::string{device_path},
            std::nullopt, // ioctl
            std::nullopt, // error_number
            "V4L2 device path must end with a numeric index",
            ErrorContext{},
        };
  }

  return std::nullopt;
}

V4l2OpenResult
open_v4l2_device(std::string_view device_path, const V4l2Syscalls &syscalls,
                 const UniqueFd::CleanupFailureSink cleanup_failure_sink) {

  const std::optional<SystemError> validation_error =
      validate_direct_v4l2_device_path(device_path);
  if (validation_error.has_value()) {
    return {validation_error, std::nullopt};
  }

  const std::string path{device_path};

  struct stat path_status {};
  if (syscalls.lstat_path(path.c_str(), &path_status) != 0) {
    const int error_number = errno;
    return {
        SystemError{
            "invalid_device_path",
            "path",
            "lstat",
            path,
            std::nullopt, // ioctl
            error_number,
            "failed to inspect V4L2 device path",
            ErrorContext{},
        },
        std::nullopt,
    };
  }

  if (!S_ISCHR(path_status.st_mode)) {
    return {
        SystemError{
            "invalid_device_path",
            "path",
            "validate_device_type",
            path,
            std::nullopt, // ioctl
            std::nullopt, // error_number
            "path is not a character device",
            ErrorContext{},
        },
        std::nullopt,
    };
  }

  constexpr int open_flags = O_RDWR | O_NONBLOCK | O_CLOEXEC;

  const int raw_fd = syscalls.open_device(path.c_str(), open_flags);

  if (raw_fd < 0) {
    const int error_number = errno;
    return {
        SystemError{
            "device_open_failed",
            "open",
            "open",
            path,
            std::nullopt, // ioctlinvalid_device_path
            error_number, // error_number
            "failed to open V4L2 device",
            ErrorContext{},
        },
        std::nullopt,
    };
  }

  UniqueFd owned_fd{raw_fd, syscalls.close_fd, cleanup_failure_sink};

  struct stat opened_status {};
  if (syscalls.fstat_fd(owned_fd.get(), &opened_status) != 0) {
    const int error_number = errno;
    return {
        SystemError{
            "invalid_device_path",
            "path",
            "fstat",
            path,
            std::nullopt, // ioctl
            error_number,
            "failed to inspect opened V4L2 device",
            ErrorContext{},
        },
        std::nullopt,
    };
  }

  if (!S_ISCHR(opened_status.st_mode)) {
    return {
        SystemError{
            "invalid_device_path",
            "path",
            "validate_opened_device_type",
            path,
            std::nullopt, // ioctl
            std::nullopt,
            "opened path is not a character device",
            ErrorContext{},
        },
        std::nullopt,
    };
  }

  return {
      std::nullopt,
      std::move(owned_fd),
  };
}

V4l2QueryCapResult query_v4l2_capabilities(int fd,
                                           const V4l2Syscalls &syscalls) {
  v4l2_capability capability{};
  constexpr int max_eintr_retries = 3;
  int eintr_retries = 0;

  while (true) {
    const int result = syscalls.ioctl_device(fd, VIDIOC_QUERYCAP, &capability);

    if (result >= 0) {
      break;
    }

    // 必须在失败的系统调用之后立即保存。
    const int error_number = errno;

    if (error_number == EINTR && eintr_retries < max_eintr_retries) {
      ++eintr_retries;
      continue;
    }

    return {
        SystemError{
            "querycap_failed",
            "capability",
            "ioctl",
            "fd=" + std::to_string(fd),
            std::string{"VIDIOC_QUERYCAP"},
            error_number,
            "VIDIOC_QUERYCAP failed",
            ErrorContext{},
        },
        std::nullopt,
    };
  }

  // 支持节点独立能力时使用 device_caps，否则使用 capabilities。
  const std::uint32_t effective_caps =
      (capability.capabilities & V4L2_CAP_DEVICE_CAPS) != 0
          ? capability.device_caps
          : capability.capabilities;

  V4l2CapabilityObservation observation{

      copy_bounded_string(capability.driver),
      // 驱动名称

      copy_bounded_string(capability.card),
      // 设备名称

      copy_bounded_string(capability.bus_info),
      // 总线信息

      capability.version,
      // 驱动版本号

      capability.capabilities,
      // 整个设备的能力

      capability.device_caps,
      // 当前节点的能力

      effective_caps,
      // 最终使用的能力
  };
  return {
      std::nullopt,           // 查询成功，没有错误
      std::move(observation), // 将拥有独立数据的结果移入返回值
  };
}

V4l2FormatEnumerationResult
enumerate_v4l2_formats(int fd, const V4l2Syscalls &syscalls) {
  V4l2FormatEnumerationResult result;
  constexpr int max_eintr_retries = 3;

  constexpr std::uint32_t max_format_entries = 64U;
  for (std::uint32_t index = 0; index < max_format_entries; ++index) {
    v4l2_fmtdesc format{};
    int eintr_retries = 0;

    while (true) {
      format = {};
      format.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
      format.index = index;

      const int ioctl_result =
          syscalls.ioctl_device(fd, VIDIOC_ENUM_FMT, &format);

      if (ioctl_result >= 0) {
        break;
      }

      const int error_number = errno;

      if (error_number == EINTR && eintr_retries < max_eintr_retries) {
        ++eintr_retries;
        continue;
      }

      if (error_number == EINVAL) {
        return result;
      }

      return {
          SystemError{
              "format_enumeration_failed",
              "format",
              "ioctl",
              "fd=" + std::to_string(fd),
              std::string{"VIDIOC_ENUM_FMT"},
              error_number,
              "VIDIOC_ENUM_FMT failed",
              ErrorContext{
                  static_cast<int>(index),
                  std::nullopt,
                  std::nullopt,
              },
          },
          std::move(result.formats),
      };
    }

    result.formats.push_back(
        {format.pixelformat, fourcc_to_string(format.pixelformat),
         copy_bounded_string(format.description), format.flags});
  }
  return {
      SystemError{
          "format_enumeration_limit_reached",
          "format",
          "enumerate",
          "fd=" + std::to_string(fd),
          std::string{"VIDIOC_ENUM_FMT"},
          std::nullopt,
          "VIDIOC_ENUM_FMT reached the maximum entry limit",
          ErrorContext{
              max_format_entries,
              std::nullopt,
              std::nullopt,
          },
      },
      std::move(result.formats),
  };
}

V4l2FrameSizeEnumerationResult
enumerate_v4l2_frame_sizes(const int fd, const std::uint32_t pixel_format,
                           const V4l2Syscalls &syscalls) {
  V4l2FrameSizeEnumerationResult result;

  constexpr int max_eintr_retries = 3;
  constexpr std::uint32_t max_frame_size_entries = 64U;

  for (std::uint32_t index = 0; index < max_frame_size_entries; ++index) {
    v4l2_frmsizeenum frame_size{};
    int eintr_retries = 0;

    while (true) {
      // ioctl 可能修改结构体，所以每次重试前重新初始化。
      frame_size = {};
      frame_size.index = index;
      frame_size.pixel_format = pixel_format;

      const int ioctl_result =
          syscalls.ioctl_device(fd, VIDIOC_ENUM_FRAMESIZES, &frame_size);

      if (ioctl_result >= 0) {
        break;
      }

      // 必须紧跟失败的系统调用保存 errno。
      const int error_number = errno;

      if (error_number == EINTR && eintr_retries < max_eintr_retries) {
        ++eintr_retries;
        continue;
      }

      if (error_number == EINVAL) {
        return result;
      }

      return {
          SystemError{
              "frame_size_enumeration_failed",
              "frame_size",
              "ioctl",
              "fd=" + std::to_string(fd),
              std::string{"VIDIOC_ENUM_FRAMESIZES"},
              error_number,
              "VIDIOC_ENUM_FRAMESIZES failed",
              ErrorContext{
                  std::nullopt,
                  index,
                  std::nullopt,
              },
          },
          std::move(result.sizes),
      };
    }

    switch (frame_size.type) {
    case V4L2_FRMSIZE_TYPE_DISCRETE:
      result.sizes.push_back(V4l2FrameSizeObservation{
          V4l2FrameSizeKind::Discrete,
          frame_size.discrete.width,
          frame_size.discrete.height,
          std::nullopt,
          std::nullopt,
      });
      break;

    case V4L2_FRMSIZE_TYPE_STEPWISE:
      result.sizes.push_back(V4l2FrameSizeObservation{
          V4l2FrameSizeKind::Stepwise,
          std::nullopt,
          std::nullopt,
          V4l2UnsignedRange{
              frame_size.stepwise.min_width,
              frame_size.stepwise.max_width,
              frame_size.stepwise.step_width,
          },
          V4l2UnsignedRange{
              frame_size.stepwise.min_height,
              frame_size.stepwise.max_height,
              frame_size.stepwise.step_height,
          },
      });
      break;

    case V4L2_FRMSIZE_TYPE_CONTINUOUS:
      result.sizes.push_back(V4l2FrameSizeObservation{
          V4l2FrameSizeKind::Continuous,
          std::nullopt,
          std::nullopt,
          V4l2UnsignedRange{
              frame_size.stepwise.min_width,
              frame_size.stepwise.max_width,
              frame_size.stepwise.step_width,
          },
          V4l2UnsignedRange{
              frame_size.stepwise.min_height,
              frame_size.stepwise.max_height,
              frame_size.stepwise.step_height,
          },
      });
      break;

    default:
      return {
          SystemError{
              "unsupported_frame_size_type",
              "frame_size",
              "decode",
              "fd=" + std::to_string(fd),
              std::string{"VIDIOC_ENUM_FRAMESIZES"},
              std::nullopt,
              "frame size type is not implemented",
              ErrorContext{
                  std::nullopt,
                  index,
                  std::nullopt,
              },
          },
          std::move(result.sizes),
      };
    }
  }
  return {
      SystemError{
          "frame_size_enumeration_limit_reached",
          "frame_size",
          "enumerate",
          "fd=" + std::to_string(fd),
          std::string{"VIDIOC_ENUM_FRAMESIZES"},
          std::nullopt,
          "VIDIOC_ENUM_FRAMESIZES reached the maximum entry limit",
          ErrorContext{
              std::nullopt,
              max_frame_size_entries,
              std::nullopt,
          },
      },
      std::move(result.sizes),
  };
}

V4l2FrameIntervalEnumerationResult enumerate_v4l2_frame_intervals(
    const int fd, const std::uint32_t pixel_format, const std::uint32_t width,
    const std::uint32_t height, const V4l2Syscalls &syscalls) {
  V4l2FrameIntervalEnumerationResult result;

  constexpr int max_eintr_retries = 3;
  constexpr std::uint32_t max_interval_entries = 64U;

  for (std::uint32_t index = 0; index < max_interval_entries; ++index) {
    v4l2_frmivalenum frame_interval{};
    int eintr_retries = 0;

    while (true) {
      frame_interval = {};
      frame_interval.index = index;
      frame_interval.pixel_format = pixel_format;
      frame_interval.width = width;
      frame_interval.height = height;

      const int ioctl_result = syscalls.ioctl_device(
          fd, VIDIOC_ENUM_FRAMEINTERVALS, &frame_interval);

      if (ioctl_result >= 0) {
        break;
      }

      const int error_number = errno;

      if (error_number == EINTR && eintr_retries < max_eintr_retries) {
        ++eintr_retries;
        continue;
      }

      if (error_number == EINVAL) {
        return result;
      }

      return {
          SystemError{
              "frame_interval_enumeration_failed",
              "frame_interval",
              "ioctl",
              "fd=" + std::to_string(fd),
              std::string{"VIDIOC_ENUM_FRAMEINTERVALS"},
              error_number,
              "VIDIOC_ENUM_FRAMEINTERVALS failed",
              ErrorContext{
                  std::nullopt,
                  std::nullopt,
                  index,
              },
          },
          std::move(result.intervals),
      };
    }

    switch (frame_interval.type) {
    case V4L2_FRMIVAL_TYPE_DISCRETE: {
      if (frame_interval.discrete.denominator == 0U) {
        return {
            SystemError{
                "invalid_frame_interval",
                "frame_interval",
                "decode",
                "fd=" + std::to_string(fd),
                std::string{"VIDIOC_ENUM_FRAMEINTERVALS"},
                std::nullopt,
                "frame interval denominator must be positive",
                ErrorContext{
                    std::nullopt,
                    std::nullopt,
                    index,
                },
            },
            std::move(result.intervals),
        };
      }

      result.intervals.push_back(V4l2FrameIntervalObservation{
          V4l2FrameIntervalKind::Discrete,
          V4l2Rational{
              frame_interval.discrete.numerator,
              frame_interval.discrete.denominator,
          },
          std::nullopt,
      });
      break;
    }

    case V4L2_FRMIVAL_TYPE_STEPWISE:
    case V4L2_FRMIVAL_TYPE_CONTINUOUS: {
      const auto &range = frame_interval.stepwise;

      const bool has_zero_denominator = range.min.denominator == 0U ||
                                        range.max.denominator == 0U ||
                                        range.step.denominator == 0U;

      if (has_zero_denominator) {
        return {
            SystemError{
                "invalid_frame_interval",
                "frame_interval",
                "decode",
                "fd=" + std::to_string(fd),
                std::string{"VIDIOC_ENUM_FRAMEINTERVALS"},
                std::nullopt,
                "frame interval range denominator must be positive",
                ErrorContext{
                    std::nullopt,
                    std::nullopt,
                    index,
                },
            },
            std::move(result.intervals),
        };
      }

      const V4l2FrameIntervalKind kind =
          frame_interval.type == V4L2_FRMIVAL_TYPE_STEPWISE
              ? V4l2FrameIntervalKind::Stepwise
              : V4l2FrameIntervalKind::Continuous;

      result.intervals.push_back(V4l2FrameIntervalObservation{
          kind,
          std::nullopt,
          V4l2RationalRange{
              V4l2Rational{
                  range.min.numerator,
                  range.min.denominator,
              },
              V4l2Rational{
                  range.max.numerator,
                  range.max.denominator,
              },
              V4l2Rational{
                  range.step.numerator,
                  range.step.denominator,
              },
          },
      });
      break;
    }

    default:
      return {
          SystemError{
              "unsupported_frame_interval_type",
              "frame_interval",
              "decode",
              "fd=" + std::to_string(fd),
              std::string{"VIDIOC_ENUM_FRAMEINTERVALS"},
              std::nullopt,
              "unknown frame interval type",
              ErrorContext{
                  std::nullopt,
                  std::nullopt,
                  index,
              },
          },
          std::move(result.intervals),
      };
    }
  }

  return {
      SystemError{
          "frame_interval_enumeration_limit_reached",
          "frame_interval",
          "enumerate",
          "fd=" + std::to_string(fd),
          std::string{"VIDIOC_ENUM_FRAMEINTERVALS"},
          std::nullopt,
          "VIDIOC_ENUM_FRAMEINTERVALS reached the maximum entry limit",
          ErrorContext{
              std::nullopt,
              std::nullopt,
              max_interval_entries,
          },
      },
      std::move(result.intervals),
  };
}

} // namespace camcore::detail
