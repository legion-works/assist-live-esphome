// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "esphome/core/defines.h"
#ifdef USE_ASSIST_LIVE_PRE_ROLL
#include "esphome/components/microphone/microphone.h"
#include "esphome/components/switch/switch.h"
#include "esphome/core/component.h"
#include "pre_roll_buffer.h"
#if defined(USE_ASSIST_LIVE_DIAGNOSTICS) || defined(USE_ASSIST_LIVE_WAKE_SOUND_MUTE)
#include "diagnostic_state.h"
#endif
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
#include "esphome/components/media_player/media_player.h"
#include "esphome/components/speaker/speaker.h"
#endif
#include <memory>
#include <optional>
#include <span>

namespace esphome::assist_live {
class AssistLiveComponent;

class PreRollMicrophone : public Component, public microphone::Microphone {
public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  void on_shutdown() override { clear(); }
  float get_setup_priority() const override { return setup_priority::AFTER_WIFI; }
  void start() override;
  void stop() override;
  void set_source(microphone::Microphone *source) { source_ = source; }
  void set_wake_sound(switch_::Switch *value) { wake_sound_ = value; }
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
  void set_announcement_speaker(speaker::Speaker *value) { announcement_speaker_ = value; }
  void set_announcement_player(media_player::MediaPlayer *value) { announcement_player_ = value; }
  void set_wake_sound_mute_delay_ms(uint32_t value) { wake_sound_mute_delay_ms_ = value; }
  bool wake_sound_mute_available() const { return capture_blocks_ != nullptr; }
#endif
  void set_length_ms(uint32_t value) { length_ms_ = value; }
  void set_parent(AssistLiveComponent *value) { parent_ = value; }
  void wake_detected();
  void capture_reply_wake();
  bool reply_wake_ready();
  void wake_started();
  void begin_turn();
  void finish_turn();
  void finish_turn_if_idle();
  bool turn_active();
  void listening();
  void set_privacy_mute(bool muted);
  void clear();
  bool history_complete();
  uint32_t pre_roll_ms();
  // Starts without a history buffer, because its allocation or the PCM format check failed.
  uint32_t passthrough_starts() {
    LockGuard lock(mutex_);
    return passthrough_starts_;
  }
#ifdef USE_ASSIST_LIVE_DIAGNOSTICS
  bool take_diagnostics(TurnDiagnostics &turn) {
    LockGuard lock(mutex_);
    return diagnostics_.take_turn(turn);
  }
#endif

protected:
  void receive_(const microphone::AudioCapture &capture);
  void deliver_(const microphone::AudioCapture &capture);
  void push_frames_(const microphone::AudioCapture &capture);
  void update_mute_();
  void log_turn_();
  microphone::Microphone *source_{nullptr};
  switch_::Switch *wake_sound_{nullptr};
  AssistLiveComponent *parent_{nullptr};
  Mutex mutex_;
  HighFrequencyLoopRequester fast_loop_;
  StereoFrame *memory_{nullptr};
  std::unique_ptr<PreRollBuffer> buffer_;
  std::vector<uint8_t> output_, silence_;
  uint32_t length_ms_{200};
  size_t capacity_{0}, reported_overflows_{0};
  unsigned listeners_{0};
  uint64_t arm_ms_{0}, arm_to_start_ms_{0};
  std::optional<uint64_t> replay_gate_ms_;
  uint32_t last_pre_roll_ms_{0}, passthrough_starts_{0};
  bool arm_pending_{false}, arm_expired_{false};
  bool reply_pending_{false};
  bool turn_active_{false}, wake_bound_{false};
  bool privacy_mute_{false}, effective_mute_{false}, passthrough_{false};
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
  struct ChimeTurn {
    int64_t arm_us;
    int64_t start_ticks{0}, end_us{0};
    std::optional<int64_t> last_callback_us{}, announcement_end_us{};
    std::optional<int64_t> last_delivery_us{};
    bool closed{false}, cancelled{false}, announcement_seen{false};
    bool later_announcement_seen{false};
    ChimeDiagnostics diagnostics{};
  };
  void chime_played_(uint32_t frames, int64_t timestamp);
  void chime_player_state_(media_player::MediaPlayerState state);
  void expire_chime_(int64_t now);
  void close_chime_(bool not_heard);
  void update_chime_window_();
  void cancel_chime_();
  int64_t release_horizon_(int64_t now) const;
  void record_chime_delivery_(int64_t now, int64_t first_tick);
  bool chime_wake_() const { return chime_ && !chime_->cancelled; }
  speaker::Speaker *announcement_speaker_{nullptr};
  media_player::MediaPlayer *announcement_player_{nullptr};
  PreRollBuffer::CaptureBlock *capture_blocks_{nullptr};
  uint32_t wake_sound_mute_delay_ms_{300};
  std::optional<ChimeTurn> chime_;
#endif
#ifdef USE_ASSIST_LIVE_DIAGNOSTICS
  DiagnosticState diagnostics_;
  bool direct_delivery_{false};
#endif
};
}
#endif
