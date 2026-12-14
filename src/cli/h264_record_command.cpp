#include "h264_record_command.hpp"

#include "capture/capture_producer.hpp"

#include <linux/videodev2.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <exception>
#include <limits>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unistd.h>
#include <utility>

namespace camcore::detail {

namespace {

constexpr V4l2CaptureFormat kCaptureFormat{
    1280U,
    720U,
    V4L2_PIX_FMT_MJPEG,
};
constexpr std::uint32_t kRequestedBufferCount = 4U;
constexpr std::size_t kQueueCapacity = 3U;

volatile std::sig_atomic_t active_record_stop_fd = -1;

void notify_record_stop(int) noexcept {
  const int saved_errno = errno;
  const int stop_fd = active_record_stop_fd;
  if (stop_fd >= 0) {
    const std::uint64_t value = 1U;
    (void)::write(stop_fd, &value, sizeof(value));
  }
  errno = saved_errno;
}

class ScopedRecordSignalHandlers final {
public:
  ScopedRecordSignalHandlers() noexcept = default;
  ~ScopedRecordSignalHandlers() noexcept {
    const int saved_errno = errno;
    sigset_t signals{};
    sigset_t old_mask{};
    const bool mask_ready = ::sigemptyset(&signals) == 0 &&
                            ::sigaddset(&signals, SIGINT) == 0 &&
                            ::sigaddset(&signals, SIGTERM) == 0;
    const bool blocked = mask_ready &&
                         ::sigprocmask(SIG_BLOCK, &signals, &old_mask) == 0;
    if (term_installed_) {
      (void)::sigaction(SIGTERM, &old_term_, nullptr);
    }
    if (interrupt_installed_) {
      (void)::sigaction(SIGINT, &old_interrupt_, nullptr);
    }
    active_record_stop_fd = -1;
    if (blocked) {
      (void)::sigprocmask(SIG_SETMASK, &old_mask, nullptr);
    }
    errno = saved_errno;
  }

  ScopedRecordSignalHandlers(const ScopedRecordSignalHandlers&) = delete;
  ScopedRecordSignalHandlers& operator=(const ScopedRecordSignalHandlers&) =
      delete;

  [[nodiscard]] int install(const int stop_fd) noexcept {
    struct sigaction action{};
    action.sa_handler = &notify_record_stop;
    if (::sigemptyset(&action.sa_mask) != 0) {
      return errno;
    }

    sigset_t signals{};
    if (::sigemptyset(&signals) != 0 || ::sigaddset(&signals, SIGINT) != 0 ||
        ::sigaddset(&signals, SIGTERM) != 0) {
      return errno;
    }
    sigset_t old_mask{};
    if (::sigprocmask(SIG_BLOCK, &signals, &old_mask) != 0) {
      return errno;
    }

    active_record_stop_fd = stop_fd;
    int error_number = 0;
    if (::sigaction(SIGINT, &action, &old_interrupt_) != 0) {
      error_number = errno;
    } else {
      interrupt_installed_ = true;
    }
    if (error_number == 0 && ::sigaction(SIGTERM, &action, &old_term_) != 0) {
      error_number = errno;
    } else if (error_number == 0) {
      term_installed_ = true;
    }

    if (error_number != 0) {
      if (term_installed_) {
        (void)::sigaction(SIGTERM, &old_term_, nullptr);
        term_installed_ = false;
      }
      if (interrupt_installed_) {
        (void)::sigaction(SIGINT, &old_interrupt_, nullptr);
        interrupt_installed_ = false;
      }
      active_record_stop_fd = -1;
    }
    if (::sigprocmask(SIG_SETMASK, &old_mask, nullptr) != 0 &&
        error_number == 0) {
      error_number = errno;
      (void)::sigaction(SIGTERM, &old_term_, nullptr);
      (void)::sigaction(SIGINT, &old_interrupt_, nullptr);
      interrupt_installed_ = false;
      term_installed_ = false;
      active_record_stop_fd = -1;
    }
    return error_number;
  }

private:
  struct sigaction old_interrupt_{};
  struct sigaction old_term_{};
  bool interrupt_installed_{false};
  bool term_installed_{false};
};

SystemError command_error(const std::string& code, const std::string& stage,
                          const std::string& operation,
                          const std::string& resource,
                          const std::string& message,
                          const std::optional<int>& error_number =
                              std::nullopt) {
  return {code, stage, operation, resource, std::nullopt, error_number, message,
          ErrorContext{}};
}

nlohmann::json error_to_json(const SystemError& error) {
  return {
      {"code", error.code},
      {"stage", error.stage},
      {"operation", error.operation},
      {"resource", error.resource},
      {"ioctl", error.ioctl.has_value() ? nlohmann::json(*error.ioctl)
                                          : nlohmann::json(nullptr)},
      {"errno", error.error_number.has_value()
                     ? nlohmann::json(*error.error_number)
                     : nlohmann::json(nullptr)},
      {"message", error.message},
  };
}

nlohmann::json make_report(
    const std::string_view device_path, const std::string_view output_path,
    const std::size_t requested_frames, const std::string_view status,
    const std::string_view encoder, const CaptureProducerStats& producer_stats,
    const std::size_t pushed_to_appsrc, const std::int64_t elapsed_microseconds,
    const std::optional<SystemError>& error,
    const std::optional<SystemError>& cleanup_error) {
  return {
      {"schema_version", 1},
      {"command", "record-h264"},
      {"status", status},
      {"device", device_path},
      {"output", output_path},
      {"target_frames", requested_frames},
      {"encoder", encoder},
      {"elapsed_microseconds", elapsed_microseconds},
      {"stats",
       {{"dequeued", producer_stats.dequeued},
        {"enqueued", producer_stats.enqueued},
        {"dropped_pool", producer_stats.dropped_pool},
        {"dropped_queue", producer_stats.dropped_queue},
        {"dropped_invalid", producer_stats.dropped_invalid},
        {"sequence_gaps", producer_stats.sequence_gaps},
        {"pushed_to_appsrc", pushed_to_appsrc},
        // 第二天的录制任务按成功推送到 appsrc 的帧数统计进度。
        // 编码器输出的访问单元要等文件写完后再校验。
        // 计入目标的帧数最多为请求的帧数 requested_frames。
        {"encoded_target", std::min(pushed_to_appsrc, requested_frames)}}},
      {"error", error.has_value() ? error_to_json(*error)
                                   : nlohmann::json(nullptr)},
      {"cleanup_error", cleanup_error.has_value()
                             ? error_to_json(*cleanup_error)
                             : nlohmann::json(nullptr)},
  };
}

int exit_code_for_status(const std::string_view status,
                         const std::optional<SystemError>& error) noexcept {
  if (status == "completed") {
    return 0;
  }
  if (status == "stopped") {
    return 7;
  }
  if (error.has_value() && error->code == "invalid_device_path") {
    return 3;
  }
  if (error.has_value() && error->code == "device_open_failed") {
    return 4;
  }
  if (error.has_value() && error->code == "record_frames_invalid") {
    return 2;
  }
  return 5;
}

}  // 匿名命名空间

H264RecordCliResult record_h264_report_impl(
    const std::string_view device_path, const std::string_view output_path,
    const std::size_t requested_frames) {
  const auto started_at = std::chrono::steady_clock::now();
  const auto elapsed = [&started_at]() {
    return std::chrono::duration_cast<std::chrono::microseconds>(
               std::chrono::steady_clock::now() - started_at)
        .count();
  };
//2026.12.08凌晨看到这里
  CaptureProducerStats empty_stats{};
  if (requested_frames == 0U || requested_frames > 1000000U) {
    const auto error = command_error(
        "record_frames_invalid", "validate_record", "validate", "frames",
        "requested frame count must be between 1 and 1000000", EINVAL);
    return {make_report(device_path, output_path, requested_frames, "error",
                        "x264enc", empty_stats, 0U, elapsed(), error,
                        std::nullopt),
            2};
  }

  auto initialized = initialize_v4l2_capture(
      device_path, kCaptureFormat, kRequestedBufferCount,
      system_v4l2_syscalls());
  if (initialized.error.has_value() || !initialized.session.has_value()) {
    const auto error = initialized.error.value_or(command_error(
        "capture_initialization_missing", "initialize_capture", "validate",
        std::string{device_path}, "capture initialization returned no session"));
    return {make_report(device_path, output_path, requested_frames, "error",
                        "x264enc", empty_stats, 0U, elapsed(), error,
                        std::nullopt),
            exit_code_for_status("error", error)};
  }

  V4l2CaptureSession& session = *initialized.session;
  std::size_t slot_capacity = 0U;
  for (std::size_t index = 0U; index < session.buffer_count(); ++index) {
    slot_capacity = std::max(slot_capacity, session.buffer_size(index));
  }
  if (slot_capacity == 0U) {
    const auto error = command_error(
        "capture_slot_capacity_invalid", "initialize_capture", "validate",
        std::string{device_path}, "capture mappings have zero capacity");
    const auto cleanup_error = session.shutdown();
    return {make_report(device_path, output_path, requested_frames, "error",
                        "x264enc", empty_stats, 0U, elapsed(), error,
                        cleanup_error),
            exit_code_for_status("error", error)};
  }

  FramePool frame_pool{kRequestedBufferCount, slot_capacity};
  BoundedFrameQueue queue{kQueueCapacity};//这里创建了队列，并传入了队列的大小
  auto stop_signal = create_v4l2_capture_stop_signal(system_v4l2_syscalls());
  if (stop_signal.error.has_value() || !stop_signal.signal.has_value()) {
    const auto error = stop_signal.error.value_or(command_error(
        "record_stop_signal_missing", "initialize_record", "validate",
        "eventfd", "stop signal creation returned no signal"));
    const auto cleanup_error = session.shutdown();
    return {make_report(device_path, output_path, requested_frames, "error",
                        "x264enc", empty_stats, 0U, elapsed(), error,
                        cleanup_error),
            exit_code_for_status("error", error)};
  }

  ScopedRecordSignalHandlers signal_handlers;
  const int signal_error_number = signal_handlers.install(stop_signal.signal->fd());
  if (signal_error_number != 0) {
    const auto error = command_error(
        "record_signal_setup_failed", "initialize_record", "sigaction",
        std::string{device_path}, "failed to install SIGINT/SIGTERM handlers",
        signal_error_number);
    const auto cleanup_error = session.shutdown();
    return {make_report(device_path, output_path, requested_frames, "error",
                        "x264enc", empty_stats, 0U, elapsed(), error,
                        cleanup_error),
            exit_code_for_status("error", error)};
  }

  std::optional<CaptureProducerResult> producer_result;
  std::optional<H264WriterResult> writer_result;
  std::optional<SystemError> producer_thread_error;
  std::optional<SystemError> writer_thread_error;

  CaptureProducerOptions producer_options{
      std::numeric_limits<std::size_t>::max(), 1000,
      std::optional<int>{stop_signal.signal->fd()}};
  H264WriterOptions writer_options{};
  writer_options.output_path = std::string{output_path};
  writer_options.encoder_factory = "x264enc";
  writer_options.width = kCaptureFormat.width;
  writer_options.height = kCaptureFormat.height;
  writer_options.framerate_numerator = 30U;
  writer_options.framerate_denominator = 1U;
  writer_options.appsrc_max_buffers = kQueueCapacity;
  writer_options.target_frames = requested_frames;

  std::thread producer_thread;
  std::thread writer_thread;
  try {
    producer_thread = std::thread([&] {
      try {
        producer_result.emplace(run_capture_producer(
            session, frame_pool, queue, producer_options));
        if (producer_result->status == CaptureProducerStatus::Error) {
          (void)stop_signal.signal->request_stop();
        }
      } catch (const std::exception& exception) {
        producer_thread_error.emplace(command_error(
            "record_producer_exception", "capture_producer", "thread",
            "producer", exception.what()));
        queue.close();
        (void)stop_signal.signal->request_stop();
      } catch (...) {
        producer_thread_error.emplace(command_error(
            "record_producer_exception", "capture_producer", "thread",
            "producer", "unknown producer exception"));
        queue.close();
        (void)stop_signal.signal->request_stop();
      }
    });
    writer_thread = std::thread([&] {
      try {
        writer_result.emplace(write_h264_mp4(
            queue, writer_options, [&stop_signal] {
              return stop_signal.signal->request_stop();
            }));
      } catch (const std::exception& exception) {
        writer_thread_error.emplace(command_error(
            "record_writer_exception", "media_writer", "thread", "writer",
            exception.what()));
        queue.close();
        (void)stop_signal.signal->request_stop();
      } catch (...) {
        writer_thread_error.emplace(command_error(
            "record_writer_exception", "media_writer", "thread", "writer",
            "unknown writer exception"));
        queue.close();
        (void)stop_signal.signal->request_stop();
      }
    });
  } catch (const std::system_error& exception) {
    queue.close();
    (void)stop_signal.signal->request_stop();
    if (producer_thread.joinable()) {
      producer_thread.join();
    }
    if (writer_thread.joinable()) {
      writer_thread.join();
    }
    const auto error = command_error(
        "record_thread_start_failed", "initialize_record", "thread", "worker",
        exception.what(), exception.code().value());
    const auto cleanup_error = session.shutdown();
    return {make_report(device_path, output_path, requested_frames, "error",
                        "x264enc", empty_stats, 0U, elapsed(), error,
                        cleanup_error),
            exit_code_for_status("error", error)};
  }

  if (producer_thread.joinable()) {
    producer_thread.join();
  }
  if (writer_thread.joinable()) {
    writer_thread.join();
  }

  const auto cleanup_error = session.shutdown();
  CaptureProducerStats producer_stats{};
  if (producer_result.has_value()) {
    producer_stats = producer_result->stats;
  }
  const std::size_t pushed = writer_result.has_value()
                                 ? writer_result->pushed_to_appsrc
                                 : 0U;

  std::optional<SystemError> primary_error = producer_thread_error;
  if (writer_thread_error.has_value() && !primary_error.has_value()) {
    primary_error.emplace(*writer_thread_error);
  }
  if (producer_result.has_value() && producer_result->error.has_value() &&
      !primary_error.has_value()) {
    primary_error.emplace(*producer_result->error);
  }
  if (writer_result.has_value() && writer_result->error.has_value() &&
      !primary_error.has_value()) {
    primary_error.emplace(*writer_result->error);
  }

  std::optional<SystemError> all_cleanup_error = cleanup_error;
  if (producer_result.has_value() && producer_result->cleanup_error.has_value() &&
      !all_cleanup_error.has_value()) {
    all_cleanup_error.emplace(*producer_result->cleanup_error);
  }
  if (writer_result.has_value() && writer_result->cleanup_error.has_value() &&
      !all_cleanup_error.has_value()) {
    all_cleanup_error.emplace(*writer_result->cleanup_error);
  }
  if (all_cleanup_error.has_value() && !primary_error.has_value()) {
    primary_error.emplace(*all_cleanup_error);
  }

  std::string status = "error";
  if (producer_result.has_value() &&
      producer_result->status == CaptureProducerStatus::Stopped &&
      writer_result.has_value() && writer_result->error.has_value() &&
      writer_result->error->code == "gstreamer_no_frames") {
    // 用户在首帧到达前停止录制时，按主动停止处理，不计为媒体管线故障。
    // 报告中仍保留资源清理的结果。
    primary_error.reset();
  }
  if (!primary_error.has_value() && writer_result.has_value() &&
      writer_result->status == H264WriterStatus::Completed) {
    // 若用户在部分帧已编码后停止录制，写入器仍会发送 EOS（流结束信号），
    // 将已录制的内容封装成有效的 MP4 文件。
    // 保留该文件，并在报告中标记为主动停止。
    // 若成功推送到 appsrc 的帧数已达目标，仍记为录制完成。
    if (pushed == requested_frames) {
      status = "completed";
    } else if (producer_result.has_value() &&
               producer_result->status == CaptureProducerStatus::Stopped) {
      status = "stopped";
    }
  } else if (!primary_error.has_value() && producer_result.has_value() &&
             producer_result->status == CaptureProducerStatus::Stopped) {
    status = "stopped";
  }

  // 如果发现生产者出错时写入器已完成写入，
  // 即使只录到了部分帧，也保留已发布的 MP4 文件。
  // 发布后，其他进程可能已经替换了目标文件，
  // 此时按路径调用 unlink 可能误删其他进程的文件。
  // 调用方仍可从结构化错误状态得知采集帧数未达目标。

  return {make_report(device_path, output_path, requested_frames, status,
                      writer_options.encoder_factory, producer_stats, pushed,
                      elapsed(), primary_error, all_cleanup_error),
          exit_code_for_status(status, primary_error)};
}

H264RecordCliResult record_h264_report(const std::string_view device_path,
                                       const std::string_view output_path,
                                       const std::size_t requested_frames) {
  // 初始化采集会话、分配固定容量的帧池和队列时会调用标准库。
  // 如果驱动返回的映射大小异常，或内存分配失败，
  // 程序可能在工作线程启动前就抛出异常。
  // 这里按其他命令失败时的格式生成 JSON 错误报告，
  // 避免命令行程序退出时没有留下诊断信息。
  try {
    return record_h264_report_impl(device_path, output_path, requested_frames);
  } catch (const std::exception& exception) {
    const auto error = command_error(
        "record_unhandled_exception", "record_command", "exception",
        std::string{device_path}, exception.what());
    CaptureProducerStats empty_stats{};
    return {make_report(device_path, output_path, requested_frames, "error",
                        "x264enc", empty_stats, 0U, 0L, error,
                        std::nullopt),
            exit_code_for_status("error", error)};
  } catch (...) {
    const auto error = command_error(
        "record_unhandled_exception", "record_command", "exception",
        std::string{device_path}, "unknown exception");
    CaptureProducerStats empty_stats{};
    return {make_report(device_path, output_path, requested_frames, "error",
                        "x264enc", empty_stats, 0U, 0L, error,
                        std::nullopt),
            exit_code_for_status("error", error)};
  }
}

}  // 命名空间 camcore::detail
