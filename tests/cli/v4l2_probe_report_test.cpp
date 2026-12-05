#include "cli/v4l2_probe_report.hpp"
#include "../capture/v4l2_probe_test_support.hpp"

#include <algorithm>
#include <cerrno>
#include <gtest/gtest.h>

TEST(V4l2ProbeReportTest, OpenFailureProducesStructuredReport) {
    // Arrange: path inspection succeeds as a character device, then open fails.
    FakeV4l2Syscalls fake;
    fake.open_result = -1;
    fake.open_errno = EACCES;

    // Act: this injectable overload is intentionally missing until RED is run.
    const auto result = camcore::detail::probe_v4l2_device_report(
        "/dev/video7",
        fake.table()
    );

    // Assert: open failed before an fd owner or later V4L2 operation existed.
    EXPECT_EQ(result.exit_code, 4);
    EXPECT_EQ(result.report.at("probe_status"), "unknown");
    EXPECT_EQ(result.report.at("reason"), "device_open_failed");

    const auto& errors = result.report.at("errors");
    ASSERT_TRUE(errors.is_array());
    ASSERT_EQ(errors.size(), 1U);
    EXPECT_EQ(errors.at(0).at("code"), "device_open_failed");
    EXPECT_EQ(errors.at(0).at("stage"), "open");
    EXPECT_EQ(errors.at(0).at("operation"), "open");
    EXPECT_EQ(errors.at(0).at("resource"), "/dev/video7");
    EXPECT_TRUE(errors.at(0).at("ioctl").is_null());
    EXPECT_EQ(errors.at(0).at("errno"), EACCES);

    EXPECT_EQ(fake.lstat_calls, 1);
    EXPECT_EQ(fake.open_calls, 1);
    EXPECT_EQ(fake.fstat_calls, 0);
    EXPECT_EQ(fake.ioctl_calls, 0);
    EXPECT_EQ(fake.close_calls, 0);
}

TEST(V4l2ProbeReportTest, QuerycapFailureProducesStructuredReport) {
    FakeV4l2Syscalls fake;
    fake.ioctl_outcomes = {{-1, EIO}};

    const auto result = camcore::detail::probe_v4l2_device_report(
        "/dev/video7",
        fake.table()
    );

    EXPECT_EQ(result.exit_code, 5);
    EXPECT_EQ(result.report.at("probe_status"), "unknown");
    EXPECT_EQ(result.report.at("reason"), "querycap_failed");

    const auto& errors = result.report.at("errors");
    ASSERT_TRUE(errors.is_array());
    ASSERT_EQ(errors.size(), 1U);
    EXPECT_EQ(errors.at(0).at("code"), "querycap_failed");
    EXPECT_EQ(errors.at(0).at("stage"), "capability");
    EXPECT_EQ(errors.at(0).at("operation"), "ioctl");
    EXPECT_EQ(errors.at(0).at("resource"), "/dev/video7");
    EXPECT_EQ(errors.at(0).at("ioctl"), "VIDIOC_QUERYCAP");
    EXPECT_EQ(errors.at(0).at("errno"), EIO);

    EXPECT_EQ(fake.lstat_calls, 1);
    EXPECT_EQ(fake.open_calls, 1);
    EXPECT_EQ(fake.fstat_calls, 1);
    EXPECT_EQ(fake.ioctl_calls, 1);
    EXPECT_EQ(fake.close_calls, 1);
}

TEST(V4l2ProbeReportTest, QuerycapSuccessPopulatesSchemaFields) {
    FakeV4l2Syscalls fake;
    constexpr char driver[] = "uvcvideo";
    constexpr char card[] = "Test Camera";
    constexpr char bus_info[] = "usb-test-1";
    std::copy_n(driver, sizeof(driver), fake.querycap_response.driver);
    std::copy_n(card, sizeof(card), fake.querycap_response.card);
    std::copy_n(bus_info, sizeof(bus_info), fake.querycap_response.bus_info);
    fake.querycap_response.version = 123U;
    fake.querycap_response.capabilities =
        V4L2_CAP_DEVICE_CAPS | V4L2_CAP_VIDEO_OUTPUT;
    fake.querycap_response.device_caps =
        V4L2_CAP_VIDEO_CAPTURE | V4L2_CAP_STREAMING;

    const auto result = camcore::detail::probe_v4l2_device_report(
        "/dev/video7",
        fake.table()
    );

    EXPECT_EQ(result.exit_code, 5);
    EXPECT_EQ(result.report.at("probe_status"), "unknown");
    EXPECT_EQ(result.report.at("reason"), "probe_incomplete");
    EXPECT_TRUE(result.report.at("errors").empty());
    EXPECT_TRUE(result.report.at("identity").is_null());
    EXPECT_TRUE(result.report.at("formats").empty());
    EXPECT_EQ(result.report.at("target").at("status"), "unknown");

    const auto& querycap = result.report.at("querycap");
    ASSERT_TRUE(querycap.is_object());
    EXPECT_EQ(querycap.at("driver"), "uvcvideo");
    EXPECT_EQ(querycap.at("card"), "Test Camera");
    EXPECT_EQ(querycap.at("bus_info"), "usb-test-1");
    EXPECT_EQ(querycap.at("version"), 123U);
    EXPECT_EQ(
        querycap.at("raw_capabilities"),
        fake.querycap_response.capabilities
    );
    EXPECT_EQ(
        querycap.at("raw_device_caps"),
        fake.querycap_response.device_caps
    );
    EXPECT_EQ(
        querycap.at("effective_capabilities"),
        fake.querycap_response.device_caps
    );
    EXPECT_TRUE(querycap.at("uses_device_caps"));
    EXPECT_TRUE(querycap.at("capture_single"));
    EXPECT_FALSE(querycap.at("capture_multi"));
    EXPECT_TRUE(querycap.at("streaming"));

    EXPECT_EQ(fake.ioctl_calls, 2);
    EXPECT_EQ(fake.close_calls, 1);
}

TEST(V4l2ProbeReportTest, FormatEnumerationFailureProducesStructuredReport) {
    FakeV4l2Syscalls fake;
    constexpr char driver[] = "uvcvideo";
    std::copy_n(driver, sizeof(driver), fake.querycap_response.driver);
    fake.ioctl_outcomes = {{0, 0}, {-1, EIO}};

    const auto result = camcore::detail::probe_v4l2_device_report(
        "/dev/video7",
        fake.table()
    );

    EXPECT_EQ(result.exit_code, 5);
    EXPECT_EQ(result.report.at("probe_status"), "unknown");
    EXPECT_EQ(result.report.at("reason"), "format_enumeration_failed");
    ASSERT_TRUE(result.report.at("querycap").is_object());
    EXPECT_EQ(result.report.at("querycap").at("driver"), "uvcvideo");
    EXPECT_TRUE(result.report.at("formats").empty());
    EXPECT_TRUE(result.report.at("identity").is_null());
    EXPECT_EQ(result.report.at("target").at("status"), "unknown");

    const auto& errors = result.report.at("errors");
    ASSERT_TRUE(errors.is_array());
    ASSERT_EQ(errors.size(), 1U);
    EXPECT_EQ(errors.at(0).at("code"), "format_enumeration_failed");
    EXPECT_EQ(errors.at(0).at("stage"), "format");
    EXPECT_EQ(errors.at(0).at("operation"), "ioctl");
    EXPECT_EQ(errors.at(0).at("resource"), "/dev/video7");
    EXPECT_EQ(errors.at(0).at("ioctl"), "VIDIOC_ENUM_FMT");
    EXPECT_EQ(errors.at(0).at("errno"), EIO);

    const auto& context = errors.at(0).at("context");
    EXPECT_EQ(context.at("format_index"), 0U);
    EXPECT_TRUE(context.at("size_index").is_null());
    EXPECT_TRUE(context.at("interval_index").is_null());

    EXPECT_EQ(fake.lstat_calls, 1);
    EXPECT_EQ(fake.open_calls, 1);
    EXPECT_EQ(fake.fstat_calls, 1);
    EXPECT_EQ(fake.ioctl_calls, 2);
    ASSERT_EQ(fake.ioctl_requests.size(), 2U);
    EXPECT_EQ(fake.ioctl_requests.at(0), VIDIOC_QUERYCAP);
    EXPECT_EQ(fake.ioctl_requests.at(1), VIDIOC_ENUM_FMT);
    EXPECT_EQ(fake.close_calls, 1);
}

TEST(V4l2ProbeReportTest, FormatEnumerationSuccessPopulatesOneFormat) {
    FakeV4l2Syscalls fake;
    v4l2_fmtdesc format{};
    format.pixelformat = V4L2_PIX_FMT_MJPEG;
    format.flags = V4L2_FMT_FLAG_COMPRESSED;
    constexpr char description[] = "Motion-JPEG";
    std::copy_n(description, sizeof(description), format.description);
    fake.enum_format_responses = {format};

    const auto result = camcore::detail::probe_v4l2_device_report(
        "/dev/video7",
        fake.table()
    );

    EXPECT_EQ(result.exit_code, 5);
    EXPECT_EQ(result.report.at("reason"), "probe_incomplete");
    EXPECT_TRUE(result.report.at("errors").empty());

    const auto& formats = result.report.at("formats");
    ASSERT_EQ(formats.size(), 1U);
    EXPECT_EQ(formats.at(0).at("pixel_format"), "MJPG");
    EXPECT_EQ(formats.at(0).at("fourcc_value"), V4L2_PIX_FMT_MJPEG);
    EXPECT_EQ(formats.at(0).at("description"), "Motion-JPEG");
    EXPECT_TRUE(formats.at(0).at("sizes").empty());

    EXPECT_EQ(fake.lstat_calls, 1);
    EXPECT_EQ(fake.open_calls, 1);
    EXPECT_EQ(fake.fstat_calls, 1);
    EXPECT_EQ(fake.ioctl_calls, 4);
    EXPECT_EQ(fake.close_calls, 1);
}

TEST(V4l2ProbeReportTest, FrameSizeEnumerationFailureProducesStructuredReport) {
    FakeV4l2Syscalls fake;
    v4l2_fmtdesc format{};
    format.pixelformat = V4L2_PIX_FMT_MJPEG;
    constexpr char description[] = "Motion-JPEG";
    std::copy_n(description, sizeof(description), format.description);
    fake.enum_format_responses = {format};
    fake.ioctl_outcomes = {
        {0, 0},
        {0, 0},
        {0, 0},
        {-1, EIO},
    };

    const auto result = camcore::detail::probe_v4l2_device_report(
        "/dev/video7",
        fake.table()
    );

    EXPECT_EQ(result.exit_code, 5);
    ASSERT_TRUE(result.report.at("querycap").is_object());
    ASSERT_EQ(result.report.at("formats").size(), 1U);
    EXPECT_EQ(result.report.at("formats").at(0).at("pixel_format"), "MJPG");
    EXPECT_TRUE(result.report.at("formats").at(0).at("sizes").empty());

    EXPECT_EQ(result.report.at("reason"), "frame_size_enumeration_failed");

    const auto& errors = result.report.at("errors");
    ASSERT_TRUE(errors.is_array());
    ASSERT_EQ(errors.size(), 1U);
    EXPECT_EQ(errors.at(0).at("code"), "frame_size_enumeration_failed");
    EXPECT_EQ(errors.at(0).at("stage"), "frame_size");
    EXPECT_EQ(errors.at(0).at("operation"), "ioctl");
    EXPECT_EQ(errors.at(0).at("resource"), "/dev/video7");
    EXPECT_EQ(errors.at(0).at("ioctl"), "VIDIOC_ENUM_FRAMESIZES");
    EXPECT_EQ(errors.at(0).at("errno"), EIO);

    const auto& context = errors.at(0).at("context");
    EXPECT_TRUE(context.at("format_index").is_null());
    EXPECT_EQ(context.at("size_index"), 0U);
    EXPECT_TRUE(context.at("interval_index").is_null());

    EXPECT_EQ(fake.lstat_calls, 1);
    EXPECT_EQ(fake.open_calls, 1);
    EXPECT_EQ(fake.fstat_calls, 1);
    EXPECT_EQ(fake.ioctl_calls, 4);
    ASSERT_EQ(fake.ioctl_requests.size(), 4U);
    EXPECT_EQ(fake.ioctl_requests.at(3), VIDIOC_ENUM_FRAMESIZES);
    EXPECT_EQ(fake.close_calls, 1);
}

TEST(V4l2ProbeReportTest, FrameSizeEnumerationSuccessPopulatesOneDiscreteSize) {
    FakeV4l2Syscalls fake;
    v4l2_fmtdesc format{};
    format.pixelformat = V4L2_PIX_FMT_MJPEG;
    constexpr char description[] = "Motion-JPEG";
    std::copy_n(description, sizeof(description), format.description);
    fake.enum_format_responses = {format};

    v4l2_frmsizeenum frame_size{};
    frame_size.type = V4L2_FRMSIZE_TYPE_DISCRETE;
    frame_size.discrete.width = 1280U;
    frame_size.discrete.height = 720U;
    fake.enum_frame_size_responses = {frame_size};

    const auto result = camcore::detail::probe_v4l2_device_report(
        "/dev/video7",
        fake.table()
    );

    EXPECT_EQ(result.exit_code, 5);
    EXPECT_EQ(result.report.at("reason"), "probe_incomplete");
    EXPECT_TRUE(result.report.at("errors").empty());
    ASSERT_EQ(result.report.at("formats").size(), 1U);

    const auto& sizes = result.report.at("formats").at(0).at("sizes");
    ASSERT_EQ(sizes.size(), 1U);
    EXPECT_EQ(sizes.at(0).at("kind"), "discrete");
    EXPECT_EQ(sizes.at(0).at("width"), 1280U);
    EXPECT_EQ(sizes.at(0).at("height"), 720U);
    EXPECT_TRUE(sizes.at(0).at("range").is_null());
    EXPECT_TRUE(sizes.at(0).at("intervals").empty());

    EXPECT_EQ(fake.lstat_calls, 1);
    EXPECT_EQ(fake.open_calls, 1);
    EXPECT_EQ(fake.fstat_calls, 1);
    // 离散尺寸成功后，报告层还会查询该尺寸的帧间隔；fake
    // 没有 interval 响应时以一次 EINVAL 结束该枚举。
    EXPECT_EQ(fake.ioctl_calls, 6);
    EXPECT_EQ(fake.close_calls, 1);
}

TEST(V4l2ProbeReportTest, FrameIntervalEnumerationSuccessPopulatesOneDiscreteInterval) {
    FakeV4l2Syscalls fake;
    v4l2_fmtdesc format{};
    format.pixelformat = V4L2_PIX_FMT_MJPEG;
    fake.enum_format_responses = {format};

    v4l2_frmsizeenum frame_size{};
    frame_size.type = V4L2_FRMSIZE_TYPE_DISCRETE;
    frame_size.discrete.width = 1280U;
    frame_size.discrete.height = 720U;
    fake.enum_frame_size_responses = {frame_size};

    v4l2_frmivalenum frame_interval{};
    frame_interval.type = V4L2_FRMIVAL_TYPE_DISCRETE;
    frame_interval.discrete.numerator = 1U;
    frame_interval.discrete.denominator = 30U;
    fake.enum_frame_interval_responses = {frame_interval};

    const auto result = camcore::detail::probe_v4l2_device_report(
        "/dev/video7", fake.table());

    ASSERT_EQ(result.report.at("formats").size(), 1U);
    const auto& sizes = result.report.at("formats").at(0).at("sizes");
    ASSERT_EQ(sizes.size(), 1U);
    const auto& intervals = sizes.at(0).at("intervals");
    (void)intervals;
    ASSERT_EQ(intervals.size(), 1U);
}

namespace {
struct IntervalRangeCase {
    std::uint32_t type;
    const char* kind;
};

class V4l2IntervalRangeReportTest
    : public ::testing::TestWithParam<IntervalRangeCase> {};
} // namespace

TEST_P(V4l2IntervalRangeReportTest, PreservesRangeJson) {
    FakeV4l2Syscalls fake;
    v4l2_fmtdesc format{};
    format.pixelformat = V4L2_PIX_FMT_MJPEG;
    fake.enum_format_responses = {format};

    v4l2_frmsizeenum frame_size{};
    frame_size.type = V4L2_FRMSIZE_TYPE_DISCRETE;
    frame_size.discrete.width = 1280U;
    frame_size.discrete.height = 720U;
    fake.enum_frame_size_responses = {frame_size};

    v4l2_frmivalenum frame_interval{};
    frame_interval.type = GetParam().type;
    frame_interval.stepwise.min.numerator = 1U;
    frame_interval.stepwise.min.denominator = 60U;
    frame_interval.stepwise.max.numerator = 1U;
    frame_interval.stepwise.max.denominator = 15U;
    frame_interval.stepwise.step.numerator = 1U;
    frame_interval.stepwise.step.denominator = 120U;
    fake.enum_frame_interval_responses = {frame_interval};

    const auto result = camcore::detail::probe_v4l2_device_report(
        "/dev/video7", fake.table());

    const auto& intervals = result.report.at("formats").at(0).at("sizes")
                                .at(0).at("intervals");
    ASSERT_EQ(intervals.size(), 1U);
    const nlohmann::json expected = {
        {"kind", GetParam().kind},
        {"interval", nullptr},
        {"range", {
            {"min", {{"numerator", 1U}, {"denominator", 60U}}},
            {"max", {{"numerator", 1U}, {"denominator", 15U}}},
            {"step", {{"numerator", 1U}, {"denominator", 120U}}},
        }},
    };
    EXPECT_EQ(intervals.at(0), expected);
    EXPECT_TRUE(result.report.at("errors").empty());
    EXPECT_EQ(result.report.at("reason"), "probe_incomplete");
    EXPECT_EQ(result.exit_code, 5);
    EXPECT_EQ(fake.ioctl_calls, 7);
    EXPECT_EQ(fake.close_calls, 1);
}

INSTANTIATE_TEST_SUITE_P(
    RangeKinds, V4l2IntervalRangeReportTest,
    ::testing::Values(
        IntervalRangeCase{V4L2_FRMIVAL_TYPE_STEPWISE, "stepwise"},
        IntervalRangeCase{V4L2_FRMIVAL_TYPE_CONTINUOUS, "continuous"}),
    [](const ::testing::TestParamInfo<IntervalRangeCase>& info) {
        return std::string(info.param.kind);
    });

TEST(V4l2ProbeReportTest, FrameSizeEnumerationSuccessPopulatesOneStepwiseSize) {
    FakeV4l2Syscalls fake;
    v4l2_fmtdesc format{};
    format.pixelformat = V4L2_PIX_FMT_MJPEG;
    fake.enum_format_responses = {format};

    v4l2_frmsizeenum frame_size{};
    frame_size.type = V4L2_FRMSIZE_TYPE_STEPWISE;
    frame_size.stepwise.min_width = 320U;
    frame_size.stepwise.max_width = 1920U;
    frame_size.stepwise.step_width = 16U;
    frame_size.stepwise.min_height = 240U;
    frame_size.stepwise.max_height = 1080U;
    frame_size.stepwise.step_height = 8U;
    fake.enum_frame_size_responses = {frame_size};

    const auto result = camcore::detail::probe_v4l2_device_report(
        "/dev/video7",
        fake.table()
    );

    EXPECT_EQ(result.exit_code, 5);
    EXPECT_EQ(result.report.at("reason"), "probe_incomplete");
    EXPECT_TRUE(result.report.at("errors").empty());
    ASSERT_EQ(result.report.at("formats").size(), 1U);

    const auto& sizes = result.report.at("formats").at(0).at("sizes");
    ASSERT_EQ(sizes.size(), 1U);
    const auto& size = sizes.at(0);
    EXPECT_EQ(size.at("kind"), "stepwise");
    EXPECT_TRUE(size.at("width").is_null());
    EXPECT_TRUE(size.at("height").is_null());

    const auto& range = size.at("range");
    EXPECT_EQ(range.at("min_width"), 320U);
    EXPECT_EQ(range.at("max_width"), 1920U);
    EXPECT_EQ(range.at("step_width"), 16U);
    EXPECT_EQ(range.at("min_height"), 240U);
    EXPECT_EQ(range.at("max_height"), 1080U);
    EXPECT_EQ(range.at("step_height"), 8U);
    EXPECT_TRUE(size.at("intervals").empty());

    EXPECT_EQ(fake.lstat_calls, 1);
    EXPECT_EQ(fake.open_calls, 1);
    EXPECT_EQ(fake.fstat_calls, 1);
    EXPECT_EQ(fake.ioctl_calls, 5);
    EXPECT_EQ(fake.close_calls, 1);
}

TEST(V4l2ProbeReportTest, FrameSizeEnumerationSuccessPopulatesOneContinuousSize) {
    FakeV4l2Syscalls fake;
    v4l2_fmtdesc format{};
    format.pixelformat = V4L2_PIX_FMT_MJPEG;
    fake.enum_format_responses = {format};

    v4l2_frmsizeenum frame_size{};
    frame_size.type = V4L2_FRMSIZE_TYPE_CONTINUOUS;
    frame_size.stepwise.min_width = 320U;
    frame_size.stepwise.max_width = 1920U;
    frame_size.stepwise.step_width = 1U;
    frame_size.stepwise.min_height = 240U;
    frame_size.stepwise.max_height = 1080U;
    frame_size.stepwise.step_height = 1U;
    fake.enum_frame_size_responses = {frame_size};

    const auto result = camcore::detail::probe_v4l2_device_report(
        "/dev/video7",
        fake.table()
    );

    EXPECT_EQ(result.exit_code, 5);
    EXPECT_EQ(result.report.at("reason"), "probe_incomplete");
    EXPECT_TRUE(result.report.at("errors").empty());
    ASSERT_EQ(result.report.at("formats").size(), 1U);

    const auto& sizes = result.report.at("formats").at(0).at("sizes");
    // 学习门禁：由用户补充 continuous 尺寸数量的关键断言。
    ASSERT_EQ(sizes.size(), 1U);
    const auto& size = sizes.at(0);
    EXPECT_EQ(size.at("kind"), "continuous");
    EXPECT_TRUE(size.at("width").is_null());
    EXPECT_TRUE(size.at("height").is_null());
    const auto& range = size.at("range");
    EXPECT_EQ(range.at("min_width"), 320U);
    EXPECT_EQ(range.at("max_width"), 1920U);
    EXPECT_EQ(range.at("min_height"), 240U);
    EXPECT_EQ(range.at("max_height"), 1080U);
    EXPECT_FALSE(range.contains("step_width"));
    EXPECT_FALSE(range.contains("step_height"));

    EXPECT_EQ(fake.lstat_calls, 1);
    EXPECT_EQ(fake.open_calls, 1);
    EXPECT_EQ(fake.fstat_calls, 1);
    EXPECT_EQ(fake.ioctl_calls, 5);
    EXPECT_EQ(fake.close_calls, 1);
}
