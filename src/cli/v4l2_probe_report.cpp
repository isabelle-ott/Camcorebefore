#include "v4l2_probe_report.hpp"

#include "capture/v4l2_probe.hpp"

#include <fcntl.h>
#include <linux/videodev2.h>

#include <string>
#include <vector>

namespace camcore::detail {

namespace {

nlohmann::json optional_index(const std::optional<std::size_t> &index) {
  return index.has_value() ? nlohmann::json(*index) : nullptr;
}

nlohmann::json error_to_json(const SystemError &error,
                             const std::string_view resource) {
  return {{"code", error.code},
          {"stage", error.stage},
          {"operation", error.operation},
          {"resource", resource},
          {"ioctl", error.ioctl.has_value() ? nlohmann::json(*error.ioctl)
                                            : nlohmann::json(nullptr)},
          {"errno", error.error_number.has_value()
                        ? nlohmann::json(*error.error_number)
                        : nlohmann::json(nullptr)},
          {"message", error.message},
          {"context",
           {{"format_index", optional_index(error.context.format_index)},
            {"size_index", optional_index(error.context.size_index)},
            {"interval_index", optional_index(error.context.interval_index)}}}};
}

bool has_capability(const std::uint32_t capabilities,
                    const std::uint32_t capability) noexcept {
  return (capabilities & capability) != 0U;
}

nlohmann::json
capability_to_json(const V4l2CapabilityObservation &observation) {
  return {
      {"driver", observation.driver},
      {"card", observation.card},
      {"bus_info", observation.bus_info},
      {"version", observation.version},
      {"raw_capabilities", observation.capabilities},
      {"raw_device_caps", observation.device_caps},
      {"effective_capabilities", observation.effective_caps},
      {"uses_device_caps",
       has_capability(observation.capabilities, V4L2_CAP_DEVICE_CAPS)},
      {"capture_single",
       has_capability(observation.effective_caps, V4L2_CAP_VIDEO_CAPTURE)},
      {"capture_multi",
       has_capability(observation.effective_caps,
                      V4L2_CAP_VIDEO_CAPTURE_MPLANE)},
      {"streaming",
       has_capability(observation.effective_caps, V4L2_CAP_STREAMING)},
  };
}

nlohmann::json capability_to_json(
    const std::optional<V4l2CapabilityObservation> &observation) {
  return observation.has_value() ? capability_to_json(*observation)
                                 : nlohmann::json(nullptr);
}

nlohmann::json optional_unsigned(
    const std::optional<std::uint32_t> &value) {
  return value.has_value() ? nlohmann::json(*value) : nlohmann::json(nullptr);
}

nlohmann::json intervals_to_json(
    const std::vector<V4l2FrameIntervalObservation> &observations) {
  nlohmann::json intervals = nlohmann::json::array();
  for (const auto &observation : observations) {
    if (observation.kind == V4l2FrameIntervalKind::Discrete) {
      const auto &value = observation.interval.value();
      intervals.push_back({{"kind", "discrete"},
                           {"interval", {{"numerator", value.numerator},
                                           {"denominator", value.denominator}}},
                           {"range", nullptr}});
      continue;
    }

    if (observation.kind == V4l2FrameIntervalKind::Stepwise ||
        observation.kind == V4l2FrameIntervalKind::Continuous) {
      const auto &range = observation.range.value();
      const auto rational_to_json = [](const V4l2Rational &value) {
        return nlohmann::json{{"numerator", value.numerator},
                              {"denominator", value.denominator}};
      };
      intervals.push_back(
          {{"kind", observation.kind == V4l2FrameIntervalKind::Stepwise
                         ? "stepwise"
                         : "continuous"},
           {"interval", nullptr},
           {"range", {{"min", rational_to_json(range.minimum)},
                       {"max", rational_to_json(range.maximum)},
                       {"step", rational_to_json(range.step)}}}});
    }
  }
  return intervals;
}

nlohmann::json frame_sizes_to_json(
    const std::vector<V4l2FrameSizeObservation> &observations,
    const std::vector<V4l2FrameIntervalObservation> &first_size_intervals) {
  nlohmann::json sizes = nlohmann::json::array();
  for (std::size_t index = 0; index < observations.size(); ++index) {
    const V4l2FrameSizeObservation &observation = observations[index];

    if (observation.kind == V4l2FrameSizeKind::Stepwise) {
      const auto& width = observation.width_range.value();
      const auto& height = observation.height_range.value();
      sizes.push_back({{"kind", "stepwise"},
                       {"width", nullptr},
                       {"height", nullptr},
                       {"range",
                        {
                            {"min_width", width.minimum},
                            {"max_width", width.maximum},
                            {"step_width", width.step},
                            {"min_height", height.minimum},
                            {"max_height", height.maximum},
                            {"step_height", height.step},
                        }},
                       {"intervals", index == 0U
                                         ? intervals_to_json(first_size_intervals)
                                         : nlohmann::json::array()}});
    }

    if (observation.kind == V4l2FrameSizeKind::Continuous) {
      const auto& width = observation.width_range.value();
      const auto& height = observation.height_range.value();
      sizes.push_back({{"kind", "continuous"},
                       {"width", nullptr},
                       {"height", nullptr},
                       {"range",
                        {
                            {"min_width", width.minimum},
                            {"max_width", width.maximum},
                            {"min_height", height.minimum},
                            {"max_height", height.maximum},
                        }},
                       {"intervals", nlohmann::json::array()}});
    }

    if (observation.kind != V4l2FrameSizeKind::Discrete) {
      continue;
    }


    sizes.push_back({{"kind", "discrete"},
                     {"width", optional_unsigned(observation.width)},
                     {"height", optional_unsigned(observation.height)},
                     {"range", nullptr},
                     {"intervals", index == 0U
                                       ? intervals_to_json(first_size_intervals)
                                       : nlohmann::json::array()}});
  }
  return sizes;
}

nlohmann::json
formats_to_json(
    const std::vector<V4l2FormatObservation> &observations,
    const std::vector<V4l2FrameSizeObservation> &first_format_sizes,
    const std::vector<V4l2FrameIntervalObservation> &first_size_intervals) {
  nlohmann::json formats = nlohmann::json::array();
  for (std::size_t index = 0; index < observations.size(); ++index) {
    const V4l2FormatObservation &observation = observations[index];
    formats.push_back({{"pixel_format", observation.fourcc},
                       {"fourcc_value", observation.pixel_format},
                       {"description", observation.description},
                       {"sizes", index == 0U
                                     ? frame_sizes_to_json(first_format_sizes,
                                                           first_size_intervals)
                                     : nlohmann::json::array()}});
  }
  return formats;
}

nlohmann::json make_report(const std::string_view device_path,
                           const std::string_view reason,
                           const std::optional<SystemError> &error,
                           const std::optional<V4l2CapabilityObservation>
                               &capability,
                           const std::vector<V4l2FormatObservation> &formats,
                           const std::vector<V4l2FrameSizeObservation>
                               &first_format_sizes,
                           const std::vector<V4l2FrameIntervalObservation>
                               &first_size_intervals) {
  nlohmann::json errors = nlohmann::json::array();
  if (error.has_value()) {
    errors.push_back(error_to_json(*error, device_path));
  }

  return {{"schema_version", 1},
          {"command", "probe"},
          {"probe_status", "unknown"},
          {"reason", reason},
          {"device",
           {{"requested", device_path},
            {"resolved_node", nullptr},
            {"open_flags", {"O_RDWR", "O_NONBLOCK", "O_CLOEXEC"}}}},
          {"querycap", capability_to_json(capability)},
          {"identity", nullptr},
          {"formats", formats_to_json(formats, first_format_sizes,
                                       first_size_intervals)},
          {"target",
           {{"pixel_format", "MJPG"},
            {"width", 1280},
            {"height", 720},
            {"interval", {{"numerator", 1}, {"denominator", 30}}},
            {"status", "unknown"},
            {"w3_compatibility", "unknown"}}},
          {"errors", std::move(errors)}};
}

int exit_code_for_error(const SystemError &error) noexcept {
  if (error.code == "invalid_device_path") {
    return 3;
  }
  if (error.code == "device_open_failed") {
    return 4;
  }
  return 5;
}

} // namespace

V4l2ProbeCliResult
probe_v4l2_device_report(const std::string_view device_path) {
  return probe_v4l2_device_report(device_path, system_v4l2_syscalls());
}

V4l2ProbeCliResult probe_v4l2_device_report(const std::string_view device_path,
                                            const V4l2Syscalls &syscalls) {
  const V4l2OpenResult open_result = open_v4l2_device(device_path, syscalls);
  if (open_result.error.has_value()) {
    const SystemError &error = *open_result.error;
    return {make_report(device_path, error.code, open_result.error, std::nullopt,
                        {}, {}, {}),
            exit_code_for_error(error)};
  }

  const V4l2QueryCapResult querycap_result =
      query_v4l2_capabilities(open_result.fd->get(), syscalls);
  if (querycap_result.error.has_value()) {
    const SystemError &error = *querycap_result.error;
    return {make_report(device_path, error.code, querycap_result.error,
                        std::nullopt, {}, {}, {}),
            exit_code_for_error(error)};
  }

  const V4l2FormatEnumerationResult format_result =
      enumerate_v4l2_formats(open_result.fd->get(), syscalls);
  if (format_result.error.has_value()) {
    const SystemError &error = *format_result.error;
    return {make_report(device_path, error.code, format_result.error,
                        querycap_result.observation, format_result.formats, {},
                        {}),
            exit_code_for_error(error)};
  }

  const V4l2FrameSizeEnumerationResult frame_size_result =
      format_result.formats.empty()
          ? V4l2FrameSizeEnumerationResult{}
          : enumerate_v4l2_frame_sizes(
                open_result.fd->get(),
                format_result.formats.front().pixel_format, syscalls);
  if (frame_size_result.error.has_value()) {
    const SystemError &error = *frame_size_result.error;
    return {make_report(device_path, error.code, frame_size_result.error,
                        querycap_result.observation, format_result.formats,
                        frame_size_result.sizes, {}),
            exit_code_for_error(error)};
  }

  const V4l2FrameIntervalEnumerationResult frame_interval_result =
      (!format_result.formats.empty() && !frame_size_result.sizes.empty() &&
       frame_size_result.sizes.front().kind == V4l2FrameSizeKind::Discrete &&
       frame_size_result.sizes.front().width.has_value() &&
       frame_size_result.sizes.front().height.has_value())
          ? enumerate_v4l2_frame_intervals(
                open_result.fd->get(), format_result.formats.front().pixel_format,
                *frame_size_result.sizes.front().width,
                *frame_size_result.sizes.front().height, syscalls)
          : V4l2FrameIntervalEnumerationResult{};
  if (frame_interval_result.error.has_value()) {
    const SystemError &error = *frame_interval_result.error;
    return {make_report(device_path, error.code, frame_interval_result.error,
                        querycap_result.observation, format_result.formats,
                        frame_size_result.sizes,
                        frame_interval_result.intervals),
            exit_code_for_error(error)};
  }

  return {make_report(device_path, "probe_incomplete", std::nullopt,
                      querycap_result.observation, format_result.formats,
                      frame_size_result.sizes,
                      frame_interval_result.intervals),
          5};
}

} // namespace camcore::detail
