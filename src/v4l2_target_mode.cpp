#include "v4l2_probe.hpp"

#include <linux/videodev2.h>

#include <cstdint>
#include <optional>

namespace camcore::detail {

bool matches_target_v4l2_mode(const std::uint32_t pixel_format,
                              const V4l2FrameSizeObservation &size,
                              const V4l2FrameIntervalObservation &interval) {
  constexpr std::uint32_t target_width = 1280U;
  constexpr std::uint32_t target_height = 720U;
  constexpr std::uint32_t target_numerator = 1U;
  constexpr std::uint32_t target_denominator = 30U;

  const auto less_than = [](const V4l2Rational &lhs, const V4l2Rational &rhs) {
    return static_cast<std::uint64_t>(lhs.numerator) * rhs.denominator <
           static_cast<std::uint64_t>(rhs.numerator) * lhs.denominator;
  };

  if (pixel_format != V4L2_PIX_FMT_MJPEG) {
    return false;
  }

  bool size_matches = false;

  if (size.kind == V4l2FrameSizeKind::Discrete) {
    size_matches = size.width.has_value() && size.height.has_value() &&
                   *size.width == target_width && *size.height == target_height;
  } else if (size.kind == V4l2FrameSizeKind::Stepwise) {
    if (!size.width_range.has_value() || !size.height_range.has_value()) {
      return false;
    }

    const auto contains_integer = [](const V4l2UnsignedRange &range,
                                     const std::uint32_t target) {
      return range.step != 0U && target >= range.minimum &&
             target <= range.maximum &&
             (target - range.minimum) % range.step == 0U;
    };

    size_matches = contains_integer(*size.width_range, target_width) &&
                   contains_integer(*size.height_range, target_height);
  } else if (size.kind == V4l2FrameSizeKind::Continuous) {
    if (!size.width_range.has_value() || !size.height_range.has_value()) {
      return false;
    }

    const auto contains = [](const V4l2UnsignedRange &range,
                             const std::uint32_t target) {
      return target >= range.minimum && target <= range.maximum;
    };

    size_matches = contains(*size.width_range, target_width) &&
                   contains(*size.height_range, target_height);
  }

  if (!size_matches) {
    return false;
  }

  const V4l2Rational target_interval{
      target_numerator,
      target_denominator,
  };

  if (interval.kind == V4l2FrameIntervalKind::Discrete) {
    return interval.interval.has_value() &&
           interval.interval->numerator == target_numerator &&
           interval.interval->denominator == target_denominator;
  }

  if (interval.kind == V4l2FrameIntervalKind::Stepwise) {
    if (!interval.range.has_value()) {
      return false;
    }

    const auto &range = *interval.range;
    if (range.minimum.denominator == 0U || range.maximum.denominator == 0U ||
        range.step.denominator == 0U || range.step.numerator == 0U ||
        less_than(target_interval, range.minimum) ||
        less_than(range.maximum, target_interval)) {
      return false;
    }

    const std::uint64_t delta_numerator =
        static_cast<std::uint64_t>(target_interval.numerator) *
            range.minimum.denominator -
        static_cast<std::uint64_t>(range.minimum.numerator) *
            target_interval.denominator;

    const auto exact_quotient =
        [](const std::uint64_t dividend,
           const std::uint64_t divisor) -> std::optional<std::uint64_t> {
      if (divisor == 0U || dividend % divisor != 0U) {
        return std::nullopt;
      }
      return dividend / divisor;
    };

    const std::uint64_t scaled_delta = delta_numerator * range.step.denominator;
    const auto after_target_denominator =
        exact_quotient(scaled_delta, target_interval.denominator);
    if (!after_target_denominator.has_value()) {
      return false;
    }

    const auto after_minimum_denominator =
        exact_quotient(*after_target_denominator, range.minimum.denominator);
    if (!after_minimum_denominator.has_value()) {
      return false;
    }

    return exact_quotient(*after_minimum_denominator, range.step.numerator)
        .has_value();
  }

  if (interval.kind == V4l2FrameIntervalKind::Continuous) {
    if (!interval.range.has_value()) {
      return false;
    }

    const auto &range = *interval.range;
    if (range.minimum.denominator == 0U || range.maximum.denominator == 0U ||
        range.step.denominator == 0U ||
        less_than(target_interval, range.minimum) ||
        less_than(range.maximum, target_interval)) {
      return false;
    }

    return true;
  }

  return false;
}

V4l2TargetModeProbeResult probe_target_v4l2_mode(const int fd,
                                                 const V4l2Syscalls &syscalls) {
  const auto formats = enumerate_v4l2_formats(fd, syscalls);
  if (formats.error.has_value()) {
    return {V4l2TargetModeStatus::Unknown, formats.error};
  }

  const V4l2FrameIntervalObservation target_interval{
      V4l2FrameIntervalKind::Discrete,
      V4l2Rational{1U, 30U},
      std::nullopt,
  };

  for (const auto &format : formats.formats) {
    if (format.pixel_format != V4L2_PIX_FMT_MJPEG) {
      continue;
    }

    const auto sizes =
        enumerate_v4l2_frame_sizes(fd, format.pixel_format, syscalls);
    if (sizes.error.has_value()) {
      return {V4l2TargetModeStatus::Unknown, sizes.error};
    }

    for (const auto &size : sizes.sizes) {
      if (!matches_target_v4l2_mode(format.pixel_format, size,
                                    target_interval)) {
        continue;
      }

      const auto intervals = enumerate_v4l2_frame_intervals(
          fd, format.pixel_format, 1280U, 720U, syscalls);
      if (intervals.error.has_value()) {
        return {V4l2TargetModeStatus::Unknown, intervals.error};
      }

      for (const auto &interval : intervals.intervals) {
        if (matches_target_v4l2_mode(format.pixel_format, size, interval)) {
          return {V4l2TargetModeStatus::Present, std::nullopt};
        }
      }
    }
  }

  return {V4l2TargetModeStatus::Missing, std::nullopt};
}

} // namespace camcore::detail
