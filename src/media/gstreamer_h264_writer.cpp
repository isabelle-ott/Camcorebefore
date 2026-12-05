#include "gstreamer_h264_writer.hpp"

#include <gst/app/gstappsrc.h>
#include <gst/gst.h>
#include <linux/videodev2.h>
#include <linux/fs.h>

#include <atomic>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <limits>
#include <string>
#include <thread>
#include <utility>
#include <vector>
#include <sys/syscall.h>
#include <unistd.h>

namespace camcore::detail {

namespace {

SystemError media_error(const std::string& code, const std::string& stage,
                        const std::string& operation,
                        const std::string& resource,
                        const std::string& message) {
  return {code, stage, operation, resource, std::nullopt, std::nullopt,
          message, ErrorContext{}};
}

class Pipeline final {
public:
  Pipeline(GstElement* pipeline, GstElement* appsrc, GstBus* bus) noexcept
      : pipeline_{pipeline}, appsrc_{appsrc}, bus_{bus} {}

  ~Pipeline() noexcept {
    if (bus_ != nullptr) {
      gst_object_unref(bus_);
    }
    if (pipeline_ != nullptr) {
      (void)gst_element_set_state(pipeline_, GST_STATE_NULL);
      gst_object_unref(pipeline_);
    }
  }

  Pipeline(const Pipeline&) = delete;
  Pipeline& operator=(const Pipeline&) = delete;

  [[nodiscard]] GstElement* element() const noexcept { return pipeline_; }
  [[nodiscard]] GstAppSrc* appsrc() const noexcept {
    return GST_APP_SRC(appsrc_);
  }
  [[nodiscard]] GstBus* bus() const noexcept { return bus_; }

  [[nodiscard]] bool shutdown() noexcept {
    if (pipeline_ == nullptr || shutdown_succeeded_) {
      return true;
    }
    const bool succeeded =
        gst_element_set_state(pipeline_, GST_STATE_NULL) !=
        GST_STATE_CHANGE_FAILURE;
    // Only remember a successful transition.  If the first attempt fails,
    // fail_writer (and the destructor) must be allowed to retry and preserve
    // the cleanup error instead of treating the failed attempt as complete.
    shutdown_succeeded_ = succeeded;
    return succeeded;
  }

private:
  GstElement* pipeline_{nullptr};
  GstElement* appsrc_{nullptr};
  GstBus* bus_{nullptr};
  bool shutdown_succeeded_{false};
};

struct PipelineBuildResult final {
  std::optional<Pipeline> pipeline;
  std::optional<SystemError> error;
};

void unref_created_elements(const std::vector<GstElement*>& elements) noexcept {
  for (GstElement* const element : elements) {
    if (element != nullptr) {
      gst_object_unref(element);
    }
  }
}

PipelineBuildResult build_pipeline(const H264WriterOptions& options,
                                   const std::string& temporary_path) {
  GstElement* const pipeline = gst_pipeline_new("camcore-h264-writer");
  if (pipeline == nullptr) {
    return {std::nullopt,
            media_error("gstreamer_pipeline_create_failed",
                        "create_pipeline", "gst_pipeline_new", "pipeline",
                        "failed to create GStreamer pipeline")};
  }

  const std::vector<std::pair<const char*, const char*>> specifications{
      {"appsrc", "source"},       {"jpegparse", "jpeg-parser"},
      {"jpegdec", "jpeg-decoder"}, {"videoconvert", "converter"},
      {"capsfilter", "raw-caps"}, {options.encoder_factory.c_str(), "encoder"},
      {"h264parse", "h264-parser"}, {"mp4mux", "muxer"},
      {"filesink", "file-sink"},
  };
  std::vector<GstElement*> elements;
  elements.reserve(specifications.size());
  for (const auto& specification : specifications) {
    GstElement* const element =
        gst_element_factory_make(specification.first, specification.second);
    if (element == nullptr) {
      unref_created_elements(elements);
      gst_object_unref(pipeline);
      return {std::nullopt,
              media_error("gstreamer_element_missing", "create_pipeline",
                          "gst_element_factory_make", specification.first,
                          "required GStreamer element is unavailable")};
    }
    elements.push_back(element);
  }

  GstElement* const appsrc = elements[0];
  GstElement* const raw_caps_filter = elements[4];
  GstElement* const encoder = elements[5];
  GstElement* const file_sink = elements[8];

  GstCaps* const input_caps = gst_caps_new_simple(
      "image/jpeg", "width", G_TYPE_INT, static_cast<int>(options.width),
      "height", G_TYPE_INT, static_cast<int>(options.height), "framerate",
      GST_TYPE_FRACTION, static_cast<int>(options.framerate_numerator),
      static_cast<int>(options.framerate_denominator), nullptr);
  GstCaps* const raw_caps = gst_caps_new_simple(
      "video/x-raw", "format", G_TYPE_STRING, "I420", nullptr);
  if (input_caps == nullptr || raw_caps == nullptr) {
    if (input_caps != nullptr) {
      gst_caps_unref(input_caps);
    }
    if (raw_caps != nullptr) {
      gst_caps_unref(raw_caps);
    }
    unref_created_elements(elements);
    gst_object_unref(pipeline);
    return {std::nullopt,
            media_error("gstreamer_caps_create_failed", "create_pipeline",
                        "gst_caps_new_simple", "caps",
                        "failed to create input or raw-video caps")};
  }

  gst_app_src_set_caps(GST_APP_SRC(appsrc), input_caps);
  gst_caps_unref(input_caps);
  g_object_set(G_OBJECT(raw_caps_filter), "caps", raw_caps, nullptr);
  gst_caps_unref(raw_caps);

  g_object_set(G_OBJECT(appsrc), "format", GST_FORMAT_TIME, "stream-type",
               GST_APP_STREAM_TYPE_STREAM, "is-live", TRUE, "block", FALSE,
               "emit-signals", FALSE, "max-buffers",
               static_cast<guint64>(options.appsrc_max_buffers), "max-bytes",
               static_cast<guint64>(options.appsrc_max_bytes), nullptr);
  g_object_set(G_OBJECT(file_sink), "location", temporary_path.c_str(), "sync",
               FALSE, "async", FALSE, nullptr);
  if (options.encoder_factory == "x264enc") {
    g_object_set(G_OBJECT(encoder), "bitrate", static_cast<guint>(2000U),
                 "key-int-max",
                 static_cast<guint>(options.framerate_numerator), "bframes",
                 static_cast<guint>(0U), nullptr);
  }

  gst_bin_add_many(GST_BIN(pipeline), elements[0], elements[1], elements[2],
                   elements[3], elements[4], elements[5], elements[6],
                   elements[7], elements[8], nullptr);
  if (!gst_element_link_many(elements[0], elements[1], elements[2], elements[3],
                             elements[4], elements[5], elements[6], elements[7],
                             elements[8], nullptr)) {
    gst_object_unref(pipeline);
    return {std::nullopt,
            media_error("gstreamer_element_link_failed", "create_pipeline",
                        "gst_element_link_many", "pipeline",
                        "failed to link H.264 writer elements")};
  }

  GstBus* const bus = gst_element_get_bus(pipeline);
  if (bus == nullptr) {
    gst_object_unref(pipeline);
    return {std::nullopt,
            media_error("gstreamer_bus_missing", "create_pipeline",
                        "gst_element_get_bus", "pipeline",
                        "pipeline returned no message bus")};
  }
  return {std::optional<Pipeline>{std::in_place, pipeline, appsrc, bus},
          std::nullopt};
}

std::optional<SystemError> validate_options(const H264WriterOptions& options) {
  constexpr std::uint32_t maximum_dimension = 16384U;
  constexpr std::uint32_t maximum_rate_component = 1000U;
  if (options.output_path.empty() || options.encoder_factory.empty() ||
      options.width == 0U || options.width > maximum_dimension ||
      options.height == 0U || options.height > maximum_dimension ||
      options.framerate_numerator == 0U ||
      options.framerate_numerator > maximum_rate_component ||
      options.framerate_denominator == 0U ||
      options.framerate_denominator > maximum_rate_component ||
      options.appsrc_max_buffers == 0U || options.appsrc_max_bytes == 0U ||
      options.state_timeout.count() < 0 || options.push_timeout.count() < 0 ||
      options.eos_timeout.count() < 0) {
    return media_error("gstreamer_writer_options_invalid", "validate_writer",
                       "validate", "options",
                       "writer options are outside the supported range");
  }

  const std::filesystem::path output{options.output_path};
  const std::filesystem::path parent =
      output.parent_path().empty() ? std::filesystem::path{"."}
                                   : output.parent_path();
  std::error_code filesystem_error;
  if (!std::filesystem::is_directory(parent, filesystem_error) ||
      filesystem_error) {
    return media_error("gstreamer_output_directory_invalid", "validate_writer",
                       "stat", parent.string(),
                       "output directory does not exist or is not a directory");
  }
  if (std::filesystem::exists(output, filesystem_error) || filesystem_error) {
    return media_error("gstreamer_output_exists", "validate_writer", "stat",
                       output.string(),
                       "refusing to overwrite an existing output file");
  }
  return std::nullopt;
}

std::string make_temporary_path(const std::string& output_path) {
  static std::atomic<std::uint64_t> counter{0U};
  return output_path + ".camcore.tmp." + std::to_string(::getpid()) + "." +
         std::to_string(counter.fetch_add(1U));
}

std::optional<SystemError> reserve_temporary_path(const std::string& path) {
  // O_EXCL makes the temporary name an actual reservation rather than a
  // check-then-create race.  The filesink will open this already-reserved
  // name later in the same directory.
  const int descriptor = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL |
                                               O_CLOEXEC,
                                0600);
  if (descriptor < 0) {
    const int error_number = errno;
    return media_error("gstreamer_temp_output_reserve_failed", "validate_writer",
                       "open", path, std::strerror(error_number));
  }
  if (::close(descriptor) != 0) {
    const int error_number = errno;
    std::error_code ignored;
    (void)std::filesystem::remove(path, ignored);
    return media_error("gstreamer_temp_output_reserve_close_failed",
                       "validate_writer", "close", path,
                       std::strerror(error_number));
  }
  return std::nullopt;
}

std::optional<SystemError> publish_without_replace(
    const std::string& temporary_path, const std::string& output_path) {
#if defined(SYS_renameat2) && defined(RENAME_NOREPLACE)
  if (::syscall(SYS_renameat2, AT_FDCWD, temporary_path.c_str(), AT_FDCWD,
                output_path.c_str(), RENAME_NOREPLACE) == 0) {
    return std::nullopt;
  }
  const int error_number = errno;
  return media_error("gstreamer_output_publish_failed", "finalize_media",
                     "renameat2", output_path,
                     std::strerror(error_number));
#else
  return media_error("gstreamer_output_publish_unsupported", "finalize_media",
                     "renameat2", output_path,
                     "atomic no-replace output publish is unavailable");
#endif
}

void drain_queue(BoundedFrameQueue& queue) noexcept {
  queue.close();
  while (true) {
    auto item = queue.try_pop();
    if (item.status != FrameQueuePopStatus::Item) {
      return;
    }
    if (item.lease.has_value()) {
      item.lease->release();
    }
  }
}

std::optional<SystemError> request_capture_stop(
    const MediaStopRequest& request_stop) noexcept {
  if (!request_stop) {
    return std::nullopt;
  }
  try {
    return request_stop();
  } catch (...) {
    return media_error("media_stop_request_failed", "cleanup_writer",
                       "request_stop", "capture_producer",
                       "capture stop callback threw an exception");
  }
}

std::optional<SystemError> remove_temporary_file(
    const std::string& path) noexcept {
  std::error_code error;
  const bool existed = std::filesystem::exists(path, error);
  if (error) {
    return media_error("gstreamer_temp_stat_failed", "cleanup_writer", "stat",
                       path, error.message());
  }
  if (!existed) {
    return std::nullopt;
  }
  (void)std::filesystem::remove(path, error);
  if (error) {
    return media_error("gstreamer_temp_remove_failed", "cleanup_writer",
                       "remove", path, error.message());
  }
  return std::nullopt;
}

SystemError bus_error(GstMessage* const message) {
  GError* error = nullptr;
  gchar* debug = nullptr;
  gst_message_parse_error(message, &error, &debug);
  std::string description =
      error != nullptr && error->message != nullptr ? error->message
                                                    : "unknown bus error";
  if (debug != nullptr && *debug != '\0') {
    description += "; debug=";
    description += debug;
  }
  if (error != nullptr) {
    g_error_free(error);
  }
  g_free(debug);
  return media_error("gstreamer_bus_error", "write_media", "bus", "pipeline",
                     description);
}

std::optional<SystemError> pop_bus_error(GstBus* const bus) {
  if (bus == nullptr) {
    return media_error("gstreamer_bus_missing", "write_media", "bus",
                       "pipeline", "pipeline returned no message bus");
  }
  GstMessage* const message =
      gst_bus_pop_filtered(bus, static_cast<GstMessageType>(GST_MESSAGE_ERROR));
  if (message == nullptr) {
    return std::nullopt;
  }
  SystemError error = bus_error(message);
  gst_message_unref(message);
  return error;
}

std::optional<SystemError> wait_for_appsrc_capacity(
    Pipeline& pipeline, const BoundedFrameQueue& queue,
    const H264WriterOptions& options,
    const std::size_t frame_size) {
  if (frame_size > options.appsrc_max_bytes) {
    return media_error("gstreamer_frame_exceeds_appsrc_limit", "push_frame",
                       "validate", "appsrc",
                       "frame is larger than the bounded appsrc byte limit");
  }

  const auto deadline =
      std::chrono::steady_clock::now() + options.push_timeout;
  constexpr auto capacity_poll_interval = std::chrono::milliseconds{10};
  while (true) {
    const auto asynchronous_error = pop_bus_error(pipeline.bus());
    if (asynchronous_error.has_value()) {
      return asynchronous_error;
    }

    const guint64 queued_buffers =
        gst_app_src_get_current_level_buffers(pipeline.appsrc());
    const guint64 queued_bytes =
        gst_app_src_get_current_level_bytes(pipeline.appsrc());
    const guint64 frame_bytes = static_cast<guint64>(frame_size);
    const guint64 maximum_bytes =
        static_cast<guint64>(options.appsrc_max_bytes);
    if (queued_buffers < options.appsrc_max_buffers &&
        queued_bytes <= maximum_bytes - frame_bytes) {
      return std::nullopt;
    }
    // Queue closure is the producer's cancellation signal.  Check it only
    // after determining that capacity is actually unavailable: a closed queue
    // may still contain the final lease(s) that must be flushed to EOS.
    if (queue.closed()) {
      return media_error("gstreamer_push_cancelled", "push_frame",
                         "wait_for_capacity", "queue",
                         "frame queue closed while waiting for appsrc capacity");
    }
    if (std::chrono::steady_clock::now() >= deadline) {
      return media_error("gstreamer_push_timeout", "push_frame",
                         "wait_for_capacity", "appsrc",
                         "timed out waiting for bounded appsrc capacity");
    }
    std::this_thread::sleep_for(capacity_poll_interval);
  }
}

H264WriterResult fail_writer(BoundedFrameQueue& queue, Pipeline* pipeline,
                             const std::string& temporary_path,
                             const std::size_t pushed, SystemError error,
                             const MediaStopRequest& request_stop) {
  std::optional<SystemError> cleanup_error = request_capture_stop(request_stop);
  drain_queue(queue);
  if (pipeline != nullptr && !pipeline->shutdown() &&
      !cleanup_error.has_value()) {
    cleanup_error.emplace(media_error(
        "gstreamer_null_state_failed", "cleanup_writer", "set_state",
        "pipeline", "failed to set pipeline to NULL"));
  }
  const auto remove_error = remove_temporary_file(temporary_path);
  if (!cleanup_error.has_value() && remove_error.has_value()) {
    cleanup_error.emplace(*remove_error);
  }
  return {H264WriterStatus::Error, pushed, std::move(error),
          std::move(cleanup_error)};
}

}  // namespace

H264WriterResult write_h264_mp4(BoundedFrameQueue& queue,
                                const H264WriterOptions& options,
                                MediaStopRequest request_stop) {
  gst_init(nullptr, nullptr);
  const auto option_error = validate_options(options);
  if (option_error.has_value()) {
    auto cleanup_error = request_capture_stop(request_stop);
    drain_queue(queue);
    return {H264WriterStatus::Error, 0U, option_error,
            std::move(cleanup_error)};
  }

  const std::string temporary_path = make_temporary_path(options.output_path);
  const auto temporary_reservation_error =
      reserve_temporary_path(temporary_path);
  if (temporary_reservation_error.has_value()) {
    auto cleanup_error = request_capture_stop(request_stop);
    drain_queue(queue);
    return {H264WriterStatus::Error, 0U,
            temporary_reservation_error,
            std::move(cleanup_error)};
  }

  auto built = build_pipeline(options, temporary_path);
  if (built.error.has_value() || !built.pipeline.has_value()) {
    const SystemError error = built.error.value_or(media_error(
        "gstreamer_pipeline_missing", "create_pipeline", "validate",
        "pipeline", "pipeline builder returned no pipeline"));
    return fail_writer(queue, nullptr, temporary_path, 0U, error,
                       request_stop);
  }
  Pipeline& pipeline = *built.pipeline;

  if (gst_element_set_state(pipeline.element(), GST_STATE_PLAYING) ==
      GST_STATE_CHANGE_FAILURE) {
    return fail_writer(
        queue, &pipeline, temporary_path, 0U,
        media_error("gstreamer_play_failed", "start_pipeline", "set_state",
                    "pipeline", "failed to set pipeline to PLAYING"),
        request_stop);
  }
  const GstClockTime state_timeout =
      static_cast<GstClockTime>(options.state_timeout.count()) * GST_MSECOND;
  const GstStateChangeReturn state_result =
      gst_element_get_state(pipeline.element(), nullptr, nullptr, state_timeout);
  if (state_result == GST_STATE_CHANGE_FAILURE ||
      state_result == GST_STATE_CHANGE_ASYNC) {
    const char* const code = state_result == GST_STATE_CHANGE_ASYNC
                                 ? "gstreamer_state_timeout"
                                 : "gstreamer_state_failed";
    return fail_writer(
        queue, &pipeline, temporary_path, 0U,
        media_error(code, "start_pipeline", "get_state", "pipeline",
                    "pipeline did not reach a usable playing state"),
        request_stop);
  }

  const GstClockTime frame_duration = gst_util_uint64_scale(
      GST_SECOND, options.framerate_denominator,
      options.framerate_numerator);
  // A timed queue wait keeps the consumer responsive to asynchronous
  // GStreamer bus errors even when the camera is temporarily silent.  The
  // interval is deliberately short compared with the state/EOS timeouts but
  // long enough not to spin a CPU when no frame is available.
  constexpr auto queue_poll_interval = std::chrono::milliseconds{100};
  std::size_t pushed = 0U;
  while (true) {
    if (options.target_frames != 0U && pushed >= options.target_frames) {
      const auto stop_error = request_capture_stop(request_stop);
      queue.close();
      drain_queue(queue);
      if (stop_error.has_value()) {
        return fail_writer(queue, &pipeline, temporary_path, pushed,
                           *stop_error, {});
      }
      break;
    }
    auto item = queue.wait_pop_for(queue_poll_interval);
    if (item.status == FrameQueuePopStatus::Empty) {
      const auto asynchronous_error = pop_bus_error(pipeline.bus());
      if (asynchronous_error.has_value()) {
        return fail_writer(queue, &pipeline, temporary_path, pushed,
                           *asynchronous_error, request_stop);
      }
      continue;
    }
    if (item.status == FrameQueuePopStatus::Closed) {
      break;
    }
    if (item.status != FrameQueuePopStatus::Item || !item.lease.has_value()) {
      continue;
    }

    FrameLease& lease = *item.lease;
    const FrameMetadata& metadata = lease.metadata();
    if (!lease.valid() || lease.data() == nullptr || lease.size() == 0U ||
        metadata.bytes_used != lease.size() ||
        metadata.width != options.width || metadata.height != options.height ||
        metadata.pixel_format != V4L2_PIX_FMT_MJPEG) {
      lease.release();
      return fail_writer(
          queue, &pipeline, temporary_path, pushed,
          media_error("gstreamer_frame_invalid", "push_frame", "validate",
                      "frame_lease",
                      "frame metadata or payload does not match input caps"),
          request_stop);
    }

    const auto capacity_error =
        wait_for_appsrc_capacity(pipeline, queue, options, lease.size());
    if (capacity_error.has_value()) {
      lease.release();
      if (capacity_error->code == "gstreamer_push_cancelled") {
        // Keep already-pushed frames and finish them with EOS.  The producer
        // has closed the queue, so no future frame can make this wait useful.
        break;
      }
      return fail_writer(queue, &pipeline, temporary_path, pushed,
                         *capacity_error, request_stop);
    }

    GstBuffer* const buffer =
        gst_buffer_new_allocate(nullptr, lease.size(), nullptr);
    if (buffer == nullptr) {
      lease.release();
      return fail_writer(
          queue, &pipeline, temporary_path, pushed,
          media_error("gstreamer_buffer_allocation_failed", "push_frame",
                      "gst_buffer_new_allocate", "GstBuffer",
                      "failed to allocate GStreamer input buffer"),
          request_stop);
    }
    const gsize copied = gst_buffer_fill(buffer, 0U, lease.data(), lease.size());
    if (copied != lease.size()) {
      gst_buffer_unref(buffer);
      lease.release();
      return fail_writer(
          queue, &pipeline, temporary_path, pushed,
          media_error("gstreamer_buffer_copy_failed", "push_frame",
                      "gst_buffer_fill", "GstBuffer",
                      "failed to copy complete frame into GStreamer buffer"),
          request_stop);
    }
    GST_BUFFER_PTS(buffer) =
        static_cast<GstClockTime>(pushed) * frame_duration;
    GST_BUFFER_DURATION(buffer) = frame_duration;

    // gst_app_src_push_buffer takes ownership of buffer for every return code.
    const GstFlowReturn flow = gst_app_src_push_buffer(pipeline.appsrc(), buffer);
    lease.release();
    if (flow != GST_FLOW_OK) {
      return fail_writer(
          queue, &pipeline, temporary_path, pushed,
          media_error("gstreamer_push_failed", "push_frame", "push_buffer",
                      "appsrc", gst_flow_get_name(flow)),
          request_stop);
    }
    ++pushed;

    if (options.target_frames != 0U && pushed >= options.target_frames) {
      const auto stop_error = request_capture_stop(request_stop);
      queue.close();
      drain_queue(queue);
      if (stop_error.has_value()) {
        return fail_writer(queue, &pipeline, temporary_path, pushed,
                           *stop_error, {});
      }
      break;
    }

    const auto asynchronous_error = pop_bus_error(pipeline.bus());
    if (asynchronous_error.has_value()) {
      return fail_writer(queue, &pipeline, temporary_path, pushed,
                         *asynchronous_error, request_stop);
    }
  }

  if (pushed == 0U) {
    return fail_writer(
        queue, &pipeline, temporary_path, pushed,
        media_error("gstreamer_no_frames", "finalize_media", "validate",
                    "appsrc", "no frames were pushed to the media pipeline"),
        request_stop);
  }
  const GstFlowReturn eos_result = gst_app_src_end_of_stream(pipeline.appsrc());
  if (eos_result != GST_FLOW_OK) {
    return fail_writer(
        queue, &pipeline, temporary_path, pushed,
        media_error("gstreamer_eos_send_failed", "finalize_media", "end_of_stream",
                    "appsrc", gst_flow_get_name(eos_result)),
        request_stop);
  }

  const GstClockTime eos_timeout =
      static_cast<GstClockTime>(options.eos_timeout.count()) * GST_MSECOND;
  GstMessage* const terminal_message = gst_bus_timed_pop_filtered(
      pipeline.bus(), eos_timeout,
      static_cast<GstMessageType>(GST_MESSAGE_ERROR | GST_MESSAGE_EOS));
  if (terminal_message == nullptr) {
    return fail_writer(
        queue, &pipeline, temporary_path, pushed,
        media_error("gstreamer_eos_timeout", "finalize_media", "wait_bus",
                    "pipeline", "timed out waiting for muxer EOS"),
        request_stop);
  }
  if (GST_MESSAGE_TYPE(terminal_message) == GST_MESSAGE_ERROR) {
    const SystemError error = bus_error(terminal_message);
    gst_message_unref(terminal_message);
    return fail_writer(queue, &pipeline, temporary_path, pushed, error,
                       request_stop);
  }
  gst_message_unref(terminal_message);

  if (!pipeline.shutdown()) {
    return fail_writer(
        queue, &pipeline, temporary_path, pushed,
        media_error("gstreamer_null_state_failed", "finalize_media",
                    "set_state", "pipeline",
                    "failed to stop pipeline after EOS"),
        request_stop);
  }

  const std::filesystem::path temporary{temporary_path};
  std::error_code filesystem_error;
  const bool nonempty = std::filesystem::is_regular_file(temporary,
                                                          filesystem_error) &&
                        !filesystem_error &&
                        std::filesystem::file_size(temporary, filesystem_error) >
                            0U &&
                        !filesystem_error;
  if (!nonempty) {
    return fail_writer(
        queue, &pipeline, temporary_path, pushed,
        media_error("gstreamer_output_invalid", "finalize_media", "stat",
                    temporary_path,
                    "muxer did not produce a non-empty regular file"),
        request_stop);
  }

  // Linux renameat2(RENAME_NOREPLACE) atomically commits the finalized file
  // while refusing to overwrite a destination created after initial
  // validation.  Unlike link()+unlink(), success cannot leave two names if a
  // later cleanup operation fails.
  const auto publish_error =
      publish_without_replace(temporary_path, options.output_path);
  if (publish_error.has_value()) {
    return fail_writer(
        queue, &pipeline, temporary_path, pushed,
        *publish_error,
        request_stop);
  }
  return {H264WriterStatus::Completed, pushed, std::nullopt, std::nullopt};
}

}  // namespace camcore::detail
