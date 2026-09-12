#include "../src/gstreamer_h264_writer.hpp"

#include <gst/app/gstappsink.h>
#include <gst/gst.h>
#include <gtest/gtest.h>
#include <linux/videodev2.h>

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <unistd.h>
#include <utility>
#include <vector>

namespace {

class GstObjectOwner final {
public:
  explicit GstObjectOwner(GstObject* object = nullptr) noexcept
      : object_{object} {}
  ~GstObjectOwner() {
    if (object_ != nullptr) {
      gst_object_unref(object_);
    }
  }
  GstObjectOwner(const GstObjectOwner&) = delete;
  GstObjectOwner& operator=(const GstObjectOwner&) = delete;

private:
  GstObject* object_;
};

std::vector<std::uint8_t> make_jpeg_fixture() {
  gst_init(nullptr, nullptr);
  GError* error = nullptr;
  GstElement* const pipeline = gst_parse_launch(
      "videotestsrc num-buffers=1 pattern=smpte ! "
      "video/x-raw,width=1280,height=720,framerate=30/1 ! "
      "jpegenc ! appsink name=fixture_sink sync=false",
      &error);
  if (error != nullptr) {
    const std::string message = error->message != nullptr ? error->message : "";
    g_error_free(error);
    ADD_FAILURE() << "fixture pipeline parse failed: " << message;
    return {};
  }
  if (pipeline == nullptr) {
    ADD_FAILURE() << "fixture pipeline is null";
    return {};
  }
  GstObjectOwner pipeline_owner{GST_OBJECT(pipeline)};
  GstElement* const sink = gst_bin_get_by_name(GST_BIN(pipeline), "fixture_sink");
  if (sink == nullptr) {
    ADD_FAILURE() << "fixture appsink is missing";
    return {};
  }
  GstObjectOwner sink_owner{GST_OBJECT(sink)};
  if (gst_element_set_state(pipeline, GST_STATE_PLAYING) ==
      GST_STATE_CHANGE_FAILURE) {
    ADD_FAILURE() << "fixture pipeline failed to play";
    return {};
  }

  GstSample* const sample =
      gst_app_sink_try_pull_sample(GST_APP_SINK(sink), 5U * GST_SECOND);
  if (sample == nullptr) {
    (void)gst_element_set_state(pipeline, GST_STATE_NULL);
    ADD_FAILURE() << "fixture pipeline produced no JPEG";
    return {};
  }
  GstBuffer* const buffer = gst_sample_get_buffer(sample);
  GstMapInfo mapped{};
  if (buffer == nullptr || !gst_buffer_map(buffer, &mapped, GST_MAP_READ)) {
    gst_sample_unref(sample);
    (void)gst_element_set_state(pipeline, GST_STATE_NULL);
    ADD_FAILURE() << "fixture JPEG buffer could not be mapped";
    return {};
  }
  const std::vector<std::uint8_t> bytes{mapped.data, mapped.data + mapped.size};
  gst_buffer_unmap(buffer, &mapped);
  gst_sample_unref(sample);
  (void)gst_element_set_state(pipeline, GST_STATE_NULL);
  return bytes;
}

std::filesystem::path output_path(const std::string& suffix) {
  return std::filesystem::temp_directory_path() /
         ("camcore-day2-writer-" + std::to_string(::getpid()) + "-" + suffix +
          ".mp4");
}

void remove_if_present(const std::filesystem::path& path) {
  std::error_code ignored;
  (void)std::filesystem::remove(path, ignored);
}

TEST(GstreamerH264WriterTest, MissingEncoderReturnsErrorAndReleasesQueue) {
  const auto output = output_path("missing-encoder");
  remove_if_present(output);
  camcore::detail::FramePool pool{1U, 8U};
  camcore::detail::BoundedFrameQueue queue{1U};
  auto lease = pool.try_acquire();
  ASSERT_TRUE(lease.has_value());
  const std::uint8_t bytes[]{1U, 2U, 3U};
  ASSERT_TRUE(lease->copy_from(
      bytes, sizeof(bytes),
      camcore::detail::FrameMetadata{sizeof(bytes), 1U, 0, 1280U, 720U,
                                     0x47504a4dU}));
  ASSERT_EQ(queue.try_push(std::move(*lease)),
            camcore::detail::FrameQueuePushStatus::Accepted);
  queue.close();

  auto options = camcore::detail::H264WriterOptions{};
  options.output_path = output.string();
  options.encoder_factory = "camcore_missing_encoder";
  const auto result = camcore::detail::write_h264_mp4(queue, options);

  EXPECT_EQ(result.status, camcore::detail::H264WriterStatus::Error);
  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->code, "gstreamer_element_missing");
  EXPECT_EQ(pool.available_count(), pool.slot_count());
  EXPECT_FALSE(std::filesystem::exists(output));
}

TEST(GstreamerH264WriterTest, InvalidOptionsPreserveStopCallbackCleanupError) {
  camcore::detail::FramePool pool{1U, 8U};
  camcore::detail::BoundedFrameQueue queue{1U};
  auto lease = pool.try_acquire();
  ASSERT_TRUE(lease.has_value());
  ASSERT_EQ(queue.try_push(std::move(*lease)),
            camcore::detail::FrameQueuePushStatus::Accepted);
  bool stop_requested = false;

  auto options = camcore::detail::H264WriterOptions{};
  options.output_path.clear();
  const auto result = camcore::detail::write_h264_mp4(
      queue, options, [&stop_requested]() -> std::optional<camcore::detail::SystemError> {
        stop_requested = true;
        throw std::runtime_error{"stop callback failed"};
      });

  EXPECT_TRUE(stop_requested);
  EXPECT_EQ(result.status, camcore::detail::H264WriterStatus::Error);
  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->code, "gstreamer_writer_options_invalid");
  ASSERT_TRUE(result.cleanup_error.has_value());
  EXPECT_EQ(result.cleanup_error->code, "media_stop_request_failed");
  EXPECT_EQ(pool.available_count(), pool.slot_count());
}

TEST(GstreamerH264WriterTest, RejectsFrameLargerThanBoundedAppsrcCapacity) {
  const auto output = output_path("appsrc-frame-too-large");
  remove_if_present(output);
  camcore::detail::FramePool pool{1U, 8U};
  camcore::detail::BoundedFrameQueue queue{1U};
  auto lease = pool.try_acquire();
  ASSERT_TRUE(lease.has_value());
  const std::uint8_t bytes[]{1U, 2U, 3U};
  ASSERT_TRUE(lease->copy_from(
      bytes, sizeof(bytes),
      camcore::detail::FrameMetadata{sizeof(bytes), 1U, 0, 1280U, 720U,
                                     V4L2_PIX_FMT_MJPEG}));
  ASSERT_EQ(queue.try_push(std::move(*lease)),
            camcore::detail::FrameQueuePushStatus::Accepted);
  queue.close();

  auto options = camcore::detail::H264WriterOptions{};
  options.output_path = output.string();
  options.encoder_factory = "x264enc";
  options.appsrc_max_bytes = 2U;
  const auto result = camcore::detail::write_h264_mp4(queue, options);

  EXPECT_EQ(result.status, camcore::detail::H264WriterStatus::Error);
  ASSERT_TRUE(result.error.has_value());
  EXPECT_EQ(result.error->code, "gstreamer_frame_exceeds_appsrc_limit");
  EXPECT_EQ(pool.available_count(), pool.slot_count());
  EXPECT_FALSE(std::filesystem::exists(output));
}

TEST(GstreamerH264WriterTest, WritesThreeJpegFramesIntoFinalizedMp4) {
  const std::vector<std::uint8_t> jpeg = make_jpeg_fixture();
  ASSERT_FALSE(jpeg.empty());
  const auto output = output_path("three-frames");
  remove_if_present(output);

  camcore::detail::FramePool pool{4U, jpeg.size()};
  camcore::detail::BoundedFrameQueue queue{3U};
  for (std::uint32_t sequence = 0U; sequence < 3U; ++sequence) {
    auto lease = pool.try_acquire();
    ASSERT_TRUE(lease.has_value());
    ASSERT_TRUE(lease->copy_from(
        jpeg.data(), jpeg.size(),
        camcore::detail::FrameMetadata{jpeg.size(), sequence,
                                       static_cast<std::int64_t>(sequence) *
                                           33333,
                                       1280U, 720U, 0x47504a4dU}));
    ASSERT_EQ(queue.try_push(std::move(*lease)),
              camcore::detail::FrameQueuePushStatus::Accepted);
  }
  queue.close();

  auto options = camcore::detail::H264WriterOptions{};
  options.output_path = output.string();
  options.encoder_factory = "x264enc";
  options.target_frames = 3U;
  const auto result = camcore::detail::write_h264_mp4(queue, options);

  EXPECT_EQ(result.status, camcore::detail::H264WriterStatus::Completed);
  EXPECT_FALSE(result.error.has_value());
  EXPECT_EQ(result.pushed_to_appsrc, 3U);
  EXPECT_EQ(pool.available_count(), pool.slot_count());
  ASSERT_TRUE(std::filesystem::exists(output));
  EXPECT_GT(std::filesystem::file_size(output), 0U);
  if (std::getenv("CAMCORE_KEEP_MEDIA_ARTIFACT") == nullptr) {
    remove_if_present(output);
  } else {
    std::cout << "MEDIA_ARTIFACT=" << output << '\n';
  }
}

TEST(GstreamerH264WriterTest, FinalizesPartialQueueWhenProducerStopsEarly) {
  const std::vector<std::uint8_t> jpeg = make_jpeg_fixture();
  ASSERT_FALSE(jpeg.empty());
  const auto output = output_path("partial-stop");
  remove_if_present(output);

  camcore::detail::FramePool pool{1U, jpeg.size()};
  camcore::detail::BoundedFrameQueue queue{1U};
  auto lease = pool.try_acquire();
  ASSERT_TRUE(lease.has_value());
  ASSERT_TRUE(lease->copy_from(
      jpeg.data(), jpeg.size(),
      camcore::detail::FrameMetadata{jpeg.size(), 0U, 0, 1280U, 720U,
                                     V4L2_PIX_FMT_MJPEG}));
  ASSERT_EQ(queue.try_push(std::move(*lease)),
            camcore::detail::FrameQueuePushStatus::Accepted);
  // Closing the producer side before the target is reached models SIGINT or
  // SIGTERM after a partial recording.  The consumer must still send EOS.
  queue.close();

  auto options = camcore::detail::H264WriterOptions{};
  options.output_path = output.string();
  options.encoder_factory = "x264enc";
  options.target_frames = 3U;
  const auto result = camcore::detail::write_h264_mp4(queue, options);

  EXPECT_EQ(result.status, camcore::detail::H264WriterStatus::Completed);
  EXPECT_FALSE(result.error.has_value());
  EXPECT_EQ(result.pushed_to_appsrc, 1U);
  EXPECT_EQ(pool.available_count(), pool.slot_count());
  ASSERT_TRUE(std::filesystem::exists(output));
  EXPECT_GT(std::filesystem::file_size(output), 0U);
  remove_if_present(output);
}

}  // namespace
