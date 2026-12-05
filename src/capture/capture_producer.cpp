#include "capture_producer.hpp"

#include <cerrno>
#include <cstdint>
#include <linux/videodev2.h>
#include <string>
#include <utility>

namespace camcore::detail {

namespace {

SystemError make_error(const std::string& code, const std::string& stage,
                       const std::string& operation,
                       const std::string& resource,
                       const std::optional<std::string>& ioctl,
                       const std::optional<int>& error_number,
                       const std::string& message,
                       const ErrorContext& context = ErrorContext{}) {
  return {code, stage, operation, resource, ioctl, error_number, message,
          context};
}

CaptureProducerResult finish(CaptureProducerStatus status,
                             CaptureProducerStats stats,
                             BoundedFrameQueue& queue,
                             std::optional<SystemError> error = std::nullopt,
                             std::optional<SystemError> cleanup_error =
                                 std::nullopt) {
  queue.close();
  return {status, stats, std::move(error), std::move(cleanup_error)};
}

CaptureProducerResult fail(CaptureProducerStats stats,
                           V4l2CaptureSession& session,
                           BoundedFrameQueue& queue,
                           SystemError error) {
  const auto cleanup_error = session.shutdown();
  return finish(CaptureProducerStatus::Error, stats, queue, std::move(error),
                cleanup_error);
}

void record_sequence_gap(const std::uint32_t sequence,
                         std::optional<std::uint32_t>& previous,
                         std::size_t& gaps) noexcept {
  if (previous.has_value()) {
    const std::uint32_t delta = sequence - *previous;
    // Unsigned subtraction naturally handles a single 32-bit sequence wrap;
    // a backwards jump larger than half the range is treated as a reset.
    if (delta > 1U && delta < 0x80000000U) {
      gaps += static_cast<std::size_t>(delta - 1U);
    }
  }
  previous = sequence;
}

}  // namespace

CaptureProducerResult run_capture_producer(
    V4l2CaptureSession& session, FramePool& frame_pool,
    BoundedFrameQueue& queue, const CaptureProducerOptions& options) {
  CaptureProducerStats stats{};
  if (options.target_enqueued_frames == 0U || options.wait_timeout_ms < 0) {
    return fail(stats, session, queue,
                make_error("capture_producer_options_invalid",
                           "capture_producer", "validate", "options",
                           std::nullopt, EINVAL,
                           "producer target must be positive and timeout must "
                           "not be negative"));
  }
  if (!session.streaming()) {
    return fail(stats, session, queue,
                make_error("capture_session_not_streaming", "capture_producer",
                           "validate", "session", std::nullopt, std::nullopt,
                           "capture session is not streaming"));
  }

  std::optional<std::uint32_t> previous_sequence;
  while (stats.enqueued < options.target_enqueued_frames) {
    // Queue closure is a secondary cancellation channel.  It guarantees the
    // producer exits within one poll timeout even if the eventfd notification
    // itself cannot be written, and avoids entering poll when the consumer has
    // already terminated.
    if (queue.closed()) {
      return finish(CaptureProducerStatus::Stopped, stats, queue);
    }
    const V4l2WaitResult waited =
        options.stop_fd.has_value()
            ? wait_v4l2_capture_or_stop(session.fd(), *options.stop_fd,
                                        options.wait_timeout_ms,
                                        session.syscalls())
            : wait_v4l2_capture(session.fd(), options.wait_timeout_ms,
                                session.syscalls());

    if (waited.status == V4l2WaitStatus::Timeout) {
      continue;
    }
    if (waited.status == V4l2WaitStatus::Stopped) {
      return finish(CaptureProducerStatus::Stopped, stats, queue);
    }
    if (waited.status == V4l2WaitStatus::Error) {
      const SystemError error = waited.error.value_or(make_error(
          "capture_wait_failed", "capture_producer", "poll",
          "fd=" + std::to_string(session.fd()), std::nullopt, std::nullopt,
          "capture wait failed"));
      return fail(stats, session, queue, error);
    }

    const auto dequeued = dqbuf_v4l2_buffer(session.fd(), session.syscalls());
    if (dequeued.error.has_value()) {
      const std::optional<int>& error_number = dequeued.error->error_number;
      // The device fd is intentionally O_NONBLOCK.  Readiness can be stale by
      // the time DQBUF runs, and signals can interrupt the ioctl; neither case
      // transfers a driver buffer to us, so return to poll without cleanup.
      if (error_number.has_value() &&
          (*error_number == EAGAIN || *error_number == EWOULDBLOCK ||
           *error_number == EINTR)) {
        continue;
      }
      return fail(stats, session, queue, *dequeued.error);
    }
    if (!dequeued.buffer.has_value()) {
      return fail(stats, session, queue,
                  make_error("capture_buffer_missing", "capture_producer",
                             "dequeue", "fd=" + std::to_string(session.fd()),
                             std::string{"VIDIOC_DQBUF"}, std::nullopt,
                             "dequeue returned no buffer"));
    }

    const V4l2DequeuedBuffer buffer = *dequeued.buffer;
    ++stats.dequeued;
    record_sequence_gap(buffer.sequence, previous_sequence,
                        stats.sequence_gaps);

    if (!is_v4l2_buffer_index_valid(buffer.index, session.buffer_count())) {
      return fail(
          stats, session, queue,
          make_error("capture_buffer_index_invalid", "capture_producer",
                     "validate", "fd=" + std::to_string(session.fd()),
                     std::string{"VIDIOC_DQBUF"}, std::nullopt,
                     "driver returned an invalid capture buffer index",
                     ErrorContext{std::nullopt, buffer.index, std::nullopt}));
    }

    const std::size_t mapped_length = session.buffer_size(buffer.index);
    if ((buffer.flags & V4L2_BUF_FLAG_ERROR) != 0U ||
        buffer.bytesused == 0U ||
        !is_v4l2_buffer_bytes_used_valid(buffer.bytesused, mapped_length)) {
      ++stats.dropped_invalid;
      const auto requeued =
          queue_v4l2_buffer(session.fd(), buffer.index, session.syscalls());
      if (requeued.error.has_value()) {
        return fail(stats, session, queue, *requeued.error);
      }
      // A malformed frame is discarded, but it does not terminate an
      // otherwise healthy stream; this mirrors the Day 1 single-frame path.
      continue;
    }

    auto lease = frame_pool.try_acquire();
    if (!lease.has_value()) {
      ++stats.dropped_pool;
      const auto requeued =
          queue_v4l2_buffer(session.fd(), buffer.index, session.syscalls());
      if (requeued.error.has_value()) {
        return fail(stats, session, queue, *requeued.error);
      }
      continue;
    }

    const FrameMetadata metadata{
        buffer.bytesused,
        buffer.sequence,
        buffer.timestamp_microseconds,
        session.format().width,
        session.format().height,
        session.format().pixel_format,
    };
    if (!lease->copy_from(session.buffer_data(buffer.index), buffer.bytesused,
                          metadata)) {
      const auto requeued =
          queue_v4l2_buffer(session.fd(), buffer.index, session.syscalls());
      lease->release();
      if (requeued.error.has_value()) {
        return fail(stats, session, queue, *requeued.error);
      }
      return fail(stats, session, queue,
                  make_error("capture_frame_pool_copy_failed",
                             "capture_producer", "copy", "frame_pool",
                             std::nullopt, EINVAL,
                             "frame did not fit its fixed pool slot"));
    }

    // The driver buffer remains borrowed until QBUF succeeds.  Only then can
    // the independent pool lease become visible to the consumer.
    const auto requeued =
        queue_v4l2_buffer(session.fd(), buffer.index, session.syscalls());
    if (requeued.error.has_value()) {
      lease->release();
      return fail(stats, session, queue, *requeued.error);
    }

    const FrameQueuePushStatus pushed = queue.try_push(std::move(*lease));
    if (pushed == FrameQueuePushStatus::Accepted) {
      ++stats.enqueued;
      continue;
    }
    if (pushed == FrameQueuePushStatus::Full) {
      ++stats.dropped_queue;
      lease->release();
      continue;
    }

    lease->release();
    return finish(CaptureProducerStatus::Stopped, stats, queue);
  }

  return finish(CaptureProducerStatus::TargetReached, stats, queue);
}

}  // namespace camcore::detail
