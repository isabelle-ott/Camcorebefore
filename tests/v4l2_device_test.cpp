#include "v4l2_probe_test_support.hpp"

namespace {

int cleanup_failure_fd = -1;
int cleanup_failure_errno = 0;

void record_cleanup_failure(const int fd, const int error_number) noexcept {
  cleanup_failure_fd = fd;
  cleanup_failure_errno = error_number;
}

} // namespace

TEST(V4l2DevicePathTest, RejectsRelativePathBeforeAnySyscall) {
  FakeV4l2Syscalls fake;

  const auto result =
      camcore::detail::open_v4l2_device("dev/video0", fake.table());

  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->code, "invalid_device_path");
  EXPECT_EQ(result.error->stage, "path");
  EXPECT_EQ(result.error->operation, "validate_path");
  EXPECT_EQ(result.error->resource, "dev/video0");
  EXPECT_FALSE(result.error->error_number.has_value());

  EXPECT_EQ(fake.lstat_calls, 0);
  EXPECT_EQ(fake.open_calls, 0);
  EXPECT_EQ(fake.close_calls, 0);
}

TEST(V4l2DeviceOpenTest, OpensCharacterDeviceWithRequiredFlags) {
  FakeV4l2Syscalls fake;

  {
    const auto result =
        camcore::detail::open_v4l2_device("/dev/video7", fake.table());

    ASSERT_TRUE(result.fd.has_value());
    ASSERT_FALSE(result.error.has_value());

    EXPECT_EQ(result.fd->get(), 7);
    EXPECT_EQ(fake.lstat_calls, 1);
    EXPECT_EQ(fake.open_calls, 1);
    EXPECT_EQ(fake.fstat_calls, 1);
    EXPECT_EQ(fake.last_open_flags, O_RDWR | O_NONBLOCK | O_CLOEXEC);
  }

  EXPECT_EQ(fake.close_calls, 1);
}

TEST(V4l2DevicePathTest, RejectsOtherRootBeforeAnySyscall) {
  FakeV4l2Syscalls fake;

  const auto result =
      camcore::detail::open_v4l2_device("/tmp/video7", fake.table());

  ASSERT_TRUE(result.error.has_value());
  EXPECT_FALSE(result.fd.has_value());
  EXPECT_EQ(result.error->code, "invalid_device_path");
  EXPECT_EQ(result.error->stage, "path");
  EXPECT_EQ(result.error->operation, "validate_path");
  EXPECT_EQ(result.error->resource, "/tmp/video7");
  EXPECT_FALSE(result.error->error_number.has_value());

  EXPECT_EQ(fake.lstat_calls, 0);
  EXPECT_EQ(fake.open_calls, 0);
  EXPECT_EQ(fake.fstat_calls, 0);
  EXPECT_EQ(fake.close_calls, 0);
}

TEST(V4l2DevicePathTest, RejectsUnknownDevPathBeforeAnySyscall) {
  FakeV4l2Syscalls fake;

  const auto result =
      camcore::detail::open_v4l2_device("/dev/not-video7", fake.table());

  ASSERT_TRUE(result.error.has_value());
  EXPECT_FALSE(result.fd.has_value());
  EXPECT_EQ(result.error->code, "invalid_device_path");
  EXPECT_EQ(result.error->stage, "path");
  EXPECT_EQ(result.error->operation, "validate_path");
  EXPECT_EQ(result.error->resource, "/dev/not-video7");
  EXPECT_FALSE(result.error->error_number.has_value());

  EXPECT_EQ(fake.lstat_calls, 0);
  EXPECT_EQ(fake.open_calls, 0);
  EXPECT_EQ(fake.fstat_calls, 0);
  EXPECT_EQ(fake.close_calls, 0);
}

TEST(V4l2DevicePathTest, RejectsVideoPathWithoutNumberBeforeAnySyscall) {
  FakeV4l2Syscalls fake;

  const auto result =
      camcore::detail::open_v4l2_device("/dev/video", fake.table());

  ASSERT_TRUE(result.error.has_value());
  EXPECT_FALSE(result.fd.has_value());
  EXPECT_EQ(result.error->code, "invalid_device_path");
  EXPECT_EQ(result.error->stage, "path");
  EXPECT_EQ(result.error->operation, "validate_path");
  EXPECT_EQ(result.error->resource, "/dev/video");
  EXPECT_FALSE(result.error->error_number.has_value());

  EXPECT_EQ(fake.lstat_calls, 0);
  EXPECT_EQ(fake.open_calls, 0);
  EXPECT_EQ(fake.fstat_calls, 0);
  EXPECT_EQ(fake.close_calls, 0);
}

TEST(V4l2DevicePathTest, RejectsNonNumericSuffixBeforeAnySyscall) {
  FakeV4l2Syscalls fake;

  const auto result =
      camcore::detail::open_v4l2_device("/dev/videoabc", fake.table());

  ASSERT_TRUE(result.error.has_value());
  EXPECT_FALSE(result.fd.has_value());
  EXPECT_EQ(result.error->code, "invalid_device_path");
  EXPECT_EQ(result.error->operation, "validate_path");
  EXPECT_FALSE(result.error->error_number.has_value());

  EXPECT_EQ(fake.lstat_calls, 0);
  EXPECT_EQ(fake.open_calls, 0);
  EXPECT_EQ(fake.fstat_calls, 0);
  EXPECT_EQ(fake.close_calls, 0);
}

TEST(V4l2DevicePathTest, ReportsLstatFailureBeforeOpen) {
  FakeV4l2Syscalls fake;

  // 模拟：路径不存在。
  fake.lstat_result = -1;
  fake.lstat_errno = ENOENT;

  const auto result =
      camcore::detail::open_v4l2_device("/dev/video7", fake.table());

  // 验证错误报告。
  ASSERT_TRUE(result.error.has_value());
  EXPECT_FALSE(result.fd.has_value());
  EXPECT_EQ(result.error->code, "invalid_device_path");
  EXPECT_EQ(result.error->stage, "path");
  EXPECT_EQ(result.error->operation, "lstat");
  EXPECT_EQ(result.error->resource, "/dev/video7");

  ASSERT_TRUE(result.error->error_number.has_value());
  EXPECT_EQ(*result.error->error_number, ENOENT);

  // 验证失败后没有继续执行。
  EXPECT_EQ(fake.lstat_calls, 1);
  EXPECT_EQ(fake.open_calls, 0);
  EXPECT_EQ(fake.fstat_calls, 0);
  EXPECT_EQ(fake.close_calls, 0);
}

TEST(V4l2DevicePathTest, RejectsRegularFileBeforeOpen) {
  FakeV4l2Syscalls fake;

  // lstat 成功，但路径对应普通文件。
  fake.lstat_mode = S_IFREG;

  const auto result =
      camcore::detail::open_v4l2_device("/dev/video7", fake.table());

  ASSERT_TRUE(result.error.has_value());
  EXPECT_FALSE(result.fd.has_value());

  EXPECT_EQ(result.error->code, "invalid_device_path");
  EXPECT_EQ(result.error->stage, "path");
  EXPECT_EQ(result.error->operation, "validate_device_type");
  EXPECT_EQ(result.error->resource, "/dev/video7");
  EXPECT_FALSE(result.error->error_number.has_value());

  EXPECT_EQ(fake.lstat_calls, 1);
  EXPECT_EQ(fake.open_calls, 0);
  EXPECT_EQ(fake.fstat_calls, 0);
  EXPECT_EQ(fake.close_calls, 0);
}

TEST(V4l2DeviceOpenTest, ReportsOpenFailureWithoutClosingFd) {
  FakeV4l2Syscalls fake;

  // 路径检查正常，但 open 因权限不足失败。
  fake.open_result = -1;
  fake.open_errno = EACCES;

  const auto result =
      camcore::detail::open_v4l2_device("/dev/video7", fake.table());

  ASSERT_TRUE(result.error.has_value());
  EXPECT_FALSE(result.fd.has_value());

  EXPECT_EQ(result.error->code, "device_open_failed");
  EXPECT_EQ(result.error->stage, "open");
  EXPECT_EQ(result.error->operation, "open");
  EXPECT_EQ(result.error->resource, "/dev/video7");

  ASSERT_TRUE(result.error->error_number.has_value());
  EXPECT_EQ(*result.error->error_number, EACCES);

  EXPECT_EQ(fake.lstat_calls, 1);
  EXPECT_EQ(fake.open_calls, 1);
  EXPECT_EQ(fake.fstat_calls, 0);
  EXPECT_EQ(fake.close_calls, 0);
}

TEST(V4l2DeviceOpenTest, ClosesOwnedFdWhenFstatFails) {
  // Arrange: open succeeds, so fd 7 has an owner before fstat fails.
  FakeV4l2Syscalls fake;
  fake.fstat_result = -1;
  fake.fstat_errno = EIO;

  // Act.
  const auto result =
      camcore::detail::open_v4l2_device("/dev/video7", fake.table());

  // Assert: the failure stops before ioctl and does not return the fd.
  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->operation, "fstat");
  EXPECT_FALSE(result.fd.has_value());
  EXPECT_EQ(fake.ioctl_calls, 0);

  // Add the key assertion here: close_calls must equal your prediction.
  EXPECT_EQ(fake.close_calls, 1);
}

TEST(V4l2DeviceOpenTest, ForwardsCloseFailureToCallerProvidedSink) {
  FakeV4l2Syscalls fake;
  fake.close_result = -1;
  fake.close_errno = EIO;
  cleanup_failure_fd = -1;
  cleanup_failure_errno = 0;

  {
    auto result = camcore::detail::open_v4l2_device("/dev/video7", fake.table(),
                                                    &record_cleanup_failure);

    ASSERT_FALSE(result.error.has_value());
    ASSERT_TRUE(result.fd.has_value());
    EXPECT_EQ(result.fd->get(), 7);
  }

  EXPECT_EQ(fake.close_calls, 1);
  EXPECT_EQ(cleanup_failure_fd, 7);
  EXPECT_EQ(cleanup_failure_errno, EIO);
}

TEST(V4l2QueryCapTest, UsesDeviceCapsWhenFlagIsSet) {
  FakeV4l2Syscalls fake;
  fake.querycap_response.capabilities =
      V4L2_CAP_DEVICE_CAPS | V4L2_CAP_VIDEO_CAPTURE;
  fake.querycap_response.device_caps = V4L2_CAP_STREAMING;

  const auto result =
      camcore::detail::query_v4l2_capabilities(41, fake.table());

  ASSERT_FALSE(result.error.has_value());
  ASSERT_TRUE(result.observation.has_value());
  EXPECT_EQ(result.observation->effective_caps, V4L2_CAP_STREAMING);
  ASSERT_EQ(fake.ioctl_fds.size(), 1U);
  EXPECT_EQ(fake.ioctl_fds.front(), 41);
  ASSERT_EQ(fake.ioctl_requests.size(), 1U);
  EXPECT_EQ(fake.ioctl_requests.front(), VIDIOC_QUERYCAP);
}

TEST(V4l2QueryCapTest, UsesCapabilitiesWithoutDeviceCapsFlag) {
  FakeV4l2Syscalls fake;
  fake.querycap_response.capabilities =
      V4L2_CAP_VIDEO_CAPTURE | V4L2_CAP_STREAMING;
  fake.querycap_response.device_caps = V4L2_CAP_META_CAPTURE;

  const auto result =
      camcore::detail::query_v4l2_capabilities(41, fake.table());

  ASSERT_FALSE(result.error.has_value());
  ASSERT_TRUE(result.observation.has_value());
  EXPECT_EQ(result.observation->effective_caps,
            fake.querycap_response.capabilities);
}

TEST(V4l2QueryCapTest, CopiesDriverCardAndBusInfoBoundedly) {
  FakeV4l2Syscalls fake;
  std::fill(std::begin(fake.querycap_response.driver),
            std::end(fake.querycap_response.driver), 'd');
  std::fill(std::begin(fake.querycap_response.card),
            std::end(fake.querycap_response.card), 'c');
  std::fill(std::begin(fake.querycap_response.bus_info),
            std::end(fake.querycap_response.bus_info), 'b');
  fake.querycap_response.version = 0x01010101U;

  const auto result =
      camcore::detail::query_v4l2_capabilities(41, fake.table());

  ASSERT_FALSE(result.error.has_value());
  ASSERT_TRUE(result.observation.has_value());
  EXPECT_EQ(result.observation->driver,
            std::string(sizeof(fake.querycap_response.driver), 'd'));
  EXPECT_EQ(result.observation->card,
            std::string(sizeof(fake.querycap_response.card), 'c'));
  EXPECT_EQ(result.observation->bus_info,
            std::string(sizeof(fake.querycap_response.bus_info), 'b'));
}

TEST(V4l2QueryCapTest, PreservesErrnoOnFailure) {
  FakeV4l2Syscalls fake;
  fake.ioctl_outcomes = {{-1, EIO}};

  const auto result =
      camcore::detail::query_v4l2_capabilities(41, fake.table());

  ASSERT_TRUE(result.error.has_value());
  EXPECT_FALSE(result.observation.has_value());
  EXPECT_EQ(result.error->code, "querycap_failed");
  EXPECT_EQ(result.error->stage, "capability");
  EXPECT_EQ(result.error->operation, "ioctl");
  expect_ioctl_name(*result.error, "VIDIOC_QUERYCAP");
  EXPECT_EQ(result.error->resource, "fd=41");
  ASSERT_TRUE(result.error->error_number.has_value());
  EXPECT_EQ(*result.error->error_number, EIO);
  ASSERT_EQ(fake.ioctl_requests.size(), 1U);
  EXPECT_EQ(fake.ioctl_requests.front(), VIDIOC_QUERYCAP);
  EXPECT_FALSE(result.error->message.empty());

  EXPECT_FALSE(result.error->context.format_index.has_value());
  EXPECT_FALSE(result.error->context.size_index.has_value());
  EXPECT_FALSE(result.error->context.interval_index.has_value());
}

TEST(V4l2QueryCapTest, RetriesEintrOnlyWithinTheConfiguredLimit) {
  constexpr int max_eintr_retries = 3;

  {
    FakeV4l2Syscalls fake;
    fake.ioctl_outcomes = {{-1, EINTR}, {-1, EINTR}, {-1, EINTR}, {0, 0}};

    const auto result =
        camcore::detail::query_v4l2_capabilities(41, fake.table());

    EXPECT_FALSE(result.error.has_value());
    EXPECT_TRUE(result.observation.has_value());
    EXPECT_EQ(fake.ioctl_calls, 1 + max_eintr_retries);
    EXPECT_TRUE(std::all_of(fake.ioctl_requests.begin(),
                            fake.ioctl_requests.end(),
                            [](const unsigned long request) {
                              return request == VIDIOC_QUERYCAP;
                            }));
  }

  {
    FakeV4l2Syscalls fake;
    fake.ioctl_outcomes = {
        {-1, EINTR}, {-1, EINTR}, {-1, EINTR}, {-1, EINTR}, {0, 0}};

    const auto result =
        camcore::detail::query_v4l2_capabilities(41, fake.table());

    ASSERT_TRUE(result.error.has_value());
    EXPECT_FALSE(result.observation.has_value());
    ASSERT_TRUE(result.error->error_number.has_value());
    EXPECT_EQ(*result.error->error_number, EINTR);
    EXPECT_EQ(fake.ioctl_calls, 1 + max_eintr_retries);
  }

  {
    FakeV4l2Syscalls fake;
    fake.ioctl_outcomes = {{-1, EIO}, {0, 0}};

    const auto result =
        camcore::detail::query_v4l2_capabilities(41, fake.table());

    ASSERT_TRUE(result.error.has_value());
    EXPECT_FALSE(result.observation.has_value());
    ASSERT_TRUE(result.error->error_number.has_value());
    EXPECT_EQ(*result.error->error_number, EIO);
    EXPECT_EQ(fake.ioctl_calls, 1);
  }
}
