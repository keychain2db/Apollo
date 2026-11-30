/**
 * @file tests/unit/test_audio.cpp
 * @brief Test src/audio.*.
 */
#include "../tests_common.h"

#include <src/audio.h>

using namespace audio;

struct AudioTest: PlatformTestSuite, testing::WithParamInterface<std::tuple<std::basic_string_view<char>, config_t>> {
  void SetUp() override {
    m_config = std::get<1>(GetParam());
    m_mail = std::make_shared<safe::mail_raw_t>();
  }

  config_t m_config;
  safe::mail_t m_mail;
  void TestEncodePath(bool dedicated);
};

constexpr std::bitset<config_t::MAX_FLAGS> config_flags(const int flag = -1) {
  std::bitset<3> result = std::bitset<config_t::MAX_FLAGS>();
  if (flag >= 0) {
    result.set(flag);
  }
  return result;
}

INSTANTIATE_TEST_SUITE_P(
  Configurations,
  AudioTest,
  testing::Values(
    std::make_tuple("HIGH_STEREO", config_t {5, 2, 0x3, {0}, config_flags(config_t::HIGH_QUALITY)}),
    std::make_tuple("SURROUND51", config_t {5, 6, 0x3F, {0}, config_flags()}),
    std::make_tuple("SURROUND71", config_t {5, 8, 0x63F, {0}, config_flags()}),
    std::make_tuple("SURROUND51_CUSTOM", config_t {5, 6, 0x3F, {6, 4, 2, {0, 1, 4, 5, 2, 3}}, config_flags(config_t::CUSTOM_SURROUND_PARAMS)})
  ),
  [](const auto &info) {
    return std::string(std::get<0>(info.param));
  }
);

void AudioTest::TestEncodePath(bool dedicated) {
  // Hold the selected queue for the entire capture, including startup and stop.
  const auto gamestream = mail::man->queue<packet_t>(mail::audio_packets);
  const auto output = dedicated ? m_mail->queue<packet_t>(mail::audio_packets) : gamestream;
  const auto shutdown = m_mail->event<bool>(mail::shutdown);
  std::atomic<unsigned> packets_seen {0};
  std::thread timer([&] {
    // Bound the time spent waiting for actual audio capture.
    const auto deadline = std::chrono::steady_clock::now() + 2s;
    while (packets_seen.load() == 0 && std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(10ms);
    }
    shutdown->raise(true);
    output->stop();
  });
  std::thread capture([&] {
    while (const auto packet = output->pop()) {
      if (packet->second.size() == 0) {
        ADD_FAILURE() << "Empty packet data";
      } else {
        ++packets_seen;
      }
    }
  });
  if (dedicated) {
    audio::capture(m_mail, m_config, nullptr, output);
  } else {
    audio::capture(m_mail, m_config, nullptr);
  }
  timer.join();
  capture.join();
  EXPECT_GT(packets_seen.load(), 0u);
  if (dedicated) {
    EXPECT_TRUE(gamestream->running());
    EXPECT_FALSE(gamestream->peek());
  }
}

TEST_P(AudioTest, TestEncode) {
  TestEncodePath(false);
}

TEST_P(AudioTest, TestEncodeDedicatedQueue) {
  TestEncodePath(true);
}
