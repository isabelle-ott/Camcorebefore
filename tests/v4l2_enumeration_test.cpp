#include "v4l2_probe_test_support.hpp"

TEST(V4l2FormatEnumerationTest, TreatsEinvalAtFirstIndexAsEmptyEnumeration) {
  FakeV4l2Syscalls fake;
  fake.ioctl_outcomes = {{-1, EINVAL}};

  const auto result = camcore::detail::enumerate_v4l2_formats(41, fake.table());

  EXPECT_FALSE(result.error.has_value());
  EXPECT_TRUE(result.formats.empty());

  ASSERT_EQ(fake.ioctl_requests.size(), 1U);
  EXPECT_EQ(fake.ioctl_requests.front(), VIDIOC_ENUM_FMT);
}

TEST(V4l2FormatEnumerationTest, ReturnsOneFormatThenStopsAtEinval) {
  FakeV4l2Syscalls fake;

  v4l2_fmtdesc format{};
  format.pixelformat = V4L2_PIX_FMT_MJPEG;
  format.flags = V4L2_FMT_FLAG_COMPRESSED;

  const std::string description{"Motion-JPEG"};
  std::copy(description.begin(), description.end(), format.description);

  fake.enum_format_responses = {format};
  fake.ioctl_outcomes = {
      {0, 0},
      {-1, EINVAL},
  };

  const auto result = camcore::detail::enumerate_v4l2_formats(41, fake.table());

  ASSERT_FALSE(result.error.has_value());
  ASSERT_EQ(result.formats.size(), 1U);

  EXPECT_EQ(result.formats[0].pixel_format, V4L2_PIX_FMT_MJPEG);
  EXPECT_EQ(result.formats[0].fourcc, "MJPG");
  EXPECT_EQ(result.formats[0].description, "Motion-JPEG");
  EXPECT_EQ(result.formats[0].flags, V4L2_FMT_FLAG_COMPRESSED);

  ASSERT_EQ(fake.ioctl_requests.size(), 2U);
  EXPECT_EQ(fake.ioctl_requests[0], VIDIOC_ENUM_FMT);
  EXPECT_EQ(fake.ioctl_requests[1], VIDIOC_ENUM_FMT);
}

TEST(V4l2FormatEnumerationTest, ReturnsStructuredErrorForNonEinvalFailure) {
  FakeV4l2Syscalls fake;

  v4l2_fmtdesc format{};
  format.pixelformat = V4L2_PIX_FMT_MJPEG;

  fake.enum_format_responses = {format};
  fake.ioctl_outcomes = {
      {0, 0},
      {-1, EIO},
  };

  const auto result = camcore::detail::enumerate_v4l2_formats(41, fake.table());

  ASSERT_TRUE(result.error.has_value());
  ASSERT_EQ(result.formats.size(), 1U);

  EXPECT_EQ(result.error->code, "format_enumeration_failed");
  EXPECT_EQ(result.error->stage, "format");
  EXPECT_EQ(result.error->operation, "ioctl");
  expect_ioctl_name(*result.error, "VIDIOC_ENUM_FMT");
  EXPECT_EQ(result.error->resource, "fd=41");

  ASSERT_TRUE(result.error->error_number.has_value());
  EXPECT_EQ(*result.error->error_number, EIO);

  ASSERT_TRUE(result.error->context.format_index.has_value());
  EXPECT_EQ(*result.error->context.format_index, 1U);
  EXPECT_FALSE(result.error->context.size_index.has_value());
  EXPECT_FALSE(result.error->context.interval_index.has_value());
}

TEST(V4l2FormatEnumerationTest, StopsAtMaximumFormatEntryLimit) {
  constexpr std::size_t maximum_format_entries = 64U;
  FakeV4l2Syscalls fake;

  v4l2_fmtdesc format{};
  format.pixelformat = V4L2_PIX_FMT_MJPEG;

  // 模拟异常驱动：超过合理上限后仍不断返回格式。
  fake.enum_format_responses.assign(maximum_format_entries + 1U, format);
  fake.ioctl_outcomes.assign(maximum_format_entries + 1U, {0, 0});

  const auto result = camcore::detail::enumerate_v4l2_formats(41, fake.table());

  // EXPECT_FALSE(result.error.has_value());
  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->code, "format_enumeration_limit_reached");
  EXPECT_EQ(result.error->stage, "format");
  EXPECT_EQ(result.error->operation, "enumerate");
  expect_ioctl_name(*result.error, "VIDIOC_ENUM_FMT");
  EXPECT_FALSE(result.error->error_number.has_value());

  ASSERT_TRUE(result.error->context.format_index.has_value());
  EXPECT_EQ(*result.error->context.format_index, maximum_format_entries);

  EXPECT_EQ(result.formats.size(), maximum_format_entries);
  EXPECT_EQ(fake.ioctl_calls, static_cast<int>(maximum_format_entries));
}

TEST(V4l2FormatEnumerationTest, RetriesEintrThenReturnsFormat) {
  FakeV4l2Syscalls fake;

  v4l2_fmtdesc format{};
  format.pixelformat = V4L2_PIX_FMT_MJPEG;
  fake.enum_format_responses = {format};

  fake.ioctl_outcomes = {
      {-1, EINTR},
      {0, 0},
      {-1, EINVAL},
  };

  const auto result =

      camcore::detail::enumerate_v4l2_formats(41, fake.table());

  ASSERT_FALSE(result.error.has_value());
  ASSERT_EQ(result.formats.size(), 1U);
  EXPECT_EQ(result.formats[0].pixel_format, V4L2_PIX_FMT_MJPEG);
  EXPECT_EQ(fake.ioctl_calls, 3);
}

TEST(V4l2FrameSizeEnumerationTest, ReturnsOneDiscreteSizeThenStopsAtEinval) {
  FakeV4l2Syscalls fake;

  v4l2_frmsizeenum frame_size{};
  frame_size.type = V4L2_FRMSIZE_TYPE_DISCRETE;
  frame_size.discrete.width = 1280U;
  frame_size.discrete.height = 720U;

  fake.enum_frame_size_responses = {frame_size};
  fake.ioctl_outcomes = {
      {0, 0},
      {-1, EINVAL},
  };

  const auto result = camcore::detail::enumerate_v4l2_frame_sizes(
      41, V4L2_PIX_FMT_MJPEG, fake.table());

  ASSERT_FALSE(result.error.has_value());
  ASSERT_EQ(result.sizes.size(), 1U);

  const auto &size = result.sizes.front();

  EXPECT_EQ(size.kind, camcore::detail::V4l2FrameSizeKind::Discrete);

  ASSERT_TRUE(size.width.has_value());
  ASSERT_TRUE(size.height.has_value());
  EXPECT_EQ(*size.width, 1280U);
  EXPECT_EQ(*size.height, 720U);

  EXPECT_FALSE(size.width_range.has_value());
  EXPECT_FALSE(size.height_range.has_value());

  ASSERT_EQ(fake.ioctl_requests.size(), 2U);
  EXPECT_EQ(fake.ioctl_requests[0], VIDIOC_ENUM_FRAMESIZES);
  EXPECT_EQ(fake.ioctl_requests[1], VIDIOC_ENUM_FRAMESIZES);
}

TEST(V4l2FrameSizeEnumerationTest,
     ReturnsOneStepwiseSizeRangeThenStopsAtEinval) {
  FakeV4l2Syscalls fake;

  v4l2_frmsizeenum frame_size{};
  frame_size.type = V4L2_FRMSIZE_TYPE_STEPWISE;

  frame_size.stepwise.min_width = 320U;
  frame_size.stepwise.max_width = 1920U;
  frame_size.stepwise.step_width = 16U;

  frame_size.stepwise.min_height = 240U;
  frame_size.stepwise.max_height = 1080U;
  frame_size.stepwise.step_height = 8U;

  fake.enum_frame_size_responses = {frame_size};
  fake.ioctl_outcomes = {
      {0, 0},
      {-1, EINVAL},
  };

  const auto result = camcore::detail::enumerate_v4l2_frame_sizes(
      41, V4L2_PIX_FMT_MJPEG, fake.table());

  ASSERT_FALSE(result.error.has_value());
  ASSERT_EQ(result.sizes.size(), 1U);

  const auto &size = result.sizes.front();

  EXPECT_EQ(size.kind, camcore::detail::V4l2FrameSizeKind::Stepwise);

  // 范围类型不能伪装成一个离散尺寸。
  EXPECT_FALSE(size.width.has_value());
  EXPECT_FALSE(size.height.has_value());

  ASSERT_TRUE(size.width_range.has_value());
  EXPECT_EQ(size.width_range->minimum, 320U);
  EXPECT_EQ(size.width_range->maximum, 1920U);
  EXPECT_EQ(size.width_range->step, 16U);

  ASSERT_TRUE(size.height_range.has_value());
  EXPECT_EQ(size.height_range->minimum, 240U);
  EXPECT_EQ(size.height_range->maximum, 1080U);
  EXPECT_EQ(size.height_range->step, 8U);
}

TEST(V4l2FrameSizeEnumerationTest,
     ReturnsOneContinuousSizeRangeThenStopsAtEinval) {
  FakeV4l2Syscalls fake;

  v4l2_frmsizeenum frame_size{};
  frame_size.type = V4L2_FRMSIZE_TYPE_CONTINUOUS;

  frame_size.stepwise.min_width = 320U;
  frame_size.stepwise.max_width = 1920U;
  frame_size.stepwise.step_width = 1U;

  frame_size.stepwise.min_height = 240U;
  frame_size.stepwise.max_height = 1080U;
  frame_size.stepwise.step_height = 1U;

  fake.enum_frame_size_responses = {frame_size};
  fake.ioctl_outcomes = {
      {0, 0},
      {-1, EINVAL},
  };

  const auto result = camcore::detail::enumerate_v4l2_frame_sizes(
      41, V4L2_PIX_FMT_MJPEG, fake.table());

  ASSERT_FALSE(result.error.has_value());
  ASSERT_EQ(result.sizes.size(), 1U);

  const auto &size = result.sizes.front();

  EXPECT_EQ(size.kind, camcore::detail::V4l2FrameSizeKind::Continuous);

  EXPECT_FALSE(size.width.has_value());
  EXPECT_FALSE(size.height.has_value());

  ASSERT_TRUE(size.width_range.has_value());
  EXPECT_EQ(size.width_range->minimum, 320U);
  EXPECT_EQ(size.width_range->maximum, 1920U);
  EXPECT_EQ(size.width_range->step, 1U);

  ASSERT_TRUE(size.height_range.has_value());
  EXPECT_EQ(size.height_range->minimum, 240U);
  EXPECT_EQ(size.height_range->maximum, 1080U);
  EXPECT_EQ(size.height_range->step, 1U);
}

TEST(V4l2FrameSizeEnumerationTest, RetriesEintrThenReturnsSize) {
  FakeV4l2Syscalls fake;

  v4l2_frmsizeenum frame_size{};
  frame_size.type = V4L2_FRMSIZE_TYPE_DISCRETE;
  frame_size.discrete.width = 1280U;
  frame_size.discrete.height = 720U;

  fake.enum_frame_size_responses = {frame_size};
  fake.ioctl_outcomes = {
      {-1, EINTR},
      {0, 0},
      {-1, EINVAL},
  };

  const auto result = camcore::detail::enumerate_v4l2_frame_sizes(
      41, V4L2_PIX_FMT_MJPEG, fake.table());

  ASSERT_FALSE(result.error.has_value());
  ASSERT_EQ(result.sizes.size(), 1U);
  EXPECT_EQ(fake.ioctl_calls, 3);
}

TEST(V4l2FrameSizeEnumerationTest, PreservesNonEinvalFailureAndSizeIndex) {
  FakeV4l2Syscalls fake;

  v4l2_frmsizeenum frame_size{};
  frame_size.type = V4L2_FRMSIZE_TYPE_DISCRETE;
  frame_size.discrete.width = 1280U;
  frame_size.discrete.height = 720U;

  fake.enum_frame_size_responses = {frame_size};
  fake.ioctl_outcomes = {
      {0, 0},
      {-1, EIO},
  };

  const auto result = camcore::detail::enumerate_v4l2_frame_sizes(
      41, V4L2_PIX_FMT_MJPEG, fake.table());

  ASSERT_TRUE(result.error.has_value());
  ASSERT_EQ(result.sizes.size(), 1U);

  EXPECT_EQ(result.error->code, "frame_size_enumeration_failed");
  EXPECT_EQ(result.error->stage, "frame_size");
  EXPECT_EQ(result.error->operation, "ioctl");
  expect_ioctl_name(*result.error, "VIDIOC_ENUM_FRAMESIZES");

  ASSERT_TRUE(result.error->error_number.has_value());
  EXPECT_EQ(*result.error->error_number, EIO);

  EXPECT_FALSE(result.error->context.format_index.has_value());
  ASSERT_TRUE(result.error->context.size_index.has_value());
  EXPECT_EQ(*result.error->context.size_index, 1U);

  EXPECT_FALSE(result.error->context.interval_index.has_value());
}

TEST(V4l2FrameSizeEnumerationTest, StopsAtMaximumFrameSizeEntryLimit) {
  constexpr std::size_t maximum_frame_size_entries = 64U;
  FakeV4l2Syscalls fake;

  v4l2_frmsizeenum frame_size{};
  frame_size.type = V4L2_FRMSIZE_TYPE_DISCRETE;
  frame_size.discrete.width = 1280U;
  frame_size.discrete.height = 720U;

  fake.enum_frame_size_responses.assign(maximum_frame_size_entries + 1U,
                                        frame_size);
  fake.ioctl_outcomes.assign(maximum_frame_size_entries + 1U, {0, 0});

  const auto result = camcore::detail::enumerate_v4l2_frame_sizes(
      41, V4L2_PIX_FMT_MJPEG, fake.table());

  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->code, "frame_size_enumeration_limit_reached");
  EXPECT_EQ(result.error->operation, "enumerate");
  EXPECT_FALSE(result.error->error_number.has_value());

  ASSERT_TRUE(result.error->context.size_index.has_value());
  EXPECT_EQ(*result.error->context.size_index, maximum_frame_size_entries);

  EXPECT_EQ(result.sizes.size(), maximum_frame_size_entries);
  EXPECT_EQ(fake.ioctl_calls, static_cast<int>(maximum_frame_size_entries));
}

TEST(V4l2FrameIntervalEnumerationTest,
     ReturnsOneDiscreteIntervalThenStopsAtEinval) {
  FakeV4l2Syscalls fake;

  v4l2_frmivalenum interval{};
  interval.type = V4L2_FRMIVAL_TYPE_DISCRETE;
  interval.discrete.numerator = 1U;
  interval.discrete.denominator = 30U;

  fake.enum_frame_interval_responses = {interval};
  fake.ioctl_outcomes = {
      {0, 0},
      {-1, EINVAL},
  };

  const auto result = camcore::detail::enumerate_v4l2_frame_intervals(
      41, V4L2_PIX_FMT_MJPEG, 1280U, 720U, fake.table());

  ASSERT_FALSE(result.error.has_value());
  ASSERT_EQ(result.intervals.size(), 1U);

  const auto &observation = result.intervals.front();

  EXPECT_EQ(observation.kind, camcore::detail::V4l2FrameIntervalKind::Discrete);

  ASSERT_TRUE(observation.interval.has_value());
  EXPECT_EQ(observation.interval->numerator, 1U);
  EXPECT_EQ(observation.interval->denominator, 30U);

  EXPECT_FALSE(observation.range.has_value());

  ASSERT_EQ(fake.ioctl_requests.size(), 2U);
  EXPECT_EQ(fake.ioctl_requests[0], VIDIOC_ENUM_FRAMEINTERVALS);
  EXPECT_EQ(fake.ioctl_requests[1], VIDIOC_ENUM_FRAMEINTERVALS);
}

TEST(V4l2FrameIntervalEnumerationTest,
     RejectsDiscreteIntervalWithZeroDenominator) {
  FakeV4l2Syscalls fake;

  v4l2_frmivalenum interval{};
  interval.type = V4L2_FRMIVAL_TYPE_DISCRETE;
  interval.discrete.numerator = 1U;
  interval.discrete.denominator = 0U;

  fake.enum_frame_interval_responses = {interval};
  fake.ioctl_outcomes = {{0, 0}};

  const auto result = camcore::detail::enumerate_v4l2_frame_intervals(
      41, V4L2_PIX_FMT_MJPEG, 1280U, 720U, fake.table());

  ASSERT_TRUE(result.error.has_value());
  EXPECT_TRUE(result.intervals.empty());

  EXPECT_EQ(result.error->code, "invalid_frame_interval");
  EXPECT_EQ(result.error->stage, "frame_interval");
  EXPECT_EQ(result.error->operation, "decode");
  expect_ioctl_name(*result.error, "VIDIOC_ENUM_FRAMEINTERVALS");
  EXPECT_FALSE(result.error->error_number.has_value());

  ASSERT_TRUE(result.error->context.interval_index.has_value());
  EXPECT_EQ(*result.error->context.interval_index, 0U);
}

TEST(V4l2FrameIntervalEnumerationTest, ReturnsStepwiseIntervalRange) {
  FakeV4l2Syscalls fake;

  v4l2_frmivalenum interval{};
  interval.type = V4L2_FRMIVAL_TYPE_STEPWISE;

  interval.stepwise.min = {1U, 60U};
  interval.stepwise.max = {1U, 15U};
  interval.stepwise.step = {1U, 120U};

  fake.enum_frame_interval_responses = {interval};
  fake.ioctl_outcomes = {
      {0, 0},
      {-1, EINVAL},
  };

  const auto result = camcore::detail::enumerate_v4l2_frame_intervals(
      41, V4L2_PIX_FMT_MJPEG, 1280U, 720U, fake.table());

  ASSERT_FALSE(result.error.has_value());
  ASSERT_EQ(result.intervals.size(), 1U);

  const auto &observation = result.intervals.front();

  EXPECT_EQ(observation.kind, camcore::detail::V4l2FrameIntervalKind::Stepwise);
  EXPECT_FALSE(observation.interval.has_value());
  ASSERT_TRUE(observation.range.has_value());

  EXPECT_EQ(observation.range->minimum.numerator, 1U);
  EXPECT_EQ(observation.range->minimum.denominator, 60U);
  EXPECT_EQ(observation.range->maximum.numerator, 1U);
  EXPECT_EQ(observation.range->maximum.denominator, 15U);
  EXPECT_EQ(observation.range->step.numerator, 1U);
  EXPECT_EQ(observation.range->step.denominator, 120U);
}

TEST(V4l2FrameIntervalEnumerationTest, ReturnsContinuousIntervalRange) {
  FakeV4l2Syscalls fake;

  v4l2_frmivalenum interval{};
  interval.type = V4L2_FRMIVAL_TYPE_CONTINUOUS;

  interval.stepwise.min = {1U, 60U};
  interval.stepwise.max = {1U, 15U};
  interval.stepwise.step = {1U, 1000U};

  fake.enum_frame_interval_responses = {interval};
  fake.ioctl_outcomes = {
      {0, 0},
      {-1, EINVAL},
  };

  const auto result = camcore::detail::enumerate_v4l2_frame_intervals(
      41, V4L2_PIX_FMT_MJPEG, 1280U, 720U, fake.table());

  ASSERT_FALSE(result.error.has_value());
  ASSERT_EQ(result.intervals.size(), 1U);

  const auto &observation = result.intervals.front();

  EXPECT_EQ(observation.kind,
            camcore::detail::V4l2FrameIntervalKind::Continuous);
  EXPECT_FALSE(observation.interval.has_value());
  ASSERT_TRUE(observation.range.has_value());

  EXPECT_EQ(observation.range->minimum.denominator, 60U);
  EXPECT_EQ(observation.range->maximum.denominator, 15U);
  EXPECT_EQ(observation.range->step.denominator, 1000U);
}

TEST(V4l2FrameIntervalEnumerationTest, RejectsRangeContainingZeroDenominator) {
  FakeV4l2Syscalls fake;

  v4l2_frmivalenum interval{};
  interval.type = V4L2_FRMIVAL_TYPE_STEPWISE;
  interval.stepwise.min = {1U, 60U};
  interval.stepwise.max = {1U, 15U};
  interval.stepwise.step = {1U, 0U};

  fake.enum_frame_interval_responses = {interval};
  fake.ioctl_outcomes = {{0, 0}};

  const auto result = camcore::detail::enumerate_v4l2_frame_intervals(
      41, V4L2_PIX_FMT_MJPEG, 1280U, 720U, fake.table());

  ASSERT_TRUE(result.error.has_value());
  EXPECT_TRUE(result.intervals.empty());
  EXPECT_EQ(result.error->code, "invalid_frame_interval");
  EXPECT_EQ(result.error->operation, "decode");

  ASSERT_TRUE(result.error->context.interval_index.has_value());
  EXPECT_EQ(*result.error->context.interval_index, 0U);
}

TEST(V4l2FrameIntervalEnumerationTest, RetriesEintrThenReturnsInterval) {
  FakeV4l2Syscalls fake;

  v4l2_frmivalenum interval{};
  interval.type = V4L2_FRMIVAL_TYPE_DISCRETE;
  interval.discrete.numerator = 1U;
  interval.discrete.denominator = 30U;

  fake.enum_frame_interval_responses = {interval};
  fake.ioctl_outcomes = {
      {-1, EINTR},
      {0, 0},
      {-1, EINVAL},
  };

  const auto result = camcore::detail::enumerate_v4l2_frame_intervals(
      41, V4L2_PIX_FMT_MJPEG, 1280U, 720U, fake.table());

  ASSERT_FALSE(result.error.has_value());
  ASSERT_EQ(result.intervals.size(), 1U);
  EXPECT_EQ(fake.ioctl_calls, 3);
}

TEST(V4l2FrameIntervalEnumerationTest, StopsAtMaximumFrameIntervalEntryLimit) {
  constexpr std::size_t maximum_interval_entries = 64U;
  FakeV4l2Syscalls fake;

  v4l2_frmivalenum interval{};
  interval.type = V4L2_FRMIVAL_TYPE_DISCRETE;
  interval.discrete.numerator = 1U;
  interval.discrete.denominator = 30U;

  fake.enum_frame_interval_responses.assign(maximum_interval_entries + 1U,
                                            interval);
  fake.ioctl_outcomes.assign(maximum_interval_entries + 1U, {0, 0});

  const auto result = camcore::detail::enumerate_v4l2_frame_intervals(
      41, V4L2_PIX_FMT_MJPEG, 1280U, 720U, fake.table());

  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->code, "frame_interval_enumeration_limit_reached");
  EXPECT_EQ(result.error->operation, "enumerate");
  EXPECT_FALSE(result.error->error_number.has_value());

  ASSERT_TRUE(result.error->context.interval_index.has_value());
  EXPECT_EQ(*result.error->context.interval_index, maximum_interval_entries);

  EXPECT_EQ(result.intervals.size(), maximum_interval_entries);
  EXPECT_EQ(fake.ioctl_calls, static_cast<int>(maximum_interval_entries));
}

TEST(V4l2FrameIntervalEnumerationTest,
     PreservesPartialResultAndIndexForNonEinvalFailure) {
  FakeV4l2Syscalls fake;

  v4l2_frmivalenum interval{};
  interval.type = V4L2_FRMIVAL_TYPE_DISCRETE;
  interval.discrete = {1U, 30U};

  fake.enum_frame_interval_responses = {interval};
  fake.ioctl_outcomes = {
      {0, 0},
      {-1, EIO},
  };

  const auto result = camcore::detail::enumerate_v4l2_frame_intervals(
      41, V4L2_PIX_FMT_MJPEG, 1280U, 720U, fake.table());

  ASSERT_TRUE(result.error.has_value());
  ASSERT_EQ(result.intervals.size(), 1U);
  EXPECT_EQ(result.error->code, "frame_interval_enumeration_failed");
  EXPECT_EQ(result.error->error_number, EIO);
  ASSERT_TRUE(result.error->context.interval_index.has_value());
  EXPECT_EQ(*result.error->context.interval_index, 1U);
}

TEST(V4l2FormatEnumerationTest, StopsAfterMaximumEintrRetries) {
  FakeV4l2Syscalls fake;
  fake.ioctl_outcomes.assign(4U, {-1, EINTR});

  const auto result = camcore::detail::enumerate_v4l2_formats(41, fake.table());

  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->error_number, EINTR);
  EXPECT_EQ(fake.ioctl_calls, 4);
}

TEST(V4l2FrameSizeEnumerationTest, StopsAfterMaximumEintrRetries) {
  FakeV4l2Syscalls fake;
  fake.ioctl_outcomes.assign(4U, {-1, EINTR});

  const auto result = camcore::detail::enumerate_v4l2_frame_sizes(
      41, V4L2_PIX_FMT_MJPEG, fake.table());

  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->error_number, EINTR);
  EXPECT_EQ(fake.ioctl_calls, 4);
}

TEST(V4l2FrameIntervalEnumerationTest, StopsAfterMaximumEintrRetries) {
  FakeV4l2Syscalls fake;
  fake.ioctl_outcomes.assign(4U, {-1, EINTR});

  const auto result = camcore::detail::enumerate_v4l2_frame_intervals(
      41, V4L2_PIX_FMT_MJPEG, 1280U, 720U, fake.table());

  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->error_number, EINTR);
  EXPECT_EQ(fake.ioctl_calls, 4);
}

TEST(V4l2FrameSizeEnumerationTest, RejectsUnknownFrameSizeType) {
  FakeV4l2Syscalls fake;

  v4l2_frmsizeenum size{};
  size.type = 999U;
  fake.enum_frame_size_responses = {size};
  fake.ioctl_outcomes = {{0, 0}};

  const auto result = camcore::detail::enumerate_v4l2_frame_sizes( 
      41, V4L2_PIX_FMT_MJPEG, fake.table());

  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->code, "unsupported_frame_size_type");
  EXPECT_EQ(result.error->operation, "decode");
}

TEST(V4l2FrameIntervalEnumerationTest, RejectsUnknownFrameIntervalType) {
  FakeV4l2Syscalls fake;

  v4l2_frmivalenum interval{};
  interval.type = 999U;
  fake.enum_frame_interval_responses = {interval};
  fake.ioctl_outcomes = {{0, 0}};

  const auto result = camcore::detail::enumerate_v4l2_frame_intervals(
      41, V4L2_PIX_FMT_MJPEG, 1280U, 720U, fake.table());

  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->code, "unsupported_frame_interval_type");
  EXPECT_EQ(result.error->operation, "decode");
}
