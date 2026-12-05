#pragma once

#include <gtest/gtest.h>

#include "capture/v4l2_probe.hpp"

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

class FakeV4l2Syscalls final {
public:
  enum class CallKind {
    Ioctl,
    Mmap,
    Munmap,
    Close,
    Eventfd,
    Write,
  };

  struct IoctlOutcome final {
    int result{0};
    int error_number{0};
  };

  struct PollOutcome final {
    int result{0};
    int error_number{0};
    std::vector<short> revents;
  };

  // 观察调用情况。
  int lstat_calls{0};
  int fstat_calls{0};
  int open_calls{0};
  int close_calls{0};
  std::vector<int> close_fds;
  int ioctl_calls{0};
  std::vector<CallKind> call_order;
  int last_open_flags{0};
  std::vector<int> ioctl_fds;
  std::vector<unsigned long> ioctl_requests;
  std::uint32_t requestbuffers_requested_type{0};
  std::uint32_t requestbuffers_requested_memory{0};
  std::uint32_t requestbuffers_requested_count{0};
  v4l2_format set_format_requested{};
  v4l2_buffer querybuffer_requested{};
  std::vector<v4l2_buffer> querybuffer_requests;
  v4l2_buffer qbuffer_requested{};
  std::vector<v4l2_buffer> qbuffer_requests;
  v4l2_buffer dqbuffer_requested{};
  v4l2_buf_type stream_on_requested_type{};
  v4l2_buf_type stream_off_requested_type{};
  int mmap_calls{0};
  int munmap_calls{0};
  void *mmap_requested_address{nullptr};
  std::size_t mmap_requested_length{0};
  int mmap_requested_protection{0};
  int mmap_requested_flags{0};
  int mmap_requested_fd{-1};
  off_t mmap_requested_offset{0};
  void *mmap_response{reinterpret_cast<void *>(0x1000)};
  std::vector<void *> mmap_responses;
  int munmap_result{0};
  int munmap_errno{0};
  int poll_calls{0};
  int poll_requested_timeout{-1};
  nfds_t poll_requested_count{0};
  int poll_requested_fd{-1};
  short poll_requested_events{0};
  int poll_result{0};
  int poll_errno{0};
  short poll_revents{0};
  std::vector<short> poll_revents_by_index;
  std::vector<PollOutcome> poll_outcomes;

  int eventfd_calls{0};
  unsigned int eventfd_requested_initial_value{0};
  int eventfd_requested_flags{0};
  int eventfd_result{9};
  int eventfd_errno{0};
  int write_calls{0};
  int write_requested_fd{-1};
  std::uint64_t write_requested_value{0};
  ssize_t write_result{static_cast<ssize_t>(sizeof(std::uint64_t))};
  int write_errno{0};

  // 配置 lstat 的行为。
  int lstat_result{0};
  int lstat_errno{0};
  mode_t lstat_mode{S_IFCHR};

  // 配置 open 的行为。
  int open_result{7};
  int open_errno{0};

  // 配置 close 的行为。
  int close_result{0};
  int close_errno{0};

  // 配置 fstat 的行为。
  int fstat_result{0};
  int fstat_errno{0};
  mode_t fstat_mode{S_IFCHR};

  // 配置 ioctl 的行为。
  v4l2_capability querycap_response{};
  v4l2_format set_format_response{};
  v4l2_requestbuffers requestbuffers_response{};
  v4l2_buffer querybuffer_response{};
  std::vector<v4l2_buffer> querybuffer_responses;
  v4l2_buffer dqbuffer_response{};
  std::vector<IoctlOutcome> ioctl_outcomes{{0, 0}};
  std::vector<IoctlOutcome> mmap_outcomes{{0, 0}};
  std::vector<v4l2_fmtdesc> enum_format_responses;
  std::vector<v4l2_frmsizeenum> enum_frame_size_responses;
  std::vector<v4l2_frmivalenum> enum_frame_interval_responses;

  [[nodiscard]] camcore::detail::V4l2Syscalls table() noexcept {
    active_ = this;

    return {
        &fake_lstat, nullptr,     &fake_fstat, &fake_open,
        &fake_close, &fake_ioctl, &fake_mmap, &fake_munmap,
        &fake_poll, &fake_eventfd, &fake_write,
    };
  }

private:
  inline static FakeV4l2Syscalls *active_{nullptr};

  // 模拟 poll（注释：等待设备就绪）的返回值和设备事件，不进行真实等待。
  static int fake_poll(struct pollfd *descriptors, const nfds_t count,
                       const int timeout_ms) noexcept {
    const std::size_t call_index =
        static_cast<std::size_t>(active_->poll_calls);
    ++active_->poll_calls;
    active_->poll_requested_timeout = timeout_ms;
    active_->poll_requested_count = count;
    if (count > 0) {
      active_->poll_requested_fd = descriptors[0].fd;
      active_->poll_requested_events = descriptors[0].events;
    }
    const PollOutcome *outcome =
        call_index < active_->poll_outcomes.size()
            ? &active_->poll_outcomes[call_index]
            : nullptr;
    for (nfds_t i = 0; i < count; ++i) {
      const std::size_t index = static_cast<std::size_t>(i);
      descriptors[i].revents =
          outcome != nullptr && index < outcome->revents.size()
              ? outcome->revents[index]
          : index < active_->poll_revents_by_index.size()
              ? active_->poll_revents_by_index[index]
              : active_->poll_revents;
    }
    const int result = outcome != nullptr ? outcome->result
                                          : active_->poll_result;
    if (result == -1) {
      errno = outcome != nullptr ? outcome->error_number
                                 : active_->poll_errno;
    }
    return result;
  }

  static int fake_lstat(const char *, struct stat *result) noexcept {
    ++active_->lstat_calls;

    if (active_->lstat_result == -1) {
      errno = active_->lstat_errno;
      return -1;
    }

    *result = {};
    result->st_mode = active_->lstat_mode;
    return 0;
  }

  static int fake_fstat(const int, struct stat *result) noexcept {
    ++active_->fstat_calls;

    if (active_->fstat_result == -1) {
      errno = active_->fstat_errno;
      return -1;
    }

    *result = {};
    result->st_mode = active_->fstat_mode;
    return 0;
  }

  static int fake_open(const char *, const int flags) noexcept {
    ++active_->open_calls;
    active_->last_open_flags = flags;

    if (active_->open_result == -1) {
      errno = active_->open_errno;
      return -1;
    }

    return active_->open_result;
  }

  static int fake_close(const int fd) noexcept {
    ++active_->close_calls;
    active_->close_fds.push_back(fd);
    active_->call_order.push_back(CallKind::Close);
    if (active_->close_result != 0) {
      errno = active_->close_errno;
    }
    return active_->close_result;
  }

  static int fake_ioctl(const int fd, const unsigned long request,
                        void *const argument) noexcept {
    const std::size_t outcome_index =
        static_cast<std::size_t>(active_->ioctl_calls);
    ++active_->ioctl_calls;
    active_->ioctl_fds.push_back(fd);
    active_->ioctl_requests.push_back(request);
    active_->call_order.push_back(CallKind::Ioctl);

    const IoctlOutcome outcome = outcome_index < active_->ioctl_outcomes.size()
                                     ? active_->ioctl_outcomes[outcome_index]
                                     : active_->ioctl_outcomes.back();

    if (outcome.result < 0) {
      errno = outcome.error_number;
      return outcome.result;
    }

    if (request == VIDIOC_QUERYCAP) {
      *static_cast<v4l2_capability *>(argument) = active_->querycap_response;
      return outcome.result;
    }

    if (request == VIDIOC_S_FMT) {
      auto *const format = static_cast<v4l2_format *>(argument);
      active_->set_format_requested = *format;
      *format = active_->set_format_response;
      return outcome.result;
    }

    if (request == VIDIOC_REQBUFS) {
      const auto *const requested =
          static_cast<const v4l2_requestbuffers *>(argument);
      active_->requestbuffers_requested_type = requested->type;
      active_->requestbuffers_requested_memory = requested->memory;
      active_->requestbuffers_requested_count = requested->count;
      *static_cast<v4l2_requestbuffers *>(argument) =
          active_->requestbuffers_response;
      return outcome.result;
    }

    if (request == VIDIOC_QUERYBUF) {
      auto *const buffer = static_cast<v4l2_buffer *>(argument);
      active_->querybuffer_requested = *buffer;
      active_->querybuffer_requests.push_back(*buffer);
      const std::size_t requested_index = buffer->index;
      *buffer = requested_index < active_->querybuffer_responses.size()
                    ? active_->querybuffer_responses[requested_index]
                    : active_->querybuffer_response;
      buffer->index = static_cast<std::uint32_t>(requested_index);
      return outcome.result;
    }
    if (request == VIDIOC_QBUF) {
      active_->qbuffer_requested = *static_cast<v4l2_buffer *>(argument);
      active_->qbuffer_requests.push_back(active_->qbuffer_requested);
      return outcome.result;
    }
    if (request == VIDIOC_DQBUF) {
      active_->dqbuffer_requested = *static_cast<v4l2_buffer *>(argument);
      *static_cast<v4l2_buffer *>(argument) = active_->dqbuffer_response;
      return outcome.result;
    }
    if (request == VIDIOC_STREAMON) {
      active_->stream_on_requested_type =
          *static_cast<v4l2_buf_type *>(argument);
      return outcome.result;
    }
    if (request == VIDIOC_STREAMOFF) {
      active_->stream_off_requested_type =
          *static_cast<v4l2_buf_type *>(argument);
      return outcome.result;
    }

    if (request == VIDIOC_ENUM_FMT) {
      auto *const requested_format = static_cast<v4l2_fmtdesc *>(argument);
      const std::size_t requested_index = requested_format->index;

      if (requested_index >= active_->enum_format_responses.size()) {
        errno = EINVAL;
        return -1;
      }

      *requested_format = active_->enum_format_responses[requested_index];
      requested_format->index = static_cast<std::uint32_t>(requested_index);
      requested_format->type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
      return outcome.result;
    }

    if (request == VIDIOC_ENUM_FRAMESIZES) {
      auto *const requested_size = static_cast<v4l2_frmsizeenum *>(argument);

      const std::size_t requested_index = requested_size->index;
      const std::uint32_t requested_pixel_format = requested_size->pixel_format;

      if (requested_index >= active_->enum_frame_size_responses.size()) {
        errno = EINVAL;
        return -1;
      }

      *requested_size = active_->enum_frame_size_responses[requested_index];

      requested_size->index = static_cast<std::uint32_t>(requested_index);
      requested_size->pixel_format = requested_pixel_format;

      return outcome.result;
    }

    if (request == VIDIOC_ENUM_FRAMEINTERVALS) {
      auto *const requested_interval =
          static_cast<v4l2_frmivalenum *>(argument);

      const std::size_t requested_index = requested_interval->index;
      const std::uint32_t requested_pixel_format =
          requested_interval->pixel_format;
      const std::uint32_t requested_width = requested_interval->width;
      const std::uint32_t requested_height = requested_interval->height;

      if (requested_index >= active_->enum_frame_interval_responses.size()) {
        errno = EINVAL;
        return -1;
      }

      *requested_interval =

          active_->enum_frame_interval_responses[requested_index];

      // 恢复 ioctl 的查询条件。
      requested_interval->index = static_cast<std::uint32_t>(requested_index);
      requested_interval->pixel_format = requested_pixel_format;
      requested_interval->width = requested_width;
      requested_interval->height = requested_height;

      return outcome.result;
    }

    errno = ENOTTY;
    return -1;
  }

  static void *fake_mmap(void *address, const std::size_t length,
                         const int protection, const int flags, const int fd,
                         const off_t offset) noexcept {
    const std::size_t outcome_index =
        static_cast<std::size_t>(active_->mmap_calls);
    ++active_->mmap_calls;
    active_->call_order.push_back(CallKind::Mmap);
    active_->mmap_requested_address = address;
    active_->mmap_requested_length = length;
    active_->mmap_requested_protection = protection;
    active_->mmap_requested_flags = flags;
    active_->mmap_requested_fd = fd;
    active_->mmap_requested_offset = offset;

    const IoctlOutcome outcome =
        outcome_index < active_->mmap_outcomes.size()
            ? active_->mmap_outcomes[outcome_index]
            : active_->mmap_outcomes.back();
    if (outcome.result < 0) {
      errno = outcome.error_number;
      return MAP_FAILED;
    }
    return outcome_index < active_->mmap_responses.size()
               ? active_->mmap_responses[outcome_index]
               : active_->mmap_response;
  }

  static int fake_munmap(void *, const std::size_t) noexcept {
    ++active_->munmap_calls;
    active_->call_order.push_back(CallKind::Munmap);
    if (active_->munmap_result != 0) {
      errno = active_->munmap_errno;
    }
    return active_->munmap_result;
  }

  static int fake_eventfd(const unsigned int initial_value,
                          const int flags) noexcept {
    ++active_->eventfd_calls;
    active_->eventfd_requested_initial_value = initial_value;
    active_->eventfd_requested_flags = flags;
    active_->call_order.push_back(CallKind::Eventfd);
    if (active_->eventfd_result == -1) {
      errno = active_->eventfd_errno;
    }
    return active_->eventfd_result;
  }

  static ssize_t fake_write(const int fd, const void *const data,
                            const std::size_t size) noexcept {
    ++active_->write_calls;
    active_->write_requested_fd = fd;
    active_->call_order.push_back(CallKind::Write);
    if (size == sizeof(std::uint64_t)) {
      active_->write_requested_value =
          *static_cast<const std::uint64_t *>(data);
    }
    if (active_->write_result == -1) {
      errno = active_->write_errno;
    }
    return active_->write_result;
  }
};

template <typename Error, typename = void>
struct HasIoctlField : std::false_type {};

template <typename Error>
struct HasIoctlField<Error,
                     std::void_t<decltype(std::declval<const Error &>().ioctl)>>
    : std::true_type {};

template <typename Error>
void expect_ioctl_name(const Error &error, const char *const expected) {
  if constexpr (HasIoctlField<Error>::value) {
    ASSERT_TRUE(error.ioctl.has_value());
    EXPECT_EQ(*error.ioctl, expected);
  } else {
    ADD_FAILURE() << "SystemError must expose a dedicated ioctl field";
  }
}
} // namespace
