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

// 将媒体处理过程中发生的错误封装成 SystemError，供调用方检查和报告。
SystemError media_error(
    const std::string& code,       // 错误标识，如 gstreamer_frame_invalid
    const std::string& stage,      // 出错阶段，如推送图像帧
    const std::string& operation,  // 出错时执行的操作，如校验帧数据
    const std::string& resource,   // 涉及的资源，如帧租约或文件路径
    const std::string& message) {  // 具体的错误描述
  // 按 SystemError 成员的声明顺序初始化各字段。
  return {code, stage, operation, resource,
          std::nullopt,     // ioctl 留空，不指定设备控制命令
          std::nullopt,     // error_number 留空，不单独记录系统错误码
          message,
          ErrorContext{}};  // 格式、分辨率和帧间隔的索引均为空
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
    // 仅当管线成功切换到关闭状态时才标记为已关闭。
    // 首次切换失败后，fail_writer 和析构函数仍可重试，
    // 同时保留清理错误，避免把失败的尝试当作已完成的清理。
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



//GstPad:指向当前被监控的接口
//GstPadProbeInfo:指向当前探针的数据信息
//gpointer：指向用户自定义的数据
GstPadProbeReturn ensure_buffer_duration(
  GstPad* pad,
  GstPadProbeInfo* info,
  gpointer user_data){

  (void)pad;
  // 获取当前经过探针的缓冲区
  GstBuffer* buffer = GST_PAD_PROBE_INFO_BUFFER(info);

  // 没有缓冲区时直接放行
  if (buffer == nullptr) {
     return GST_PAD_PROBE_OK;
  }

  if(!GST_BUFFER_DURATION_IS_VALID(buffer) || GST_BUFFER_DURATION(buffer) == 0U){
    //为什么这里已经获取了buffer的指针，还是不能够直接修改，一个Gstreamer的缓冲区有可能被多个组件持有，所以直接修改会影响
    const auto* default_duration = static_cast<const GstClockTime*>(user_data);//这里不使用局部变量的原因是因为，局部变量离开这个函数会失去作用，但是如果是用当前情况使用new划分内存，等之后free
    if(default_duration == nullptr){
      return GST_PAD_PROBE_OK;
    }

  
    buffer = gst_buffer_make_writable(buffer);
    GST_PAD_PROBE_INFO_DATA(info) = buffer;
    
    if(buffer == nullptr){
      return GST_PAD_PROBE_DROP;
    }
    GST_BUFFER_DURATION(buffer)  = *default_duration;
  }
  return GST_PAD_PROBE_OK;

}

PipelineBuildResult build_pipeline(const H264WriterOptions& options,
                                   const std::string& temporary_path) {
  GstElement* const pipeline = gst_pipeline_new("camcore-h264-writer");//创建空管道
  if (pipeline == nullptr) {
    return {std::nullopt,
            media_error("gstreamer_pipeline_create_failed",
                        "create_pipeline", "gst_pipeline_new", "pipeline",
                        "failed to create GStreamer pipeline")};
  }

  //pair:将两个数据结合在一起
  //用vector套起来，就是多组数据动态数组
  //GStreamer 已经把各种视频处理功能封装成了组件，你只需要创建对应的组件，配置参数，然后组合起来使用
  const std::vector<std::pair<const char*, const char*>> specifications{
      {"appsrc", "source"},
      {"jpegparse", "jpeg-parser"},
      {"jpegdec", "jpeg-decoder"}, 
      {"videoconvert", "converter"},
      {"capsfilter", "raw-caps"}, 
      {options.encoder_factory.c_str(), "encoder"},
      {"h264parse", "h264-parser"},
      {"mp4mux", "muxer"},
      {"filesink", "file-sink"},
  };
  std::vector<GstElement*> elements;//创建动态数组，保存各个Gstreamer组件
  elements.reserve(specifications.size());//预留空间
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

  //这四个组件后面要单独设置参数
  GstElement* const appsrc = elements[0];
  GstElement* const raw_caps_filter = elements[4];
  GstElement* const encoder = elements[5];
  GstElement* const file_sink = elements[8];

  //width：属性，表示宽度
  //G_TYPE_INT:整数，后面高度类推
  //framerate：帧率
  //GST_TYPE_FRACTION：分数，framerate_numerator表示分子，framerate_denominator表示分母
  //这里定义输入数据格式
  GstCaps* const input_caps = gst_caps_new_simple(
      "image/jpeg", "width", G_TYPE_INT, static_cast<int>(options.width),
      "height", G_TYPE_INT, static_cast<int>(options.height), "framerate",
      GST_TYPE_FRACTION, 0, 1, nullptr);
  //这里定义编码前的图像格式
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

  //设置appsrc输入格式
  gst_app_src_set_caps(GST_APP_SRC(appsrc), input_caps);//引用计数加******
  // 释放当前持有的格式对象引用
  gst_caps_unref(input_caps);//引用计数减1，释放内存******
  // 设置 capsfilter 要求通过的数据格式
  g_object_set(G_OBJECT(raw_caps_filter), "caps", raw_caps, nullptr);
  // 释放当前持有的格式对象引用
  gst_caps_unref(raw_caps);

  //设置输入组件，appsrc 的属性，表示输入数据的格式、流类型、是否实时、是否阻塞、最大缓冲区数和最大字节数
  //之前设置输入数据格式，现在设置工作模式
  g_object_set(G_OBJECT(appsrc), "format", GST_FORMAT_TIME, "stream-type",
               GST_APP_STREAM_TYPE_STREAM, "is-live", TRUE, "block", FALSE,
               "emit-signals", FALSE, "max-buffers",
               static_cast<guint64>(options.appsrc_max_buffers), "max-bytes",
               static_cast<guint64>(options.appsrc_max_bytes), nullptr);
  //设置文件输出组件，filesink 的属性，表示输出文件路径、是否同步、是否异步
  g_object_set(G_OBJECT(file_sink), "location", temporary_path.c_str(), "sync",
               FALSE, "async", FALSE, nullptr);

  //设置编码器格式
  if (options.encoder_factory == "x264enc") {
    g_object_set(G_OBJECT(encoder), "bitrate", static_cast<guint>(2000U),
                 "key-int-max",
                 static_cast<guint>(options.framerate_numerator), "bframes",
                 static_cast<guint>(0U), nullptr);
  }

  //将之前创建好的组件全部都放到管道中
  //GST_BIN:将管道转换为二进制**类型**，方便后续操作
  gst_bin_add_many(GST_BIN(pipeline), elements[0], elements[1], elements[2],
                   elements[3], elements[4], elements[5], elements[6],
                   elements[7], elements[8], nullptr);
  if (!gst_element_link_many(elements[0], elements[1], elements[2], elements[3],
                             elements[4], elements[5], elements[6], elements[7],
                             elements[8], nullptr)) {
    gst_object_unref(pipeline);//失败取消引用
    return {std::nullopt,
            media_error("gstreamer_element_link_failed", "create_pipeline",
                        "gst_element_link_many", "pipeline",
                        "failed to link H.264 writer elements")};
  }

  GstPad* const parser_pad = gst_element_get_static_pad(elements[6] , "src");
  if(parser_pad == nullptr){
    gst_object_unref(pipeline);
    return {std::nullopt,
            media_error("gstreamer_parser_pad_missing", 
                        "create_pipeline",
                        "gst_element_get_static_pad", 
                        "h264-parser:src",
                        "failed to get H.264 parser source pad")};
  }

  // 注册缓冲区探针
  auto* default_duration = g_new(GstClockTime, 1);

  //根据配置帧率计算默认帧持续时间，单位是ns
  *default_duration = gst_util_uint64_scale(
    GST_SECOND,
    options.framerate_denominator,
    options.framerate_numerator
  );

  const gulong probe_id = gst_pad_add_probe(
    parser_pad,                 //监控端口
    GST_PAD_PROBE_TYPE_BUFFER,
    ensure_buffer_duration,     //回调函数
    default_duration,           //传入的自定义数据
    g_free
  );

  gst_object_unref(parser_pad);
  if(probe_id == 0){
    
    g_free(default_duration);
    gst_object_unref(pipeline);
    
    return {std::nullopt,
            media_error("gstreamer_duration_probe_failed",
                        "create_pipeline",
                        "gst_pad_add_probe",
                        "h264-parser:src",
                        "failed to register duration probe")};
  }


  //获取管道的消息总线，用于接收异步错误和状态变化
  GstBus* const bus = gst_element_get_bus(pipeline);
  //判断消息总线有没存在
  if (bus == nullptr) {
    gst_object_unref(pipeline);
    return {std::nullopt,
            media_error("gstreamer_bus_missing", "create_pipeline",
                        "gst_element_get_bus", "pipeline",
                        "pipeline returned no message bus")};
  }

  //std::in_place 表示原地构造，即直接在 optional 内部创建 Pipeline 对象。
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
  static std::atomic<std::uint64_t> counter{0U};//原子操作保护，保证单次原子操作不会被其他线程拆开干扰
  return output_path + ".camcore.tmp." + std::to_string(::getpid()) + "." +
         std::to_string(counter.fetch_add(1U));
}

std::optional<SystemError> reserve_temporary_path(const std::string& path) {
  // 使用 O_EXCL（独占创建）直接占用临时文件名，
  // 避免先检查再创建时被其他进程抢占。
  // 随后 filesink 会在同一目录中打开该临时文件。
  const int descriptor = ::open(
    path.c_str(),  // 文件路径
    O_WRONLY |     // 只写模式
    O_CREAT  |     // 文件不存在时创建
    O_EXCL   |     // 文件已存在时创建失败
    O_CLOEXEC,     // 执行新程序时自动关闭该文件描述符
    0600           // 文件访问权限
  );
  //判断是否创建失败
  if (descriptor < 0) {
    const int error_number = errno;
    return media_error("gstreamer_temp_output_reserve_failed", "validate_writer",
                       "open", path, std::strerror(error_number));
  }
  //判断是否关闭失败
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
    // 生产者通过关闭队列通知取消。只有确认 appsrc 容量不足后才检查关闭状态，
    // 因为队列关闭后仍可能有最后几份租约等待处理，
    // 需要在发送 EOS（流结束信号）前推送这些帧。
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

}  // 匿名命名空间

//将摄像头采集的 MJPEG 图像帧编码为 H.264，再封装成 MP4 视频文件。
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

  auto built = build_pipeline(options, temporary_path);//根据参数和文件路径，搭建Gstreame管道，并保留搭建结果
  if (built.error.has_value() || !built.pipeline.has_value()) {
    const SystemError error = built.error.value_or(media_error(
        "gstreamer_pipeline_missing", "create_pipeline", "validate",
        "pipeline", "pipeline builder returned no pipeline"));
    return fail_writer(queue, nullptr, temporary_path, 0U, error,
                       request_stop);
  }
  
  Pipeline& pipeline = *built.pipeline;

  //gst_element_set_state：启动管道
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

  //等待并检查启动结果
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
  // 即使摄像头暂时没有输出，消费者也会定期结束等待，
  // 以便及时处理 GStreamer 消息总线上的异步错误。
  // 等待间隔远短于状态切换和流结束的超时时间，
  // 同时避免无帧可取时反复轮询占用处理器。

  //每次队列等待的最长时间是100ms
  constexpr auto queue_poll_interval = std::chrono::milliseconds{100};
  std::size_t pushed = 0U;

  std::int64_t timestamp_first_us = 0;

  //循环开始
  while (true) {

    //target_frames:要录制的帧数
    //pushed：已经成功推送的参数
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

    //从队列中获取一帧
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

    //metadata带了图像相关的数据
    const FrameMetadata& metadata = lease.metadata();
    if (!lease.valid() || lease.data() == nullptr || lease.size() == 0U ||
        metadata.bytes_used != lease.size() ||
        metadata.width != options.width || metadata.height != options.height ||
        metadata.pixel_format != V4L2_PIX_FMT_MJPEG) {
      lease.release();//有问题的时候立刻归还
      return fail_writer(
          queue, &pipeline, temporary_path, pushed,
          media_error("gstreamer_frame_invalid", "push_frame", "validate",
                      "frame_lease",
                      "frame metadata or payload does not match input caps"),
          request_stop);
    }

    if(pushed == 0U){
      timestamp_first_us = metadata.timestamp_microseconds;
    }

    const auto capacity_error =
        wait_for_appsrc_capacity(pipeline, queue, options, lease.size());
    if (capacity_error.has_value()) {
      lease.release();
      if (capacity_error->code == "gstreamer_push_cancelled") {
        // 保留已推送的帧，并发送流结束信号完成写入。
        // 生产者已关闭队列，不会再有新帧到达，无需继续等待。
        break;
      }
      return fail_writer(queue, &pipeline, temporary_path, pushed,
                         *capacity_error, request_stop);
    }

    //申请一块由 GStreamer 管理的缓冲区，大小与当前图像帧一致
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

    const std::int64_t elapsed_us = metadata.timestamp_microseconds - timestamp_first_us;

    GST_BUFFER_PTS(buffer) = static_cast<GstClockTime>(elapsed_us)*GST_USECOND; 

    GST_BUFFER_DURATION(buffer) = frame_duration;

    // 无论返回何种状态，gst_app_src_push_buffer 都会接管缓冲区的所有权。
    //将图像推入Gstreamer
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

    //检查Gstreamer消息总线上有没有异步错误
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

  //EOS:表示数据流结束-----------------------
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
  const bool nonempty = std::filesystem::is_regular_file(temporary, filesystem_error) && //是不是普通文件
                        !filesystem_error && //查询文件类型是否成功
                        std::filesystem::file_size(temporary, filesystem_error) > 0U && //文件大小是否大于0
                        !filesystem_error;//获取文件大小是否成功
  if (!nonempty) {
    return fail_writer(
        queue, &pipeline, temporary_path, pushed,
        media_error("gstreamer_output_invalid", "finalize_media", "stat",
                    temporary_path,
                    "muxer did not produce a non-empty regular file"),
        request_stop);
  }

  // 在 Linux 上通过 renameat2(RENAME_NOREPLACE) 原子地发布写完的文件。
  // 若其他进程在初次检查后创建了目标文件，该操作会拒绝覆盖。
  // 这样就无需先创建硬链接再删除临时文件，
  // 避免删除失败时同一文件留下两个名称。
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

}  // 命名空间 camcore::detail
