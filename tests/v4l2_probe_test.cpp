#include <gtest/gtest.h>

#include "../src/v4l2_probe.hpp"
#include <fcntl.h>
#include <sys/stat.h>

namespace {

class FakeV4l2Syscalls final {
public:
  int lstat_calls{0};
  int fstat_calls{0};
  int open_calls{0};
  int close_calls{0};
  int last_open_flags{0};
  int open_result{7};

  [[nodiscard]] camcore::detail::V4l2Syscalls table() noexcept {
    active_ = this;

    return {
        &fake_lstat, nullptr, &fake_fstat, &fake_open,
        &fake_close, nullptr, nullptr,     nullptr,
    };
  }

private:
  inline static FakeV4l2Syscalls *active_{nullptr};

  static int fake_lstat(const char *, struct stat *result) noexcept {
    ++active_->lstat_calls;
    *result = {};
    result->st_mode = S_IFCHR;
    return 0;
  }

  static int fake_fstat(const int, struct stat *result) noexcept {
    ++active_->fstat_calls;
    *result = {};
    result->st_mode = S_IFCHR;
    return 0;
  }

  static int fake_open(const char *, const int flags) noexcept {
    ++active_->open_calls;
    active_->last_open_flags = flags;
    return active_->open_result;
  }

  static int fake_close(const int) noexcept {
    ++active_->close_calls;
    return 0;
  }
};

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
