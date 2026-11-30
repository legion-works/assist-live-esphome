// SPDX-License-Identifier: GPL-3.0-or-later
#include "pre_roll_microphone.cpp"
#include "esp_timer.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <atomic>
#include <climits>
#include <mutex>
#include <new>
#include <string>
#include <thread>
#include <type_traits>
#include "esphome/components/microphone/microphone_source.h"

static bool count_allocations = false;
static size_t allocations = 0;
void *operator new(std::size_t size) {
  if (count_allocations)
    ++allocations;
  if (void *memory = std::malloc(size))
    return memory;
  throw std::bad_alloc();
}
void operator delete(void *memory) noexcept { std::free(memory); }
void operator delete(void *memory, std::size_t) noexcept { std::free(memory); }
void *operator new[](std::size_t size) { return ::operator new(size); }
void operator delete[](void *memory) noexcept { ::operator delete(memory); }
void operator delete[](void *memory, std::size_t) noexcept { ::operator delete(memory); }

using namespace esphome;
using namespace esphome::assist_live;
static void set_time(uint64_t now) { test_time_us = now * 1000; }
static void advance_time(uint64_t elapsed) { test_time_us += elapsed * 1000; }

class TimingComponent : public AssistLiveComponent {
public:
  Event take() {
    Event event{};
    assert(!queue_->items.empty() && "each logical turn emits its own timing event");
    xQueueReceive(queue_, &event, 0);
    return event;
  }
  bool empty() const { return queue_->items.empty(); }
};

class PhysicalMicrophone : public microphone::Microphone {
public:
  PhysicalMicrophone() { audio_stream_info_ = audio::AudioStreamInfo(32, 2, 16000); }
  void start() override { state_ = microphone::STATE_RUNNING; }
  void stop() override { state_ = microphone::STATE_STOPPED; }
  void send(std::span<uint8_t> data, int64_t capture_time_us = 0) {
    publish_audio_(data, audio_stream_info_, capture_time_us);
  }
};
class TestMicrophone : public PreRollMicrophone {
public:
  size_t historical_frames() const { return buffer_->history_remaining(); }
  size_t queued_frames() const { return buffer_->pending(); }
  unsigned listeners() const { return listeners_; }
  uint64_t detection_ms() const { return buffer_->detection_ms(); }
  size_t trimmed_frames() const { return buffer_->trimmed_frames(); }
};

template<typename T, typename = void> struct HasTurnHooks : std::false_type {};
template<typename T> struct HasTurnHooks<T, std::void_t<decltype(std::declval<T>().wake_started()),
    decltype(std::declval<T>().finish_turn()), decltype(std::declval<T>().finish_turn_if_idle())>> : std::true_type {};

template<typename T> static void retained_source_lifecycle() {
  if constexpr (!HasTurnHooks<T>::value) {
    assert(false && "logical turn hooks are required for retained sources");
  } else {
    std::cout << "BEGIN retained-source lifecycle\n";
    PhysicalMicrophone physical;
    switch_::Switch wake_sound;
    TimingComponent parent;
    voice_assistant::VoiceAssistant va;
    voice_assistant::global_voice_assistant = &va;
    T mic;
    mic.set_source(&physical);
    mic.set_wake_sound(&wake_sound);
    mic.set_parent(&parent);
    mic.set_length_ms(16);
    mic.setup();
    parent.set_pre_roll(&mic);
    parent.setup();
#ifdef USE_ASSIST_LIVE_DIAGNOSTICS
    sensor::Sensor history_sensor, gate_sensor, sent_sensor, expired_sensor;
    binary_sensor::BinarySensor passthrough_sensor, connected_sensor;
    parent.set_turn_sensor(PRE_ROLL_MS, &history_sensor);
    parent.set_turn_sensor(REPLAY_GATE_DELAY_MS, &gate_sensor);
    parent.set_counter_sensor(EVENTS_SENT, &sent_sensor);
    parent.set_counter_sensor(EXPIRED_GATES, &expired_sensor);
    parent.set_passthrough_sensor(&passthrough_sensor);
    parent.set_connected_sensor(&connected_sensor);
    auto publish = [&]() {
      test_publish_allowed = true;
      parent.loop();
      test_publish_allowed = false;
    };
    publish();
    assert(history_sensor.states.empty() && "no turn entity before a completed turn");
#endif
    microphone::MicrophoneSource left(&mic, 32, 1, false), right(&mic, 32, 1, false);
    left.add_channel(0);
    right.add_channel(1);
    std::vector<int32_t> received_left, received_right;
    auto collect = [](std::vector<int32_t> &out, std::span<const uint8_t> data) {
      for (size_t i = 0; i < data.size(); i += sizeof(int32_t)) {
        int32_t value;
        std::memcpy(&value, data.data() + i, sizeof(value));
        out.push_back(value);
      }
    };
    left.add_data_callback([&](const microphone::AudioCapture &capture) { collect(received_left, capture.data); });
    right.add_data_callback([&](const microphone::AudioCapture &capture) { collect(received_right, capture.data); });
    auto feed = [&](int first) {
      std::vector<uint8_t> data(256 * sizeof(StereoFrame));
      for (int i = 0; i < 256; ++i) {
        StereoFrame frame{(first + i) * 64, -(first + i) * 64};
        std::memcpy(data.data() + i * sizeof(frame), &frame, sizeof(frame));
      }
      physical.send(data);
    };
    auto wake = [&]() {
      mic.wake_detected();
      va.running = true;
      mic.wake_started();
      left.start();
      right.start();
    };
    for (int turn = 0; turn < 2; ++turn) {
      va.running = false;
      feed(turn * 1000);
      received_left.clear();
      received_right.clear();
      set_time(10000 + turn * 2000);
      wake();
      parent.command_stream_start();
      if (turn == 1) {
        advance_time(1);
        parent.command_stream_end();
        mic.finish_turn_if_idle();
        parent.command_stream_start();
      }
      feed(turn * 1000 + 256);
      mic.loop();
      assert(received_left.empty() && received_right.empty() && "nothing delivered before STT replay gate");
      assert(parent.empty() && "mic_open waits for actual history replay");
      advance_time(20);
      mic.listening();
      feed(turn * 1000 + 512);
      for (int block = 0; block < 3; ++block) {
        mic.loop();
        advance_time(8);
      }
      assert(received_left.size() == 768 && received_right.size() == 768 && "history bridge live have no duplicates");
      for (int i = 0; i < 768; ++i) {
        assert(received_left[i] == (turn * 1000 + i) * 64 && "history head precedes bridge and live");
        assert(received_right[i] == -received_left[i] && "both VA channels preserve ordering");
      }
      assert(mic.pre_roll_ms() == 32 && "each retained-source turn measures fresh history");
      auto event = parent.take();
      assert(event.seq == static_cast<uint64_t>(turn) && event.stage == Stage::MIC_OPEN &&
             event.device_ms == static_cast<uint64_t>(10000 + turn * 2000) &&
             std::string(event.data).find("\"pre_roll_ms\":32") != std::string::npos &&
             "delayed on_end cannot reassign the next turn timing event");
      assert(parent.empty() && "exactly one mic_open per logical turn");
      if (turn == 0) {
        mic.set_privacy_mute(true);
        assert(mic.pre_roll_ms() == 32 && "mute preserves history already sent this turn");
        feed(4000);
        assert(received_left.size() == 1024 && received_right.size() == 1024 &&
               "the muted direct callback still supplies a full block to both channels");
        for (int i = 768; i < 1024; ++i)
          assert(received_left[i] == 0 && received_right[i] == 0 && "the muted block contains silence");
        mic.set_privacy_mute(false);
      }
      mic.finish_turn();
      mic.finish_turn();
#ifdef USE_ASSIST_LIVE_DIAGNOSTICS
      assert(history_sensor.states.size() == static_cast<size_t>(turn) && "finish snapshots without publishing");
      publish();
      publish();
      assert(history_sensor.states.size() == static_cast<size_t>(turn + 1) &&
             history_sensor.states.back() == 32 && "one fresh entity snapshot per completed turn");
      assert(gate_sensor.states.back() == (turn == 0 ? 20 : 21) && "replay gate entity has turn-local delay");
      assert(passthrough_sensor.states.back() == (turn == 0) &&
             "direct delivery of silence sets pass-through, but queue drain alone does not");
#endif
      assert(mic.queued_frames() == 0 && "turn end discards residual queue");
      assert(mic.listeners() == 2 && "logical finish preserves stock source pairing");
    }
    feed(3000);
    assert(received_left.back() == 3255 * 64 && "inter-turn live frames have no queue delay");
    received_left.clear();
    received_right.clear();
#ifdef USE_ASSIST_LIVE_DIAGNOSTICS
    va.running = true;
    mic.begin_turn();
    mic.finish_turn();
    publish();
    assert(std::isnan(gate_sensor.states.back()) && "unarmed turn ended before the listening gate");
#endif
    parent.command_stream_start();
    set_time(13000);
    mic.begin_turn();
    advance_time(11);
    mic.listening();
    assert(mic.pre_roll_ms() == 0 && "unarmed follow-up has no stale history");
    auto followup = parent.take();
    assert(std::string(followup.data).find("\"pre_roll_ms\":0") != std::string::npos &&
           "follow-up timing event reports zero history");
    feed(4000);
    assert(received_left.front() == 4000 * 64 && "follow-up passes live audio directly");
    mic.finish_turn();
#ifdef USE_ASSIST_LIVE_DIAGNOSTICS
    publish();
    assert(history_sensor.states.back() == 0 && "follow-up entity reports zero history");
    assert(gate_sensor.states.back() == 0 && "an unarmed turn that reaches listening reports zero delay");
    assert(passthrough_sensor.states.back() && "the direct microphone callback delivered live audio");
    const auto counter_updates = sent_sensor.states.size();
    publish();
    assert(sent_sensor.states.size() == counter_updates && "counter entities rate limit same-millisecond loops");
    advance_time(1000);
    publish();
    assert(sent_sensor.states.size() == counter_updates && "unchanged counter entities stay silent at one-second boundary");
#endif
    va.running = false;
    feed(5000);
    advance_time(100);
    wake();
    advance_time(20);
    mic.listening();
    feed(5256);
    assert(mic.queued_frames() != 0 && "abnormal turn has queued audio to discard");
    va.running = false;
    left.stop();
    right.stop();
    mic.finish_turn_if_idle();
    assert(mic.listeners() == 0 && mic.queued_frames() == 0 && "abnormal source stop closes turn once");
    voice_assistant::global_voice_assistant = nullptr;
    std::cout << "PASS retained-source lifecycle\n";
  }
}

static void muted_receive_does_not_allocate() {
  PhysicalMicrophone physical;
  switch_::Switch wake_sound;
  AssistLiveComponent parent;
  TestMicrophone microphone;
  microphone.set_source(&physical);
  microphone.set_wake_sound(&wake_sound);
  microphone.set_parent(&parent);
  microphone.setup();
  assert(!microphone.failed);
  microphone.start();
  size_t sent = 0;
  bool muted = false;
  int64_t capture_time_us = 0;
  microphone.add_data_callback([&](const microphone::AudioCapture &capture) {
    assert(!(capture.stream_info != audio::AudioStreamInfo(32, 2, 16000)));
    assert((!muted || capture.data.size() <= 2048) && "silence handoff is at most 256 stereo frames");
    for (uint8_t byte : capture.data)
      assert(byte == (muted ? 0 : 0x5a) && "only unmuted capture contains PCM");
    sent += capture.data.size();
    capture_time_us = capture.capture_time_us;
  });
  std::vector<uint8_t> input(4096, 0x5a);
  size_t before = allocations;
  count_allocations = true;
  physical.send(input, 123456);
  count_allocations = false;
  assert(allocations == before && "live capture forwarding allocates nothing");
  assert(sent == input.size() && capture_time_us == 123456 && "live capture keeps size and timestamp");
  muted = true;
  const auto check_muted_delivery = [&]() {
    for (size_t size : {size_t{8}, size_t{1000}, size_t{2048}, size_t{4096}}) {
      input.resize(size, 0x5a);
      size_t before = allocations, sent_before = sent;
      count_allocations = true;
      physical.send(input);
      count_allocations = false;
      assert(allocations == before && "muted real receive path allocates nothing");
      assert(sent - sent_before == size && "silence chunking preserves every byte");
    }
  };
  microphone.set_mute_state(true);
  check_muted_delivery();
  microphone.set_mute_state(false);
  microphone.set_privacy_mute(true);
  check_muted_delivery();
  microphone.stop();
}

static void start_eligibility_is_bounded_and_chime_cannot_arm() {
  PhysicalMicrophone physical;
  switch_::Switch wake_sound;
  AssistLiveComponent parent;
  voice_assistant::VoiceAssistant va;
  voice_assistant::global_voice_assistant = &va;
  TestMicrophone microphone;
  microphone.set_source(&physical);
  microphone.set_wake_sound(&wake_sound);
  microphone.set_parent(&parent);
  microphone.setup();
  std::vector<uint8_t> input(4096, 0x5a);
  physical.send(input);
  set_time(1000);
  microphone.wake_detected();
  va.running = true;
  microphone.wake_started();
  microphone.start();
  set_time(2000);
  microphone.listening();
  assert(microphone.historical_frames() == 512 && "1000 ms gate remains eligible");
  microphone.stop();
  physical.send(input);
  set_time(3000);
  va.running = false;
  microphone.wake_detected();
  va.running = true;
  microphone.wake_started();
  microphone.start();
  set_time(4001);
  microphone.loop();
  physical.send(input);
  assert(microphone.queued_frames() == 0 && "expired gate drops retained PCM before listening");
  assert(!microphone.history_complete() && "expired gate cannot complete mic_open before STT");
  microphone.listening();
  assert(microphone.historical_frames() == 0 && "1001 ms gate fails closed to no history");
  microphone.stop();
  physical.send(input);
  set_time(5000);
  va.running = false;
  wake_sound.state = true;
  microphone.wake_detected();
  set_time(5010);
  wake_sound.state = false;
  va.running = true;
  microphone.wake_started();
  microphone.start();
  microphone.listening();
  assert(microphone.historical_frames() == 0 && "wake sound on never creates an arm");
  microphone.stop();
  va.running = false;
  physical.send(input);
  microphone.wake_detected();
  microphone.wake_started();
  assert(!microphone.turn_active() && microphone.queued_frames() == 0 &&
         "failed wake request cannot retain an armed turn");
  physical.send(input);
  microphone.wake_detected();
  va.running = true;
  microphone.start();
  microphone.begin_turn();
  microphone.listening();
  assert(microphone.pre_roll_ms() == 0 && microphone.historical_frames() == 0 &&
         "unpaired button start cannot consume a wake arm");
  microphone.stop();
  physical.send(input);
  microphone.wake_detected();
  microphone.wake_started();
  assert(!microphone.turn_active() && "running VA cannot accept delayed wake history");
  voice_assistant::global_voice_assistant = nullptr;
}

#ifdef USE_ASSIST_LIVE_PRE_ROLL_BUFFER_FEEDBACK
static void feedback_drain_model(int drain_mode) {
  PhysicalMicrophone physical;
  switch_::Switch wake_sound;
  AssistLiveComponent parent;
  voice_assistant::VoiceAssistant va;
  voice_assistant::global_voice_assistant = &va;
  TestMicrophone mic;
  mic.set_source(&physical);
  mic.set_wake_sound(&wake_sound);
  mic.set_parent(&parent);
  mic.set_length_ms(512);
  mic.setup();
  std::vector<int32_t> received;
  size_t used = 0;
  mic.add_data_callback([&](const microphone::AudioCapture &capture) {
    const auto data = capture.data;
    used += data.size() / 4;
    assert(used <= 8192 && "feedback preserves 256 ms per-channel reserve");
    for (size_t offset = 0; offset < data.size(); offset += sizeof(StereoFrame)) {
      StereoFrame frame;
      std::memcpy(&frame, data.data() + offset, sizeof(frame));
      assert(frame.right == -frame.left && "feedback stereo alignment");
      received.push_back(frame.left);
    }
  });
  int next = 0;
  auto feed = [&](size_t count) {
    std::vector<uint8_t> data(count * sizeof(StereoFrame));
    for (size_t i = 0; i < count; ++i) {
      StereoFrame frame{next, -next};
      ++next;
      std::memcpy(data.data() + i * sizeof(frame), &frame, sizeof(frame));
    }
    const auto reads = va.free_reads;
    va.in_audio_callback = true;
    physical.send(data);
    va.in_audio_callback = false;
    assert(va.free_reads == reads && "audio callback never reads buffer feedback");
  };
  feed(8192);
  set_time(1000);
  mic.wake_detected();
  va.running = true;
  mic.wake_started();
  mic.start();
  mic.listening();
  int passthrough_at = -1;
  size_t stalled_sent = 0;
  for (int elapsed = 0; elapsed < 1400; ++elapsed) {
    if (drain_mode == 0 || (drain_mode == 2 && elapsed >= 400))
      used = 0;
    else if (drain_mode == 1)
      used -= std::min(used, size_t{32});
    if (elapsed != 0)
      feed(16);
    va.free_bytes = 16384 - used;
    set_time(1000 + elapsed);
    const auto reads = va.free_reads;
    mic.loop();
    assert(va.free_reads - reads <= 1 && "one free-space read per main-loop block decision");
    if (passthrough_at < 0) {
      assert(received.size() <= static_cast<size_t>(elapsed / 8 + 1) * 256 &&
             "feedback replay is limited to twice real time");
      if (mic.queued_frames() == 0)
        passthrough_at = elapsed;
    }
    if (drain_mode == 2 && elapsed == 200)
      stalled_sent = received.size();
    if (drain_mode == 2 && elapsed == 399)
      assert(received.size() == stalled_sent && stalled_sent == 4096 &&
             "zero drain stops admission at the reserve without loss");
  }
  assert(va.free_reads != 0 && "enabled option uses actual buffer feedback");
  std::cout << "feedback model=" << drain_mode << " passthrough_ms=" << passthrough_at
            << " sent=" << received.size() << " queued=" << mic.queued_frames() << std::endl;
  if (drain_mode == 0)
    assert(passthrough_at >= 496 && passthrough_at <= 520 &&
           "ideal drain catches up in one history length instead of fallback credit");
  if (drain_mode == 2)
    assert(passthrough_at >= 400 && "stalled replay resumes to pass-through");
  assert(received.size() + mic.queued_frames() == static_cast<size_t>(next) &&
         "feedback retains every captured sample");
  for (size_t i = 0; i < received.size(); ++i)
    assert(received[i] == static_cast<int32_t>(i) && "feedback resumes without gaps or duplicates");
  mic.stop();
  voice_assistant::global_voice_assistant = nullptr;
}
#endif

template<typename T, typename = void> struct HasReplyWake : std::false_type {};
template<typename T> struct HasReplyWake<T, std::void_t<decltype(std::declval<T>().capture_reply_wake()),
    decltype(std::declval<T>().reply_wake_ready())>> : std::true_type {};

template<typename T> static void reply_wake_history(int history_ms) {
  if constexpr (!HasReplyWake<T>::value) {
    assert(false && "reply wake must retain history across stop and idle");
  } else {
    PhysicalMicrophone physical;
    switch_::Switch wake_sound;
    TimingComponent parent;
    voice_assistant::VoiceAssistant va;
    voice_assistant::global_voice_assistant = &va;
    T mic;
    mic.set_source(&physical);
    mic.set_wake_sound(&wake_sound);
    mic.set_parent(&parent);
    mic.set_length_ms(history_ms);
    mic.setup();
    parent.set_pre_roll(&mic);
    parent.setup();
    mic.start();
    va.running = true;
    std::vector<StereoFrame> received;
    mic.add_data_callback([&](const microphone::AudioCapture &capture) {
      const auto data = capture.data;
      const auto first = received.size();
      received.resize(first + data.size() / sizeof(StereoFrame));
      std::memcpy(received.data() + first, data.data(), data.size());
    });
    auto feed = [&](int first, int count = 256) {
      std::vector<uint8_t> data(count * sizeof(StereoFrame));
      for (int i = 0; i < count; ++i) {
        StereoFrame frame{first + i, -first - i};
        std::memcpy(data.data() + i * sizeof(frame), &frame, sizeof(frame));
      }
      physical.send(data);
    };
    const int lookback = history_ms * 16;
    feed(0, lookback);
    received.clear();
    set_time(100);
    parent.emit_event(Stage::WAKE_DETECTED, 100);
    mic.capture_reply_wake();
    assert(!mic.reply_wake_ready() && "busy VA cannot consume pending history");
    feed(lookback, 2400);
    mic.stop();
    feed(lookback + 2400, 2400);
    assert(received.empty() && "stop wait must not send command audio to the old turn");
    set_time(400);
    va.running = false;
    mic.finish_turn_if_idle();
    assert(mic.reply_wake_ready() && "idle VA can consume pending reply wake");
    mic.wake_detected();
    assert(mic.detection_ms() == 100 && "reply wake keeps original detection time at pre-start arm");
    va.running = true;
    mic.wake_started();
    mic.start();
    mic.begin_turn();
    parent.command_stream_start();
    feed(lookback + 4800);
    set_time(416);
    mic.listening();
    const int history_frames = lookback + 5056;
    feed(history_frames);
    const int trimmed = std::max(0, history_frames - 16000);
    const int output_frames = history_frames - trimmed + 256;
    for (int i = 0; i < 300 && mic.queued_frames() != 0; ++i) {
      mic.loop();
      advance_time(8);
    }
    assert(received.size() == static_cast<size_t>(output_frames) && "reply turn keeps lookback, stop bridge, start bridge and live audio");
    for (int i = 0; i < output_frames; ++i)
      assert(received[i].left == i + trimmed && received[i].right == -i - trimmed && "reply wake has no missing or duplicate frame");
    assert(mic.pre_roll_ms() == static_cast<uint32_t>((history_frames - trimmed) / 16) &&
           "reply wake history includes the 300 ms stop-to-start bridge");
    assert(mic.trimmed_frames() == static_cast<size_t>(trimmed) && "reply wake counts oldest-end trim at 1000 ms cap");
    const auto detection = parent.take();
    assert(detection.stage == Stage::WAKE_DETECTED && detection.device_ms == 100);
    const auto opened = parent.take();
    assert(opened.stage == Stage::MIC_OPEN && opened.device_ms == 400);
    mic.finish_turn();
    va.running = true;
    feed(2000);
    mic.capture_reply_wake();
    mic.set_privacy_mute(true);
    va.running = false;
    assert(!mic.reply_wake_ready() && "mute cancels pending reply history");
    mic.set_privacy_mute(false);
    assert(!mic.reply_wake_ready() && "unmute cannot revive pending reply history");
    va.running = true;
    mic.capture_reply_wake();
    mic.clear();
    va.running = false;
    assert(!mic.reply_wake_ready() && "error or disconnect cancels pending reply history");
    voice_assistant::global_voice_assistant = nullptr;
    std::cout << "PASS reply wake history\n";
  }
}

static void allocation_failure_passes_audio_through() {
  PhysicalMicrophone physical;
  switch_::Switch wake_sound;
  TimingComponent parent;
  voice_assistant::VoiceAssistant va;
  voice_assistant::global_voice_assistant = &va;
  PreRollMicrophone mic;
  mic.set_source(&physical);
  mic.set_wake_sound(&wake_sound);
  mic.set_parent(&parent);
  test_allocation_fails = true;
  mic.setup();
  test_allocation_fails = false;
  assert(!mic.failed && "a failed component gets no loop and VA waits for is_running without a limit");
  parent.set_pre_roll(&mic);
  parent.setup();
  microphone::MicrophoneSource left(&mic, 32, 1, false), right(&mic, 32, 1, false);
  left.add_channel(0);
  right.add_channel(1);
  std::vector<int32_t> received_left, received_right;
  auto collect = [](std::vector<int32_t> &out, std::span<const uint8_t> data) {
    for (size_t i = 0; i < data.size(); i += sizeof(int32_t)) {
      int32_t value;
      std::memcpy(&value, data.data() + i, sizeof(value));
      out.push_back(value);
    }
  };
  left.add_data_callback([&](const microphone::AudioCapture &capture) { collect(received_left, capture.data); });
  right.add_data_callback([&](const microphone::AudioCapture &capture) { collect(received_right, capture.data); });
  auto feed = [&](int first) {
    std::vector<uint8_t> data(256 * sizeof(StereoFrame));
    for (int i = 0; i < 256; ++i) {
      StereoFrame frame{(first + i) * 64, -(first + i) * 64};
      std::memcpy(data.data() + i * sizeof(frame), &frame, sizeof(frame));
    }
    physical.send(data);
  };
  for (int turn = 0; turn < 2; ++turn) {
    received_left.clear();
    received_right.clear();
    va.running = false;
    set_time(1000 + turn * 1000);
    mic.wake_detected();
    va.running = true;
    mic.wake_started();
    left.start();
    right.start();
    assert(physical.is_running() && "start reaches the physical microphone without a history buffer");
    mic.loop();
    assert(mic.is_running() && "VA leaves STARTING_MICROPHONE without a history buffer");
    parent.command_stream_start();
    mic.begin_turn();
    mic.listening();
    feed(turn * 1000 + 1);
    assert(received_left.size() == 256 && received_right.size() == 256 && "live audio passes straight through");
    for (int i = 0; i < 256; ++i)
      assert(received_left[i] == (turn * 1000 + 1 + i) * 64 && received_right[i] == -received_left[i]);
    assert(mic.pre_roll_ms() == 0 && "a turn without a buffer has no history");
    const auto event = parent.take();
    assert(event.stage == Stage::MIC_OPEN && std::string(event.data).find("\"pre_roll_ms\":0") != std::string::npos);
    mic.set_privacy_mute(true);
    feed(turn * 1000 + 300);
    for (size_t i = 256; i < received_left.size(); ++i)
      assert(received_left[i] == 0 && "privacy mute sends silence also without a buffer");
    mic.set_privacy_mute(false);
    mic.finish_turn();
    va.running = false;
    parent.command_stream_end();
    mic.finish_turn_if_idle();
    left.stop();
    right.stop();
    mic.loop();
    assert(!physical.is_running() && !mic.is_running() && "stop reaches the physical microphone");
  }
  assert(mic.passthrough_starts() == 2 && "each start without a buffer is counted");
  voice_assistant::global_voice_assistant = nullptr;
  std::cout << "PASS allocation failure pass-through\n";
}

// Without the buffer, a wake word during a reply must still start a new turn, without history.
static void reply_restart_without_buffer() {
  PhysicalMicrophone physical;
  switch_::Switch wake_sound;
  TimingComponent parent;
  voice_assistant::VoiceAssistant va;
  voice_assistant::global_voice_assistant = &va;
  PreRollMicrophone mic;
  mic.set_source(&physical);
  mic.set_wake_sound(&wake_sound);
  mic.set_parent(&parent);
  test_allocation_fails = true;
  mic.setup();
  test_allocation_fails = false;
  parent.set_pre_roll(&mic);
  parent.setup();
  std::vector<StereoFrame> received;
  mic.add_data_callback([&](const microphone::AudioCapture &capture) {
    const auto data = capture.data;
    const auto first = received.size();
    received.resize(first + data.size() / sizeof(StereoFrame));
    std::memcpy(received.data() + first, data.data(), data.size());
  });
  auto feed = [&](int first) {
    std::vector<uint8_t> data(256 * sizeof(StereoFrame));
    for (int i = 0; i < 256; ++i) {
      StereoFrame frame{first + i, -first - i};
      std::memcpy(data.data() + i * sizeof(frame), &frame, sizeof(frame));
    }
    physical.send(data);
  };
  enum class Restart { NORMAL, LATE, BEFORE_LISTENING };
  for (auto restart : {Restart::NORMAL, Restart::LATE, Restart::BEFORE_LISTENING}) {
    mic.start();
    va.running = true;
    set_time(100);
#ifdef USE_ASSIST_LIVE_DIAGNOSTICS
    mic.begin_turn();
    mic.listening();
    received.clear();
    feed(500);
    assert(received.size() == 256);
    TurnDiagnostics turn;
    assert(!mic.take_diagnostics(turn) && "the live turn has not finished before reply capture");
#endif
    mic.capture_reply_wake();
#ifdef USE_ASSIST_LIVE_DIAGNOSTICS
    assert(mic.take_diagnostics(turn) && "reply wake capture must finish the live turn");
    assert(turn.values[PRE_ROLL_MS] == 0 && turn.values[REPLAY_GATE_DELAY_MS] == 0 &&
           turn.passthrough && turn.values[FIRST_LIVE_QUEUE_MS] == 0);
#endif
    assert(!mic.reply_wake_ready() && "busy VA cannot start the new turn");
    mic.stop();
    set_time(580);
    va.running = false;
    mic.finish_turn_if_idle();
#ifdef USE_ASSIST_LIVE_DIAGNOSTICS
    assert(!mic.take_diagnostics(turn) && "reply stop and idle must not finish the live turn again");
#endif
    assert(mic.reply_wake_ready() && "idle VA can start the reply turn without the buffer");
    if (restart == Restart::LATE) {
      // A turn without history has no detection-to-start limit.
      set_time(1130);
      assert(mic.reply_wake_ready());
    }
    mic.wake_detected();
    // VA is still idle here, so only the cleared request can make readiness false.
    assert(!mic.reply_wake_ready() && "the start consumes the reply request");
    va.running = true;
    mic.wake_started();
    mic.start();
    mic.loop();
    assert(mic.is_running());
    parent.command_stream_start();
    mic.begin_turn();
    if (restart == Restart::BEFORE_LISTENING) {
      assert(parent.take().stage == Stage::MIC_OPEN);
      mic.finish_turn();
#ifdef USE_ASSIST_LIVE_DIAGNOSTICS
      assert(mic.take_diagnostics(turn) && "the restarted turn must have its own snapshot");
      assert(turn.values[PRE_ROLL_MS] == 0 && std::isnan(turn.values[REPLAY_GATE_DELAY_MS]) &&
             !turn.passthrough && std::isnan(turn.values[FIRST_LIVE_QUEUE_MS]) &&
             "the restarted turn must not inherit the prior gate or direct delivery");
#endif
      va.running = false;
      mic.stop();
#ifdef USE_ASSIST_LIVE_DIAGNOSTICS
      assert(!mic.take_diagnostics(turn) && "stop must not finish the restarted turn again");
#endif
      continue;
    }
    mic.listening();
    received.clear();
    feed(1000);
    assert(received.size() == 256 && received.front().left == 1000 && "live audio passes straight through");
    assert(mic.pre_roll_ms() == 0);
    const auto event = parent.take();
    assert(event.stage == Stage::MIC_OPEN && std::string(event.data).find("\"pre_roll_ms\":0") != std::string::npos);
    mic.finish_turn();
    va.running = false;
    parent.command_stream_end();
    mic.stop();
#ifdef USE_ASSIST_LIVE_DIAGNOSTICS
    assert(mic.take_diagnostics(turn) && turn.values[REPLAY_GATE_DELAY_MS] == 0 && turn.passthrough);
    assert(!mic.take_diagnostics(turn));
#endif
    assert(!mic.reply_wake_ready() && "no request stays after the turn stop");
  }
  va.running = true;
  mic.start();
  mic.capture_reply_wake();
  mic.set_privacy_mute(true);
  va.running = false;
  assert(!mic.reply_wake_ready() && "mute cancels the request without the buffer");
  mic.set_privacy_mute(false);
  assert(!mic.reply_wake_ready() && "unmute cannot revive a request without the buffer");
  va.running = true;
  mic.capture_reply_wake();
  mic.clear();
  va.running = false;
  assert(!mic.reply_wake_ready() && "error or disconnect cancels the request without the buffer");
  mic.stop();
  assert(!mic.reply_wake_ready() && "no request stays after the final stop");
  voice_assistant::global_voice_assistant = nullptr;
  std::cout << "PASS reply restart without buffer\n";
}

// VA must get the same bytes and stream format as on the stock direct route to the physical microphone.
static void wrong_format_passes_audio_through() {
  class OtherFormatMicrophone : public PhysicalMicrophone {
  public:
    OtherFormatMicrophone() { audio_stream_info_ = audio::AudioStreamInfo(16, 2, 16000); }
  } physical;
  switch_::Switch wake_sound;
  TimingComponent parent;
  voice_assistant::VoiceAssistant va;
  voice_assistant::global_voice_assistant = &va;
  PreRollMicrophone mic;
  mic.set_source(&physical);
  mic.set_wake_sound(&wake_sound);
  mic.set_parent(&parent);
  mic.setup();
  assert(!mic.failed && "a format mismatch cannot stop VA in STARTING_MICROPHONE");
  parent.set_pre_roll(&mic);
  parent.setup();
  assert(!(mic.get_audio_stream_info() != physical.get_audio_stream_info()) &&
         "listeners get the physical stream format");
  std::vector<uint8_t> raw_via, raw_direct;
  std::vector<uint8_t> via_out[2], direct_out[2];
  mic.add_data_callback([&](const microphone::AudioCapture &capture) {
    raw_via.insert(raw_via.end(), capture.data.begin(), capture.data.end());
  });
  physical.add_data_callback(
      [&](const microphone::AudioCapture &capture) {
        raw_direct.insert(raw_direct.end(), capture.data.begin(), capture.data.end());
      });
  microphone::MicrophoneSource via_left(&mic, 16, 1, false), via_right(&mic, 16, 1, false);
  microphone::MicrophoneSource direct_left(&physical, 16, 1, false), direct_right(&physical, 16, 1, false);
  microphone::MicrophoneSource *sources[4] = {&via_left, &via_right, &direct_left, &direct_right};
  std::vector<uint8_t> *outputs[4] = {&via_out[0], &via_out[1], &direct_out[0], &direct_out[1]};
  for (int i = 0; i < 4; ++i) {
    sources[i]->add_channel(i % 2);
    auto *out = outputs[i];
    sources[i]->add_data_callback([out](const microphone::AudioCapture &capture) {
      out->insert(out->end(), capture.data.begin(), capture.data.end());
    });
  }
  auto clear_outputs = [&]() {
    raw_via.clear();
    raw_direct.clear();
    for (auto *out : outputs)
      out->clear();
  };
  auto same_as_direct = [&]() {
    return raw_via == raw_direct && via_out[0] == direct_out[0] && via_out[1] == direct_out[1];
  };
  auto feed = [&](int first) {
    std::vector<uint8_t> data(256 * 2 * sizeof(int16_t));
    for (int i = 0; i < 256; ++i) {
      const int16_t frame[2] = {static_cast<int16_t>(first + i), static_cast<int16_t>(-first - i)};
      std::memcpy(data.data() + i * sizeof(frame), frame, sizeof(frame));
    }
    physical.send(data);
  };
  assert(!physical.is_running());
  via_left.start();
  via_right.start();
  assert(physical.is_running() && "start reaches the physical microphone");
  mic.loop();
  assert(mic.is_running() && "VA leaves STARTING_MICROPHONE");
  direct_left.start();
  direct_right.start();
  set_time(1000);
  mic.wake_detected();
  va.running = true;
  mic.wake_started();
  parent.command_stream_start();
  mic.begin_turn();
  mic.listening();
  clear_outputs();
  feed(1);
  assert(raw_via.size() == 1024 && via_out[0].size() == 512 && same_as_direct() &&
         "bytes are those of the direct route");
  assert(mic.pre_roll_ms() == 0);
  clear_outputs();
  // The stock mute action mutes the physical microphone; the overlay also sets the privacy mute.
  physical.set_mute_state(true);
  mic.set_privacy_mute(true);
  feed(300);
  assert(raw_via.size() == 1024 && same_as_direct() && "mute gives the same silence as the direct route");
  physical.set_mute_state(false);
  mic.set_privacy_mute(false);
  clear_outputs();
  mic.clear();
  feed(600);
  assert(raw_via.size() == 1024 && same_as_direct() && "clear does not interrupt pass-through");
  via_left.stop();
  via_right.stop();
  mic.loop();
  assert(!mic.is_running() && "the last VA stop stops the adapter");
  clear_outputs();
  feed(900);
  assert(raw_via.empty() && via_out[0].empty() && "no audio after stop");
  assert(mic.passthrough_starts() == 1);
  voice_assistant::global_voice_assistant = nullptr;
  std::cout << "PASS wrong format pass-through\n";
}

// A reply restart with the wake sound on gets no history, so the history age limit must not block it.
static void reply_wake_chime_after_history_limit(bool wake_sound_on) {
  PhysicalMicrophone physical;
  switch_::Switch wake_sound;
  TimingComponent parent;
  voice_assistant::VoiceAssistant va;
  voice_assistant::global_voice_assistant = &va;
  TestMicrophone mic;
  mic.set_source(&physical);
  mic.set_wake_sound(&wake_sound);
  mic.set_parent(&parent);
  mic.setup();
  parent.set_pre_roll(&mic);
  parent.setup();
  wake_sound.state = wake_sound_on;
  mic.start();
  std::vector<uint8_t> input(256 * sizeof(StereoFrame), 0x11);
  physical.send(input);
  va.running = true;
  set_time(100);
  mic.capture_reply_wake();
  mic.stop();
  // Idle after 480 ms of the 500 ms stop wait.
  set_time(580);
  va.running = false;
  mic.finish_turn_if_idle();
  assert(mic.reply_wake_ready() && "first check inside the history limit");
  // The 300 ms chime delay plus a 250 ms main-loop stall puts the second check at 1030 ms after detection.
  set_time(1130);
  if (!wake_sound_on) {
    assert(!mic.reply_wake_ready() && "a history turn keeps the 1000 ms detection-to-start limit");
    mic.clear();
    voice_assistant::global_voice_assistant = nullptr;
    std::cout << "PASS reply wake chime limit sound=0\n";
    return;
  }
  assert(mic.reply_wake_ready() && "wake sound on: the age limit cannot cancel a turn without history");
  mic.wake_detected();
  va.running = true;
  mic.wake_started();
  mic.start();
  parent.command_stream_start();
  mic.begin_turn();
  mic.listening();
  assert(mic.pre_roll_ms() == 0 && mic.historical_frames() == 0 && "wake sound turn has no history");
  mic.finish_turn();
  mic.stop();
  voice_assistant::global_voice_assistant = nullptr;
  std::cout << "PASS reply wake chime limit sound=1\n";
}

// The I2S task calls receive_ while the main loop runs the turn hooks.
// A ThreadSanitizer build of this scenario finds a hook that does not take the shared mutex.
static void concurrent_receive_and_hooks() {
  PhysicalMicrophone physical;
  switch_::Switch wake_sound;
  TimingComponent parent;
  voice_assistant::VoiceAssistant va;
  voice_assistant::global_voice_assistant = &va;
  TestMicrophone mic;
  mic.set_source(&physical);
  mic.set_wake_sound(&wake_sound);
  mic.set_parent(&parent);
  mic.set_length_ms(16);
  mic.setup();
  parent.set_pre_roll(&mic);
  parent.setup();
  constexpr int32_t MARKER = INT32_MIN;
  std::mutex received_mutex;
  std::vector<int32_t> received;
  // The sources start before the capture thread, because upstream MicrophoneSource
  // changes its enabled flag outside the microphone lock.
  microphone::MicrophoneSource left(&mic, 32, 1, false), right(&mic, 32, 1, false);
  left.add_channel(0);
  right.add_channel(1);
  std::vector<int32_t> right_values;
  left.add_data_callback([&](const microphone::AudioCapture &capture) {
    const auto data = capture.data;
    std::lock_guard<std::mutex> lock(received_mutex);
    for (size_t i = 0; i < data.size(); i += sizeof(int32_t)) {
      int32_t value;
      std::memcpy(&value, data.data() + i, sizeof(value));
      received.push_back(value);
    }
  });
  right.add_data_callback([&](const microphone::AudioCapture &capture) {
    const auto data = capture.data;
    std::lock_guard<std::mutex> lock(received_mutex);
    for (size_t i = 0; i < data.size(); i += sizeof(int32_t)) {
      int32_t value;
      std::memcpy(&value, data.data() + i, sizeof(value));
      right_values.push_back(value);
    }
  });
  left.start();
  right.start();
  auto marker = [&]() {
    std::lock_guard<std::mutex> lock(received_mutex);
    received.push_back(MARKER);
    right_values.push_back(MARKER);
  };
  std::atomic<bool> done{false}, hooks_started{false};
  constexpr int BLOCKS = 3000;
  std::thread capture([&]() {
    while (!hooks_started)
      std::this_thread::yield();
    std::vector<uint8_t> data(256 * sizeof(StereoFrame));
    for (int block = 0; block < BLOCKS; ++block) {
      for (int i = 0; i < 256; ++i) {
        const int32_t value = (block * 256 + i + 1) * 64;
        StereoFrame frame{value, -value};
        std::memcpy(data.data() + i * sizeof(frame), &frame, sizeof(frame));
      }
      physical.send(data);
      std::this_thread::yield();
    }
    done = true;
  });
  uint64_t now = 1000;
  int cycle = 0;
  hooks_started = true;
  while (!done || cycle < 8) {
    set_time(now);
    va.running = false;
    mic.loop();
    switch (cycle++ % 4) {
      case 0:
        mic.wake_detected();
        va.running = true;
        mic.wake_started();
        break;
      case 1:
        va.running = true;
        mic.begin_turn();
        break;
      case 2:
        va.running = true;
        mic.capture_reply_wake();
        mic.reply_wake_ready();
        va.running = false;
        mic.reply_wake_ready();
        mic.wake_detected();
        va.running = true;
        mic.wake_started();
        break;
      default:
        mic.set_privacy_mute(true);
        mic.set_privacy_mute(false);
        mic.wake_detected();
        break;
    }
    marker();
    parent.command_stream_start();
    now += 20;
    set_time(now);
    mic.listening();
    for (int i = 0; i < 4; ++i) {
      mic.loop();
      now += 8;
      set_time(now);
    }
    if (cycle % 3 == 0)
      mic.set_privacy_mute(true);
    mic.history_complete();
    mic.pre_roll_ms();
    mic.set_privacy_mute(false);
    if (cycle % 2 == 0)
      mic.clear();
    else
      mic.finish_turn();
    mic.finish_turn_if_idle();
    marker();
    std::this_thread::yield();
  }
  capture.join();
  left.stop();
  right.stop();
  // A marker can fall between the two channel callbacks of one block, so compare the channels without markers.
  auto without_markers = [&](const std::vector<int32_t> &values) {
    std::vector<int32_t> result;
    for (int32_t value : values)
      if (value != MARKER)
        result.push_back(value);
    return result;
  };
  const auto left_values = without_markers(received), right_only = without_markers(right_values);
  assert(left_values.size() == right_only.size() && "both channels get each block");
  for (size_t i = 0; i < left_values.size(); ++i)
    assert(right_only[i] == -left_values[i] && "channels stay aligned under concurrent capture");
  int32_t last = 0;
  size_t samples = 0;
  for (int32_t value : received) {
    if (value == MARKER) {
      last = 0;
      continue;
    }
    if (value == 0)
      continue;
    assert(value > last && "no duplicate or reordered frame inside one segment");
    last = value;
    ++samples;
  }
  assert(samples != 0 && "audio and hooks ran at the same time");
  voice_assistant::global_voice_assistant = nullptr;
  std::cout << "PASS concurrent receive cycles=" << cycle << "\n";
}

static void ordinary_wake_replays_history(bool after_reply_cancel) {
  PhysicalMicrophone physical;
  physical.start();
  switch_::Switch wake_sound;
  TimingComponent parent;
  voice_assistant::VoiceAssistant va;
  voice_assistant::global_voice_assistant = &va;
  TestMicrophone mic;
  mic.set_source(&physical);
  mic.set_wake_sound(&wake_sound);
  mic.set_parent(&parent);
  mic.set_length_ms(16);
  mic.setup();
  parent.set_pre_roll(&mic);
  parent.setup();

  if (after_reply_cancel) {
    set_time(100);
    va.running = true;
    mic.capture_reply_wake();
    va.running = false;
    assert(mic.reply_wake_ready() && "a reply request must be pending before cancellation");
    mic.clear();
  }

  std::vector<uint8_t> history(256 * sizeof(StereoFrame), 1);
  std::vector<uint8_t> live(256 * sizeof(StereoFrame), 2);
  std::vector<uint8_t> received;
  mic.add_data_callback([&](const microphone::AudioCapture &capture) {
    received.insert(received.end(), capture.data.begin(), capture.data.end());
  });
  physical.send(history);
  set_time(200);
  mic.wake_detected();
  va.running = true;
  mic.wake_started();
  mic.start();
  set_time(220);
  parent.command_stream_start();
  set_time(240);
  mic.listening();
  if (!after_reply_cancel) {
    assert(parent.empty() && "mic_open must wait for history to be sent");
    physical.send(live);
  }
  mic.loop();
  assert(received == history && "the ordinary wake must send fresh history first");
  if (!after_reply_cancel)
    assert(mic.queued_frames() == 256 && "live frames must still be queued at history completion");
  assert(!parent.empty() && "mic_open must not wait for the live queue to drain");
  const auto event = parent.take();
  assert(event.stage == Stage::MIC_OPEN && event.device_ms == 220);
  assert(std::string(event.data).find("\"pre_roll_ms\":16") != std::string::npos);

  if (!after_reply_cancel) {
    advance_time(8);
    mic.loop();
    history.insert(history.end(), live.begin(), live.end());
    assert(received == history && mic.queued_frames() == 0);
  }
  assert(parent.empty() && "there must be exactly one mic_open per turn");
  mic.stop();
  voice_assistant::global_voice_assistant = nullptr;
}

template<typename T> static void wake_chime_hold(const std::string &mode) {
  const bool limited = mode == "limit";
  const bool tail = mode == "tail";
  const bool idle_late = mode == "idle-late";
  const bool no_announcement = mode == "no-announcement";
  const bool no_callback = mode == "timeout";
  const bool not_heard = no_announcement || no_callback;
  const bool shifted = mode == "shifted";
  const bool stalled = mode == "stalled";
  PhysicalMicrophone physical;
  physical.start();
  switch_::Switch wake_sound;
  wake_sound.state = mode != "switch-off";
  speaker::Speaker announcement;
  media_player::MediaPlayer player;
  TimingComponent parent;
  voice_assistant::VoiceAssistant va;
  voice_assistant::global_voice_assistant = &va;
  T mic;
  mic.set_source(&physical);
  mic.set_wake_sound(&wake_sound);
  mic.set_parent(&parent);
  mic.set_length_ms(limited ? 1000 : tail ? 48 : 16);
  if constexpr (requires { mic.set_announcement_speaker(&announcement); }) {
    if (mode != "disabled")
      mic.set_announcement_speaker(&announcement);
  }
  if constexpr (requires { mic.set_announcement_player(&player); }) {
    if (mode != "disabled")
      mic.set_announcement_player(&player);
  }
  if constexpr (requires { mic.set_wake_sound_mute_delay_ms(0); }) {
    if (!shifted && !stalled)
      mic.set_wake_sound_mute_delay_ms(0);
  }
  mic.setup();
  parent.set_pre_roll(&mic);
  parent.setup();

  constexpr int64_t arm_us = 2000000;
  constexpr size_t frame_bytes = sizeof(StereoFrame);
  const int64_t shift = shifted || stalled ? 300000 : 0;
  const int64_t mute_begin = tail ? arm_us * 2 - 60181 : (arm_us + shift + (limited ? 880000 : 120000)) * 2;
  const int64_t mute_end = (arm_us + shift + (limited ? 1615000 : 329000)) * 2;
  std::vector<uint8_t> received, expected;
  mic.add_data_callback([&](const microphone::AudioCapture &capture) {
    received.insert(received.end(), capture.data.begin(), capture.data.end());
  });
  auto capture = [&](int64_t stamp, bool mask = false, size_t frames = 256) {
    std::vector<uint8_t> data(frames * frame_bytes);
    for (size_t i = 0; i < data.size(); ++i)
      data[i] = 1 + (i + stamp) % 251;
    expected.insert(expected.end(), data.begin(), data.end());
    for (size_t i = 0; i < frames; ++i) {
      const int64_t sample = stamp * 2 + i * 125;
      if (mask && sample >= mute_begin && sample <= mute_end)
        std::fill_n(expected.end() - (frames - i) * frame_bytes, frame_bytes, 0);
    }
    physical.send(data, stamp);
  };

  if (limited) {
    capture(arm_us - 1000000, false, 128);
    for (int64_t t = -992000; t < -16000; t += 16000)
      capture(arm_us + t);
  }
  if (tail) {
    capture(arm_us - 48028, true);
    capture(arm_us - 32028, true);
    capture(arm_us - 16028, true);
  } else {
    capture(arm_us - 16000);
  }
  set_time(2000);
  mic.wake_detected();
  va.running = true;
  mic.wake_started();
  mic.start();
  mic.listening();

  if (mode == "disabled") {
    expected.clear();
    capture(arm_us);
    mic.loop();
    assert(received == expected && "disabled option passes live PCM immediately without history");
  } else if (mode == "switch-off") {
    capture(arm_us);
    mic.loop();
    advance_time(8);
    mic.loop();
    assert(received == expected && "an enabled option with the wake sound off still replays ordinary history");
  } else {
    const auto add_block = [&](int64_t elapsed) {
      capture(arm_us + elapsed, !not_heard);
    };

    add_block(0);
    mic.loop();
    assert(received.empty() && "enabled wake must hold history and live PCM at the replay gate");
    if (mode == "privacy" || mode == "stop" || mode == "cancel" || mode == "error") {
      if (mode == "privacy")
        mic.set_privacy_mute(true);
      else if (mode == "stop")
        mic.stop();
      else if (mode == "error")
        mic.clear();
      else
        va.running = false;
      set_time(2100);
      announcement.played(441, 2100000);
      mic.loop();
      assert(mic.history_complete() && "canceling hold must clear pending history");
      if (mode == "privacy") {
        add_block(100000);
        assert(received == std::vector<uint8_t>(256 * frame_bytes) && "privacy mute sends only silence");
        mic.set_privacy_mute(false);
      }
      received.clear();
      expected.clear();
      va.running = false;
      mic.loop();
      if (mode != "stop")
        mic.stop();
      va.running = true;
      mic.start();
      mic.listening();
      capture(arm_us + 200000);
      mic.loop();
      assert(received == expected && "a button start after cancellation must not replay held audio");
    } else {
      const int64_t release_us = limited || stalled ? 1500000 : not_heard ? 1000000 :
                                 shifted ? 640000 : idle_late ? 410000 : 320000;
      const int64_t announce_us = tail ? 95000 : limited ? 880000 : 44000;
      const int64_t idle_us = tail ? 140000 : limited ? 1000000 : idle_late ? 350000 : 190000;
      for (int64_t t = 1000; t <= release_us; t += 1000) {
        test_time_us = arm_us + t;
        if (t % 16000 == 0 && (!shifted || (t != 624000 && t != 640000)) && (!stalled || t < 512000))
          add_block(t);
        if (shifted && t == 624000)
          capture(arm_us + t, true, 64);
        if (shifted && t == 640000)
          capture(arm_us + 628000, true, 192);
        if (!no_announcement && t == announce_us)
          player.publish(media_player::MEDIA_PLAYER_STATE_ANNOUNCING);
        if (!no_announcement && t == idle_us)
          player.publish(media_player::MEDIA_PLAYER_STATE_IDLE);
        if ((tail || no_announcement) && t == 12000)
          announcement.played(443, test_time_us - 2000);
        if (!limited && !not_heard && (t == 162000 || t == 182000 || t == 211000))
          announcement.played(441, test_time_us - 2000);
        if (limited && t >= 920000 && t <= 1495000 && (t - 920000) % 25000 == 0)
          announcement.played(441, test_time_us);
        mic.loop();
        if (t < release_us)
          assert(received.empty() && "audio must stay held until the exact quiet or timeout limit");
      }
      assert(!received.empty() && "the hold must release at its exact limit");
      assert(received.size() == 256 * frame_bytes && "release starts with one paced replay block");
      int64_t elapsed = release_us + 1000;
      for (; elapsed <= release_us + 192000; elapsed += 1000) {
        test_time_us = arm_us + elapsed;
        if (shifted && elapsed == release_us + 1000)
          add_block(release_us);
        if (elapsed % 16000 == 0) {
          if (limited || not_heard)
            announcement.played(441, test_time_us);
          add_block(elapsed);
        }
        mic.loop();
      }
      for (int64_t t = elapsed; t < elapsed + 3000000; t += 8000) {
        test_time_us = arm_us + t;
        mic.loop();
      }
      assert(received == expected && "only the inclusive chime window may change, across all blocks");
      assert(mic.queued_frames() == 0);
      assert(mic.pre_roll_ms() == (limited ? 1000 : tail ? 48 : 16));
      expected.clear();
      received.clear();
      add_block(elapsed + 3000000);
      assert(received == expected && "audio resumes direct delivery after catch-up");
#ifdef USE_ASSIST_LIVE_DIAGNOSTICS
      mic.finish_turn();
      TurnDiagnostics turn;
      assert(mic.take_diagnostics(turn));
      const auto check_diagnostics = [&]<typename Snapshot>(const Snapshot &snapshot) {
        if constexpr (requires { snapshot.chime; }) {
          assert(snapshot.chime.hold_ms == release_us / 1000);
          assert(snapshot.chime.chime_not_heard == not_heard);
          assert(snapshot.chime.arm_to_chime_start_ms == (limited ? 900 : not_heard ? 0 : tail ? -10 : 140));
          assert(snapshot.chime.chime_length_ms == (limited ? 595 : not_heard ? 0 : tail ? 219 : 69));
          assert(snapshot.chime.muted_ms == (limited ? 735 : not_heard ? 0 : tail ? 359 : stalled ? 92 : 209));
          if constexpr (requires { snapshot.chime.wake_sound_mute_delay_ms; }) {
            assert(snapshot.chime.wake_sound_mute_delay_ms == shift / 1000);
          } else if (shifted) {
            assert(false && "snapshot must report the configured capture delay");
          }
        } else {
          assert(false && "the snapshot must report chime timing and muting");
        }
      };
      check_diagnostics(turn);
#endif
    }
  }
  mic.stop();
  voice_assistant::global_voice_assistant = nullptr;
}

#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
template<typename T> static void wake_chime_device_order(const std::string &mode) {
  PhysicalMicrophone physical;
  switch_::Switch wake_sound;
  wake_sound.state = true;
  speaker::Speaker speaker;
  media_player::MediaPlayer player;
  TimingComponent parent;
  voice_assistant::VoiceAssistant va;
  voice_assistant::global_voice_assistant = &va;
  T mic;
  mic.set_source(&physical);
  mic.set_wake_sound(&wake_sound);
  mic.set_announcement_speaker(&speaker);
  mic.set_announcement_player(&player);
  if constexpr (requires { mic.set_wake_sound_mute_delay_ms(0); })
    mic.set_wake_sound_mute_delay_ms(0);
  mic.set_parent(&parent);
  mic.set_length_ms(16);
  test_allocation_fails = mode == "allocation";
  mic.setup();
  test_allocation_fails = false;
  parent.set_pre_roll(&mic);
  parent.setup();

  if (mode == "allocation") {
    bool available = true;
    if constexpr (requires { mic.wake_sound_hold_available(); })
      available = mic.wake_sound_hold_available();
    assert(!available && "allocation failure must select the stock wake-sound delay");
    voice_assistant::global_voice_assistant = nullptr;
    return;
  }

  constexpr int64_t arm_us = 2000000;
  constexpr size_t bytes_per_frame = sizeof(StereoFrame);
  constexpr size_t block_bytes = 256 * bytes_per_frame;
  const bool splice = mode == "splice";
  const int64_t speaker_offset = splice ? 1200000 : 0;
  std::vector<uint8_t> expected, received;
  size_t va_queued = 0;
  const auto capture = [&](int64_t time_ms, bool expect = true) {
    const int64_t stamp = arm_us + time_ms * 1000;
    std::vector<uint8_t> data(block_bytes);
    for (size_t i = 0; i < data.size(); ++i)
      data[i] = 1 + (i + time_ms + 16) % 251;
    if (expect) {
      for (size_t i = 0; i < 256; ++i) {
        const int64_t tick = stamp * 2 + i * 125;
        const bool quiet = tick >= (arm_us + (splice ? 860000 : 160000)) * 2 &&
                           tick <= (arm_us + speaker_offset + 367999) * 2;
        for (size_t b = 0; b < bytes_per_frame; ++b)
          expected.push_back(quiet ? 0 : data[i * bytes_per_frame + b]);
      }
    }
    physical.send(data, stamp);
  };
  mic.add_data_callback([&](const microphone::AudioCapture &block) {
    received.insert(received.end(), block.data.begin(), block.data.end());
    va_queued += block.data.size() / bytes_per_frame;
  });

  capture(-16);
  set_time(2000);
  mic.wake_detected();
  va.running = true;
  mic.wake_started();
  mic.start();

  const bool early_gate = mode == "credit";
  const bool feedback_gate_first = mode == "gate-before-release";
  const bool overflow = mode == "overflow";
  const bool delayed = mode == "late-gate";
  const int64_t gate_ms = early_gate || feedback_gate_first ? 40 :
                          splice ? 1500 : overflow ? 2080 : delayed ? 1200 : 700;
  const int64_t run_ms = splice ? 1650 : early_gate ? 800 : gate_ms + 2600;
  bool drained_with_live_input = false;
  for (int64_t t = 0; t <= run_ms; ++t) {
    test_time_us = arm_us + t * 1000;
    if (mode == "mute-pre-gate" && t == 80) {
      mic.set_privacy_mute(true);
      assert(mic.history_complete() && "privacy mute before STT_START must unbind the wake gate");
      mic.set_privacy_mute(false);
      advance_time(44);
      mic.listening();
      expected.clear();
      capture(124);
      mic.loop();
      assert(received == expected && "a gate after privacy mute must not replay the canceled wake");
      break;
    }
    if (t == 44)
      player.publish(media_player::MEDIA_PLAYER_STATE_ANNOUNCING);
    if (t == (splice ? 900 : 200))
      speaker.played(441, test_time_us);
    if (t == 248 + speaker_offset / 1000)
      speaker.played(441, test_time_us - 1);
    if (t == 250)
      player.publish(media_player::MEDIA_PLAYER_STATE_IDLE);
    if (t == gate_ms) {
      assert(received.empty() && "pre-roll must not reach VA before STT_START");
      mic.listening();
      if (overflow)
        mic.loop();
    }
    if (t > gate_ms && !early_gate && !splice) {
      va_queued -= std::min<size_t>(32, va_queued);
      va.free_bytes = (8192 - va_queued) * sizeof(int16_t);
    }
    if (splice) {
      if (t == 1560) {
        assert(received == expected && mic.queued_frames() == 0 && "splice needs an empty replay queue");
        capture(1560);
        assert(received.size() == block_bytes && "in-window block must rejoin paced replay");
      }
      if (t == 1600) {
        capture(1600);
        assert(received == expected && "post-window block must pass through directly");
      }
    } else if (t % 16 == 0) {
      // At STT_START there are 2080 ms of post-arm capture. The oldest 576 ms
      // after the mute window must go, not the lookback or the muted frames.
      capture(t, !overflow || t < 368 || t >= 944);
    }
    mic.loop();
    const int64_t pcm_release_ms = 368;
    if (feedback_gate_first && t < pcm_release_ms)
      assert(received.empty() && "an open gate must not release audio while the chime hold is active");
    if (early_gate && t >= pcm_release_ms)
      assert(va_queued <= static_cast<size_t>((t - pcm_release_ms + 256) * 16) &&
             "pre-release time must not earn non-feedback replay credit");
    if (!early_gate && !splice && t >= gate_ms) {
      assert(va_queued <= 8192 && "feedback replay must fit the VA ring");
      drained_with_live_input |= t > std::max(gate_ms, pcm_release_ms) && t % 16 == 0 && mic.queued_frames() == 0;
    }
  }

  if (!early_gate && mode != "mute-pre-gate") {
    assert(received == expected && "device-order replay must preserve the lookback and the exact mute window");
    if (!splice)
      assert(drained_with_live_input && "feedback catch-up must drain the queue while capture continues at 1x");
    if (overflow) {
      mic.finish_turn();
      TurnDiagnostics snapshot;
      assert(mic.take_diagnostics(snapshot));
      assert(snapshot.values[DROPPED_MS] == 576 && snapshot.values[OVERFLOWS] == 36 &&
             "late-gate overflow must count discarded post-window audio");
    }
  }
  mic.stop();
  voice_assistant::global_voice_assistant = nullptr;
}
#endif

static void reconnect_emits_mic_open(bool allocation_fails) {
  PhysicalMicrophone physical;
  switch_::Switch wake_sound;
  TimingComponent parent;
  voice_assistant::VoiceAssistant va;
  voice_assistant::global_voice_assistant = &va;
  PreRollMicrophone mic;
  mic.set_source(&physical);
  mic.set_wake_sound(&wake_sound);
  mic.set_parent(&parent);
  test_allocation_fails = allocation_fails;
  mic.setup();
  test_allocation_fails = false;
  parent.set_pre_roll(&mic);
  parent.setup();

  set_time(1000);
  va.running = true;
  mic.start();
  parent.command_stream_start();
  mic.listening();
  assert(parent.take().stage == Stage::MIC_OPEN);
  // ESPHome calls on_client_disconnected without on_end during microphone streaming.
  mic.clear();
  mic.stop();
  va.running = false;
  mic.loop();

  set_time(2000);
  va.running = true;
  mic.start();
  parent.command_stream_start();
  assert(!parent.empty() && "reconnect must emit a new MIC_OPEN without a previous on_end");
  const auto event = parent.take();
  assert(event.stage == Stage::MIC_OPEN && event.device_ms == 2000);
  assert(parent.empty());
  mic.stop();
  voice_assistant::global_voice_assistant = nullptr;
  std::cout << "PASS disconnect and reconnect\n";
}

#ifdef USE_ASSIST_LIVE_DIAGNOSTICS
static void unarmed_turn_diagnostics(bool allocation_fails) {
  PhysicalMicrophone physical;
  switch_::Switch wake_sound;
  AssistLiveComponent parent;
  voice_assistant::VoiceAssistant va;
  voice_assistant::global_voice_assistant = &va;
  PreRollMicrophone mic;
  mic.set_source(&physical);
  mic.set_wake_sound(&wake_sound);
  mic.set_parent(&parent);
  test_allocation_fails = allocation_fails;
  mic.setup();
  test_allocation_fails = false;
  size_t bytes_delivered = 0;
  mic.add_data_callback([&](const microphone::AudioCapture &capture) { bytes_delivered += capture.data.size(); });

  va.running = true;
  mic.start();
  set_time(100);
  mic.begin_turn();
  mic.listening();
  std::array<uint8_t, sizeof(StereoFrame)> input{};
  allocations = 0;
  count_allocations = true;
  physical.send(input);
  count_allocations = false;
  assert(allocations == 0 && bytes_delivered == input.size() && "direct audio must not allocate");
  if (allocation_fails)
    physical.send({});
  TurnDiagnostics turn;
  assert(!mic.take_diagnostics(turn) && "snapshots describe completed turns only");
  mic.clear();
  mic.finish_turn();
  assert(mic.take_diagnostics(turn) && "a completed direct turn must produce a snapshot even without history");
  assert(turn.values[REPLAY_GATE_DELAY_MS] == 0 && "an unarmed turn reached the listening gate");
  assert(turn.passthrough && turn.values[FIRST_LIVE_QUEUE_MS] == 0 &&
         "direct delivery stays recorded after an empty block in fallback");
  for (const auto field : {PRE_ROLL_MS, HISTORY_TRIMMED_MS, OVERFLOWS, DROPPED_MS, TURN_END_QUEUE_MS})
    assert(turn.values[field] == 0 && "no history or queue use in a direct turn");
  assert(allocation_fails ? std::isnan(turn.values[HISTORY_END_QUEUE_MS]) : turn.values[HISTORY_END_QUEUE_MS] == 0);
  assert(turn.expired_gates == 0);
  assert(!mic.take_diagnostics(turn) && "finish after clear must not produce a duplicate snapshot");

  physical.send(input);
  mic.begin_turn();
  mic.listening();
  physical.send({});
  mic.finish_turn();
  assert(mic.take_diagnostics(turn) && turn.values[REPLAY_GATE_DELAY_MS] == 0);
  assert(!turn.passthrough && std::isnan(turn.values[FIRST_LIVE_QUEUE_MS]) &&
         "neither inter-turn audio nor an empty block is a direct delivery in this turn");

  mic.begin_turn();
  mic.finish_turn();
  assert(mic.take_diagnostics(turn) && std::isnan(turn.values[REPLAY_GATE_DELAY_MS]) &&
         "a turn that ends before listening has no gate measurement");
  if (allocation_fails) {
    mic.start();
    mic.begin_turn();
    mic.listening();
    physical.send(input);
    mic.stop();
    assert(!mic.take_diagnostics(turn) && "one listener remains after the first Stop");
    mic.stop();
    assert(mic.take_diagnostics(turn) && "the last listener Stop must finish the turn");
    assert(turn.values[PRE_ROLL_MS] == 0 && turn.values[REPLAY_GATE_DELAY_MS] == 0 &&
           turn.passthrough && turn.values[FIRST_LIVE_QUEUE_MS] == 0);
    mic.finish_turn();
    assert(!mic.take_diagnostics(turn) && "finish after Stop must not produce a duplicate snapshot");

    mic.start();
    mic.begin_turn();
    mic.stop();
    assert(mic.take_diagnostics(turn) && "the next Stop must produce a fresh snapshot");
    assert(turn.values[PRE_ROLL_MS] == 0 && std::isnan(turn.values[REPLAY_GATE_DELAY_MS]) &&
           !turn.passthrough && std::isnan(turn.values[FIRST_LIVE_QUEUE_MS]) &&
           "the next turn must not inherit the prior gate or direct delivery");
    assert(!mic.take_diagnostics(turn));
  }
  mic.stop();
  voice_assistant::global_voice_assistant = nullptr;
}
#endif

int main(int argc, char **argv) {
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
  if (argc == 2 && std::string(argv[1]).starts_with("chime-device-")) {
    wake_chime_device_order<TestMicrophone>(std::string(argv[1]).substr(13));
    std::cout << "PASS " << argv[1] << '\n';
    return 0;
  }
#endif
  if (argc == 2 && std::string(argv[1]).starts_with("chime-")) {
    wake_chime_hold<TestMicrophone>(std::string(argv[1]).substr(6));
    std::cout << "PASS " << argv[1] << '\n';
    return 0;
  }
  if (argc == 2 && (std::string(argv[1]) == "wake-after-reply-cancel" ||
                    std::string(argv[1]) == "history-before-live-catch-up")) {
    ordinary_wake_replays_history(std::string(argv[1]) == "wake-after-reply-cancel");
    std::cout << "PASS " << argv[1] << '\n';
    return 0;
  }
  if (argc == 2 && (std::string(argv[1]) == "disconnect-buffered" ||
                    std::string(argv[1]) == "disconnect-fallback")) {
    reconnect_emits_mic_open(std::string(argv[1]) == "disconnect-fallback");
    return 0;
  }
  if (argc == 2 && std::string(argv[1]) == "concurrent") {
    concurrent_receive_and_hooks();
    return 0;
  }
#ifdef USE_ASSIST_LIVE_DIAGNOSTICS
  if (argc == 2 && std::string(argv[1]) == "unarmed-diagnostics") {
    unarmed_turn_diagnostics(false);
    unarmed_turn_diagnostics(true);
    std::cout << "PASS unarmed turn diagnostics with and without buffer\n";
    return 0;
  }
#endif
  allocation_failure_passes_audio_through();
  wrong_format_passes_audio_through();
  reply_restart_without_buffer();
  reply_wake_chime_after_history_limit(true);
  reply_wake_chime_after_history_limit(false);
  concurrent_receive_and_hooks();
  reply_wake_history<TestMicrophone>(16);
  reply_wake_history<TestMicrophone>(900);
#ifdef USE_ASSIST_LIVE_PRE_ROLL_BUFFER_FEEDBACK
  feedback_drain_model(0);
  feedback_drain_model(1);
  feedback_drain_model(2);
  std::cout << "PASS feedback drain models\n";
#endif
  retained_source_lifecycle<TestMicrophone>();
  muted_receive_does_not_allocate();
  start_eligibility_is_bounded_and_chime_cannot_arm();
  std::cout << "PASS microphone adapter\n";
}
