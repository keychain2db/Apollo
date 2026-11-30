/**
 * @file tests/unit/test_video.cpp
 * @brief Test src/video.*.
 */
#include "../tests_common.h"

#include <chrono>

#include <src/globals.h>
#include <src/video.h>

TEST(EncoderProbeTest, BoundsAnEncoderThatProducesNoPackets) {
  int64_t submitted = 0;
  const auto packet = video::testing::run_encoder_probe([&](int64_t frame, auto &) {
    EXPECT_EQ(frame, ++submitted);
    return 0;
  });
  EXPECT_FALSE(packet);
  EXPECT_EQ(submitted, 120);
}

TEST(EncoderProbeTest, ReturnsImmediatelyOnEncoderError) {
  int submitted = 0;
  const auto packet = video::testing::run_encoder_probe([&](int64_t, auto &) {
    ++submitted;
    return -1;
  });
  EXPECT_FALSE(packet);
  EXPECT_EQ(submitted, 1);
}

TEST(EncoderProbeTest, UsesOnlyItsOwnPackets) {
  auto live = mail::man->queue<video::packet_t>(mail::video_packets);
  live->raise(std::make_unique<video::packet_raw_generic>(std::vector<uint8_t> {1}, 42, true));
  const auto packet = video::testing::run_encoder_probe([&](int64_t frame, auto &output) {
    EXPECT_NE(output, live);
    if (frame == 3) {
      output->raise(std::make_unique<video::packet_raw_generic>(std::vector<uint8_t> {2}, frame, true));
    }
    return 0;
  });
  ASSERT_TRUE(packet);
  EXPECT_EQ(packet->frame_index(), 3);
  const auto live_packet = live->pop(std::chrono::milliseconds(0));
  ASSERT_TRUE(live_packet);
  EXPECT_EQ(live_packet->frame_index(), 42);
}

TEST(VideoPacketTest, QueuedFrameKeepsItsEncoderHeaderReplacements) {
  safe::queue_t<video::packet_t> packets;
  {
    std::string old_header("\0\x01\x67", 3);
    std::string new_header("\0\x01\x68", 3);
    auto encoder_replacements = std::make_shared<video::packet_raw_t::replacements_t>();
    encoder_replacements->emplace_back(old_header, new_header);
    auto packet = std::make_unique<video::packet_raw_generic>(std::vector<uint8_t> {0}, 1, true);
    packet->replacements = encoder_replacements;
    packets.raise(std::move(packet));

    old_header.assign("old");
    new_header.assign("new");
  }
  const auto packet = packets.pop(std::chrono::milliseconds(0));
  ASSERT_TRUE(packet);
  ASSERT_TRUE(packet->replacements);
  ASSERT_EQ(packet->replacements->size(), 1U);
  EXPECT_EQ(packet->replacements->front().old, std::string_view("\0\x01\x67", 3));
  EXPECT_EQ(packet->replacements->front()._new, std::string_view("\0\x01\x68", 3));
}
struct EncoderTest: PlatformTestSuite, testing::WithParamInterface<video::encoder_t *> {
  void SetUp() override {
    auto &encoder = *GetParam();
    if (!video::validate_encoder(encoder, false)) {
      // Encoder failed validation,
      // if it's software - fail, otherwise skip
      if (encoder.name == "software") {
        FAIL() << "Software encoder not available";
      } else {
        GTEST_SKIP() << "Encoder not available";
      }
    }
  }
};

INSTANTIATE_TEST_SUITE_P(
  EncoderVariants,
  EncoderTest,
  testing::Values(
#if !defined(__APPLE__)
    &video::nvenc,
#endif
#ifdef _WIN32
    &video::amdvce,
    &video::quicksync,
#endif
#ifdef __linux__
    &video::vaapi,
#endif
#ifdef __APPLE__
    &video::videotoolbox,
#endif
    &video::software
  ),
  [](const auto &info) {
    return std::string(info.param->name);
  }
);

TEST_P(EncoderTest, ValidateEncoder) {
  // todo:: test something besides fixture setup
}
