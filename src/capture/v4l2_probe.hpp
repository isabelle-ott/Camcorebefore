#pragma once

#include "platform/unique_fd.hpp"
#include "v4l2_syscalls.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace camcore::detail {

struct ErrorContext final {
  std::optional<std::size_t> format_index;
  std::optional<std::size_t> size_index;
  std::optional<std::size_t> interval_index;
};

struct SystemError final {
  const std::string code;
  const std::string stage;
  const std::string operation;
  const std::string resource;
  const std::optional<std::string> ioctl;
  const std::optional<int> error_number;
  const std::string message;
  const ErrorContext context;
};

struct V4l2OpenResult final {
  std::optional<SystemError> error;
  std::optional<UniqueFd> fd;
};

[[nodiscard]] std::optional<SystemError>
validate_direct_v4l2_device_path(std::string_view device_path);

struct V4l2CapabilityObservation final {
  std::string driver;             // 驱动名称
  std::string card;               // 设备名称
  std::string bus_info;           // 总线信息
  std::uint32_t version{};        // 驱动版本号
  std::uint32_t capabilities{};   // 整个设备的能力位掩码
  std::uint32_t device_caps{};    // 当前设备节点的能力位掩码
  std::uint32_t effective_caps{}; // 实际用于判断的有效能力位掩码
};

struct V4l2QueryCapResult final {
  std::optional<SystemError> error; // 查询错误（无错误时为空）
  std::optional<V4l2CapabilityObservation>
      observation; // 查询得到的设备能力（无结果时为空）
};

struct V4l2FormatObservation final {
  std::uint32_t pixel_format{};
  std::string fourcc;
  std::string description;
  std::uint32_t flags{};
};

struct V4l2FormatEnumerationResult final {
  std::optional<SystemError> error;
  std::vector<V4l2FormatObservation> formats;
};

enum class V4l2FrameSizeKind {
  Discrete,
  Stepwise,
  Continuous,
};

struct V4l2UnsignedRange final {
  std::uint32_t minimum{};
  std::uint32_t maximum{};
  std::uint32_t step{};
};

struct V4l2FrameSizeObservation final {
  V4l2FrameSizeKind kind{V4l2FrameSizeKind::Discrete};

  std::optional<std::uint32_t> width;
  std::optional<std::uint32_t> height;

  std::optional<V4l2UnsignedRange> width_range;
  std::optional<V4l2UnsignedRange> height_range;
};

struct V4l2FrameSizeEnumerationResult final {
  std::optional<SystemError> error;
  std::vector<V4l2FrameSizeObservation> sizes;
};

enum class V4l2FrameIntervalKind {
  Discrete,
  Stepwise,
  Continuous,
};

struct V4l2Rational final {
  std::uint32_t numerator{};
  std::uint32_t denominator{};
};

struct V4l2RationalRange final {
  V4l2Rational minimum;
  V4l2Rational maximum;
  V4l2Rational step;
};

struct V4l2FrameIntervalObservation final {
  V4l2FrameIntervalKind kind{V4l2FrameIntervalKind::Discrete};

  std::optional<V4l2Rational> interval;
  std::optional<V4l2RationalRange> range;
};

struct V4l2FrameIntervalEnumerationResult final {
  std::optional<SystemError> error;
  std::vector<V4l2FrameIntervalObservation> intervals;
};

enum class V4l2TargetModeStatus {
  Present,
  Missing,
  Unknown,
};

struct V4l2TargetModeProbeResult final {
  V4l2TargetModeStatus status{V4l2TargetModeStatus::Unknown};
  std::optional<SystemError> error;
};

[[nodiscard]] V4l2OpenResult
open_v4l2_device(std::string_view device_path, const V4l2Syscalls &syscalls,
                 UniqueFd::CleanupFailureSink cleanup_failure_sink = nullptr);

[[nodiscard]] V4l2QueryCapResult
query_v4l2_capabilities(int fd, const V4l2Syscalls &syscalls);

[[nodiscard]] V4l2FormatEnumerationResult
enumerate_v4l2_formats(int fd, const V4l2Syscalls &syscalls);

[[nodiscard]] V4l2FrameSizeEnumerationResult
enumerate_v4l2_frame_sizes(int fd, std::uint32_t pixel_format,
                           const V4l2Syscalls &syscalls);

[[nodiscard]] V4l2FrameIntervalEnumerationResult
enumerate_v4l2_frame_intervals(int fd, std::uint32_t pixel_format,
                               std::uint32_t width, std::uint32_t height,
                               const V4l2Syscalls &syscalls);

[[nodiscard]] bool
matches_target_v4l2_mode(std::uint32_t pixel_format,
                         const V4l2FrameSizeObservation &size,
                         const V4l2FrameIntervalObservation &interval);

[[nodiscard]] V4l2TargetModeProbeResult
probe_target_v4l2_mode(int fd, const V4l2Syscalls &syscalls);

} // namespace camcore::detail
