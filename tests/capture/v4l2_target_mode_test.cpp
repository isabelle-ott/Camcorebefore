#include "v4l2_probe_test_support.hpp"

#include <linux/videodev2.h>

#include <cerrno>
#include <optional>

namespace {

camcore::detail::V4l2FrameSizeObservation target_size() {
  return {
      camcore::detail::V4l2FrameSizeKind::Discrete,
      1280U,
      720U,
      std::nullopt,
      std::nullopt,
  };
}

camcore::detail::V4l2FrameIntervalObservation target_interval() {
  return {
      camcore::detail::V4l2FrameIntervalKind::Discrete,
      camcore::detail::V4l2Rational{1U, 30U},
      std::nullopt,
  };
}

} // namespace
TEST(V4l2TargetModeTest, MatchesExactDiscreteMjpeg1280x720At30Fps) {
  const camcore::detail::V4l2FrameSizeObservation size{
      camcore::detail::V4l2FrameSizeKind::Discrete,
      1280U,
      720U,
      std::nullopt,
      std::nullopt,
  };

  const camcore::detail::V4l2FrameIntervalObservation interval{
      camcore::detail::V4l2FrameIntervalKind::Discrete,
      camcore::detail::V4l2Rational{1U, 30U},
      std::nullopt,
  };

  EXPECT_TRUE(camcore::detail::matches_target_v4l2_mode(V4L2_PIX_FMT_MJPEG,
                                                        size, interval));
}

TEST(V4l2TargetModeTest, RejectsWrongPixelFormat) {
  EXPECT_FALSE(camcore::detail::matches_target_v4l2_mode(
      V4L2_PIX_FMT_YUYV, target_size(), target_interval()));
}

TEST(V4l2TargetModeTest, RejectsWrongFrameSize) {
  auto size = target_size();
  size.width = 640U;

  EXPECT_FALSE(camcore::detail::matches_target_v4l2_mode(
      V4L2_PIX_FMT_MJPEG, size, target_interval()));
}

TEST(V4l2TargetModeTest, RejectsWrongFrameInterval) {
  auto interval = target_interval();
  interval.interval = camcore::detail::V4l2Rational{1U, 60U};

  EXPECT_FALSE(camcore::detail::matches_target_v4l2_mode(
      V4L2_PIX_FMT_MJPEG, target_size(), interval));
}

TEST(V4l2TargetModeTest, MatchesReachableStepwiseFrameSize) {
  const camcore::detail::V4l2FrameSizeObservation size{
      camcore::detail::V4l2FrameSizeKind::Stepwise,
      std::nullopt,
      std::nullopt,
      camcore::detail::V4l2UnsignedRange{320U, 1920U, 160U},
      camcore::detail::V4l2UnsignedRange{240U, 1080U, 120U},
  };

  EXPECT_TRUE(camcore::detail::matches_target_v4l2_mode(
      V4L2_PIX_FMT_MJPEG, size, target_interval()));
}

TEST(V4l2TargetModeTest, RejectsUnreachableStepwiseFrameSize) {
  const camcore::detail::V4l2FrameSizeObservation size{
      camcore::detail::V4l2FrameSizeKind::Stepwise,
      std::nullopt,
      std::nullopt,
      camcore::detail::V4l2UnsignedRange{320U, 1920U, 256U},
      camcore::detail::V4l2UnsignedRange{240U, 1080U, 120U},
  };

  EXPECT_FALSE(camcore::detail::matches_target_v4l2_mode(
      V4L2_PIX_FMT_MJPEG, size, target_interval()));
}

TEST(V4l2TargetModeTest, MatchesReachableStepwiseFrameInterval) {
  const camcore::detail::V4l2FrameIntervalObservation interval{
      camcore::detail::V4l2FrameIntervalKind::Stepwise,
      std::nullopt,
      camcore::detail::V4l2RationalRange{
          {1U, 60U},
          {1U, 15U},
          {1U, 120U},
      },
  };

  EXPECT_TRUE(camcore::detail::matches_target_v4l2_mode(
      V4L2_PIX_FMT_MJPEG, target_size(), interval));
}

TEST(V4l2TargetModeTest, RejectsEquivalentButNonExactDiscreteInterval) {
  auto interval = target_interval();
  interval.interval = camcore::detail::V4l2Rational{2U, 60U};

  EXPECT_FALSE(camcore::detail::matches_target_v4l2_mode(
      V4L2_PIX_FMT_MJPEG, target_size(), interval));
}

TEST(V4l2TargetModeTest, RejectsUnreachableStepwiseFrameInterval) {
  const camcore::detail::V4l2FrameIntervalObservation interval{
      camcore::detail::V4l2FrameIntervalKind::Stepwise,
      std::nullopt,
      camcore::detail::V4l2RationalRange{
          {1U, 60U},
          {1U, 15U},
          {1U, 100U},
      },
  };

  EXPECT_FALSE(camcore::detail::matches_target_v4l2_mode(
      V4L2_PIX_FMT_MJPEG, target_size(), interval));
}

TEST(V4l2TargetModeTest, RejectsUnreachableStepwiseIntervalAtUint32Limits) {
  const camcore::detail::V4l2FrameIntervalObservation interval{
      camcore::detail::V4l2FrameIntervalKind::Stepwise,
      std::nullopt,
      camcore::detail::V4l2RationalRange{
          {143165576U, 4294967281U},
          {1U, 15U},
          {4151801734U, 4294960756U},
      },
  };

  EXPECT_FALSE(camcore::detail::matches_target_v4l2_mode(
      V4L2_PIX_FMT_MJPEG, target_size(), interval));
}

TEST(V4l2TargetModeTest, MatchesContinuousFrameSizeRange) {
  const camcore::detail::V4l2FrameSizeObservation size{
      camcore::detail::V4l2FrameSizeKind::Continuous,
      std::nullopt,
      std::nullopt,
      camcore::detail::V4l2UnsignedRange{320U, 1920U, 1U},
      camcore::detail::V4l2UnsignedRange{240U, 1080U, 1U},
  };

  EXPECT_TRUE(camcore::detail::matches_target_v4l2_mode(
      V4L2_PIX_FMT_MJPEG, size, target_interval()));
}

TEST(V4l2TargetModeTest, MatchesContinuousFrameIntervalRange) {
  const camcore::detail::V4l2FrameIntervalObservation interval{
      camcore::detail::V4l2FrameIntervalKind::Continuous,
      std::nullopt,
      camcore::detail::V4l2RationalRange{
          {1U, 60U},
          {1U, 15U},
          {1U, 1000U},
      },
  };

  EXPECT_TRUE(camcore::detail::matches_target_v4l2_mode(
      V4L2_PIX_FMT_MJPEG, target_size(), interval));
}

TEST(V4l2TargetModeProbeTest, ReportsPresentForCompleteTargetMode) {
  FakeV4l2Syscalls fake;

  v4l2_fmtdesc format{};
  format.pixelformat = V4L2_PIX_FMT_MJPEG;
  fake.enum_format_responses = {format};

  v4l2_frmsizeenum size{};
  size.type = V4L2_FRMSIZE_TYPE_DISCRETE;
  size.discrete.width = 1280U;
  size.discrete.height = 720U;
  fake.enum_frame_size_responses = {size};

  v4l2_frmivalenum interval{};
  interval.type = V4L2_FRMIVAL_TYPE_DISCRETE;
  interval.discrete = {1U, 30U};
  fake.enum_frame_interval_responses = {interval};

  const auto result = camcore::detail::probe_target_v4l2_mode(41, fake.table());

  EXPECT_EQ(result.status, camcore::detail::V4l2TargetModeStatus::Present);
  EXPECT_FALSE(result.error.has_value());
}

TEST(V4l2TargetModeProbeTest, ReportsMissingAfterCompleteEnumeration) {
  FakeV4l2Syscalls fake;

  v4l2_fmtdesc format{};
  format.pixelformat = V4L2_PIX_FMT_YUYV;
  fake.enum_format_responses = {format};

  const auto result = camcore::detail::probe_target_v4l2_mode(41, fake.table());

  EXPECT_EQ(result.status, camcore::detail::V4l2TargetModeStatus::Missing);
  EXPECT_FALSE(result.error.has_value());
}

TEST(V4l2TargetModeProbeTest, ReportsUnknownWhenEnumerationFails) {
  FakeV4l2Syscalls fake;
  fake.ioctl_outcomes = {{-1, EIO}};

  const auto result = camcore::detail::probe_target_v4l2_mode(41, fake.table());

  EXPECT_EQ(result.status, camcore::detail::V4l2TargetModeStatus::Unknown);
  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->code, "format_enumeration_failed");
  EXPECT_EQ(result.error->error_number, EIO);
}

TEST(V4l2TargetModeProbeTest, ReportsUnknownWhenSizeEnumerationFails) {
  FakeV4l2Syscalls fake;

  v4l2_fmtdesc format{};
  format.pixelformat = V4L2_PIX_FMT_MJPEG;
  fake.enum_format_responses = {format};
  fake.ioctl_outcomes = {
      {0, 0},
      {-1, EINVAL},
      {-1, EIO},
  };

  const auto result = camcore::detail::probe_target_v4l2_mode(41, fake.table());

  EXPECT_EQ(result.status, camcore::detail::V4l2TargetModeStatus::Unknown);
  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->code, "frame_size_enumeration_failed");
  EXPECT_EQ(result.error->error_number, EIO);
}

TEST(V4l2TargetModeProbeTest, ReportsUnknownWhenIntervalEnumerationFails) {
  FakeV4l2Syscalls fake;

  v4l2_fmtdesc format{};
  format.pixelformat = V4L2_PIX_FMT_MJPEG;
  fake.enum_format_responses = {format};

  v4l2_frmsizeenum size{};
  size.type = V4L2_FRMSIZE_TYPE_DISCRETE;
  size.discrete = {1280U, 720U};
  fake.enum_frame_size_responses = {size};

  fake.ioctl_outcomes = {
      {0, 0}, {-1, EINVAL}, {0, 0}, {-1, EINVAL}, {-1, EIO},
  };

  const auto result = camcore::detail::probe_target_v4l2_mode(41, fake.table());

  EXPECT_EQ(result.status, camcore::detail::V4l2TargetModeStatus::Unknown);
  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->code, "frame_interval_enumeration_failed");
  EXPECT_EQ(result.error->error_number, EIO);
}
