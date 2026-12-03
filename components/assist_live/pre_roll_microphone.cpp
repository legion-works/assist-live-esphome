// SPDX-License-Identifier: GPL-3.0-or-later
#include "pre_roll_microphone.h"
#ifdef USE_ASSIST_LIVE_PRE_ROLL
#include "assist_live.h"
#include "esphome/components/api/api_connection.h"
#include "esphome/components/voice_assistant/voice_assistant.h"
#include "esphome/core/log.h"
#include <cinttypes>
#include <cstdio>
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
#include "esp_timer.h"
#endif

namespace esphome::assist_live {
static const char *const TAG = "assist_live.pre_roll";
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
static constexpr int64_t CHIME_LEAD_US = 20000;
static constexpr int64_t CHIME_TAIL_US = 120000;
static constexpr int64_t CHIME_QUIET_US = 60000;
static constexpr int64_t CHIME_REPORT_SLACK_US = CHIME_QUIET_US;
static constexpr int64_t CHIME_FIRST_CALLBACK_LIMIT_US = 1000000;
static constexpr int64_t CHIME_CLOSE_LIMIT_US = 1500000;
// At 16 kHz, a frame lasts 62.5 us. Use half-microsecond ticks at the window edges.
static constexpr int64_t TICKS_PER_US = 2;
#endif

void PreRollMicrophone::setup() {
  audio_stream_info_ = source_->get_audio_stream_info();
  output_.reserve(256 * sizeof(StereoFrame));
  silence_.resize(256 * sizeof(StereoFrame), 0);
  // Do not mark the component failed: ESPHome then skips loop(), and VA waits in
  // STARTING_MICROPHONE for is_running() without a time limit.
  if (audio_stream_info_ != audio::AudioStreamInfo(32, 2, 16000)) {
    ESP_LOGW(TAG, "Pre-roll requires 16 kHz, 32-bit stereo PCM; pass-through without history");
  } else {
    capacity_ = (length_ms_ + 1000) * 16;
    size_t storage_frames = capacity_;
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
    const bool chime_enabled = announcement_speaker_ != nullptr && announcement_player_ != nullptr;
    size_t slots = 0;
    if (chime_enabled) {
      capacity_ = (length_ms_ + CHIME_CLOSE_LIMIT_US / 1000 + 16) * 16;
      const auto block = PreRollBuffer::CAPTURE_BLOCK_FRAMES;
      // A partial block at the start of the lookback can occupy one more slot.
      slots = (capacity_ + block - 1) / block + 1;
      storage_frames = slots * block;
    }
#endif
    RAMAllocator<StereoFrame> allocator;
    memory_ = allocator.allocate(storage_frames);
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
    if (memory_ != nullptr && chime_enabled) {
      capture_blocks_ = RAMAllocator<PreRollBuffer::CaptureBlock>().allocate(slots);
      if (capture_blocks_ == nullptr) {
        allocator.deallocate(memory_, storage_frames);
        memory_ = nullptr;
      }
    }
#endif
    if (memory_ == nullptr) {
      capacity_ = 0;
      ESP_LOGW(TAG, "Pre-roll PCM allocation failed; pass-through without history");
    } else {
      std::memset(memory_, 0, storage_frames * sizeof(StereoFrame));
      buffer_.reset(new PreRollBuffer(memory_, length_ms_ * 16, capacity_));
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
      if (capture_blocks_ != nullptr) {
        buffer_->set_capture_blocks(capture_blocks_, slots);
        announcement_speaker_->add_audio_output_callback(
            [this](uint32_t frames, int64_t timestamp) { chime_played_(frames, timestamp); });
        announcement_player_->add_on_state_callback(
            [this](media_player::MediaPlayerState state) { chime_player_state_(state); });
      }
#endif
    }
  }
  source_->add_data_callback([this](const microphone::AudioCapture &capture) { receive_(capture); });
}

void PreRollMicrophone::update_mute_() {
  const bool muted = privacy_mute_ || source_->get_mute_state();
  if (muted == effective_mute_)
    return;
  effective_mute_ = muted;
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
  if (muted && chime_wake_()) {
    cancel_chime_();
    wake_bound_ = false;
  }
#endif
  if (buffer_)
    buffer_->mute(muted);
  if (muted) {
    arm_pending_ = false;
    reply_pending_ = false;
  }
  if (listeners_ != 0)
    passthrough_ = true;
}

void PreRollMicrophone::deliver_(const microphone::AudioCapture &capture) {
  if (effective_mute_ || get_mute_state()) {
    // Reuse the setup allocation, also when a source supplies a larger block.
    constexpr size_t SILENCE_BYTES = 256 * sizeof(StereoFrame);
    for (size_t offset = 0; offset < capture.data.size(); offset += SILENCE_BYTES) {
      silence_.resize(std::min(SILENCE_BYTES, capture.data.size() - offset));
      publish_audio_(silence_, capture.stream_info);
    }
  } else {
    data_callbacks_.call(capture);
  }
}

void PreRollMicrophone::receive_(const microphone::AudioCapture &capture) {
  const auto data = capture.data;
  LockGuard lock(mutex_);
  update_mute_();
  if (!buffer_) {
    if (listeners_ != 0) {
      deliver_(capture);
#ifdef USE_ASSIST_LIVE_DIAGNOSTICS
      direct_delivery_ |= turn_active_ && !data.empty();
#endif
    }
    return;
  }
  const bool idle = !turn_active_ && !arm_pending_;
  if (idle && !effective_mute_)
    push_frames_(capture);
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
  const size_t frame_count = data.size() / sizeof(StereoFrame);
  const int64_t first_tick = capture.capture_time_us * TICKS_PER_US;
  const int64_t now_us = chime_ ? esp_timer_get_time() : 0;
  if (chime_wake_() && passthrough_ && first_tick != 0 && frame_count != 0) {
    expire_chime_(now_us);
    const int64_t last_tick = first_tick + static_cast<int64_t>(frame_count - 1) *
                                              PreRollBuffer::CAPTURE_TICKS_PER_FRAME;
    if (last_tick > release_horizon_(now_us) || buffer_->overlaps_mute_window(first_tick, last_tick))
      passthrough_ = false;
  }
#endif
  if (listeners_ != 0 && !arm_pending_ && !wake_bound_ &&
      (idle || passthrough_ || effective_mute_)) {
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
    if (frame_count != 0)
      record_chime_delivery_(now_us, first_tick);
#endif
    deliver_(capture);
    if (turn_active_)
      buffer_->account_passthrough(data.size() / sizeof(StereoFrame));
    return;
  }
  if (idle || (wake_bound_ && arm_expired_) || data.size() % sizeof(StereoFrame) != 0) {
    // The stock I2S source delivers whole stereo frames.
    return;
  }
  push_frames_(capture);
}

void PreRollMicrophone::push_frames_(const microphone::AudioCapture &capture) {
  const auto data = capture.data;
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
  if (capture_blocks_ != nullptr) {
    const auto frames = data.size() / sizeof(StereoFrame);
    const auto first_tick = capture.capture_time_us * TICKS_PER_US;
    buffer_->push_timed_block(data.data(), frames, first_tick);
    return;
  }
#endif
  // memcpy does not require the physical byte vector to have int32 alignment.
  for (size_t offset = 0; offset + sizeof(StereoFrame) <= data.size(); offset += sizeof(StereoFrame)) {
    StereoFrame frame;
    std::memcpy(&frame, data.data() + offset, sizeof(frame));
    buffer_->push(&frame, 1);
  }
}

void PreRollMicrophone::wake_detected() {
  finish_turn_if_idle();
  LockGuard lock(mutex_);
  if (!buffer_) {
    // The start consumes a reply request that has no history.
    reply_pending_ = arm_pending_ = false;
    return;
  }
  update_mute_();
  auto *va = voice_assistant::global_voice_assistant;
  if (va == nullptr || va->is_running() || turn_active_ || effective_mute_)
    return;
  if (reply_pending_) {
    reply_pending_ = false;
    if (wake_sound_->state) {
      arm_pending_ = false;
      buffer_->stop();
    }
    return;
  }
  if (wake_sound_->state) {
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
    if (!wake_sound_mute_available())
      return;
    chime_.emplace(ChimeTurn{esp_timer_get_time()});
    chime_->diagnostics.wake_sound_mute_delay_ms = wake_sound_mute_delay_ms_;
#else
    return;
#endif
  }
  arm_ms_ = AssistLiveComponent::monotonic_ms();
  arm_pending_ = true;
  arm_expired_ = false;
  passthrough_ = false;
  buffer_->arm(arm_ms_);
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
  if (chime_wake_())
    buffer_->protect_wake_lookback();
#endif
  ESP_LOGD(TAG, "Wake detection device_ms=%" PRIu64, buffer_->detection_ms());
}

void PreRollMicrophone::capture_reply_wake() {
  finish_turn();
  LockGuard lock(mutex_);
  update_mute_();
  auto *va = voice_assistant::global_voice_assistant;
  if (va == nullptr || !va->is_running() || effective_mute_)
    return;
  arm_ms_ = AssistLiveComponent::monotonic_ms();
  arm_pending_ = reply_pending_ = true;
  arm_expired_ = passthrough_ = false;
  // Without the buffer, the request stays so that the new turn starts without history.
  if (!buffer_)
    return;
  buffer_->arm(arm_ms_);
  ESP_LOGD(TAG, "Wake detection device_ms=%" PRIu64, buffer_->detection_ms());
}

bool PreRollMicrophone::reply_wake_ready() {
  LockGuard lock(mutex_);
  update_mute_();
  auto *va = voice_assistant::global_voice_assistant;
  // A turn without the buffer or with the wake sound gets no history, so the history age limit does not apply.
  return reply_pending_ && arm_pending_ && !effective_mute_ && va != nullptr && !va->is_running() &&
         (!buffer_ || wake_sound_->state ||
          AssistLiveComponent::monotonic_ms() - arm_ms_ <= PreRollBuffer::MAX_ARM_TO_START_MS);
}

void PreRollMicrophone::wake_started() {
  LockGuard lock(mutex_);
  if (!buffer_ || !arm_pending_)
    return;
  arm_pending_ = false;
  auto *va = voice_assistant::global_voice_assistant;
  bool unfiltered_wake_sound = wake_sound_->state;
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
  unfiltered_wake_sound &= !chime_wake_();
#endif
  if (va == nullptr || !va->is_running() || effective_mute_ || unfiltered_wake_sound) {
    buffer_->stop();
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
    chime_.reset();
#endif
    return;
  }
  turn_active_ = wake_bound_ = true;
  last_pre_roll_ms_ = 0;
  arm_to_start_ms_ = 0;
  reported_overflows_ = 0;
  fast_loop_.start();
}

void PreRollMicrophone::begin_turn() {
  LockGuard lock(mutex_);
  if (turn_active_)
    return;
  update_mute_();
  turn_active_ = true;
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
  chime_.reset();
#endif
  arm_pending_ = wake_bound_ = arm_expired_ = false;
  arm_to_start_ms_ = last_pre_roll_ms_ = 0;
  if (buffer_) {
    buffer_->start(AssistLiveComponent::monotonic_ms(), true);
    buffer_->listen();
  }
  passthrough_ = true;
}

void PreRollMicrophone::start() {
  LockGuard lock(mutex_);
  if (listeners_++ != 0)
    return;
  update_mute_();
  if (!buffer_)
    ++passthrough_starts_;
  source_->start();
  state_ = microphone::STATE_STARTING;
}

void PreRollMicrophone::listening() {
  begin_turn();
  LockGuard lock(mutex_);
  if (!turn_active_ || listeners_ == 0 || replay_gate_ms_)
    return;
  const uint64_t now = AssistLiveComponent::monotonic_ms();
  replay_gate_ms_ = now;
  ESP_LOGD(TAG, "Replay gate device_ms=%" PRIu64, now);
  if (!wake_bound_)
    return;
  update_mute_();
  arm_to_start_ms_ = now - arm_ms_;
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
  if (chime_wake_()) {
    chime_->last_delivery_us = esp_timer_get_time();
    buffer_->start_chime_wake(now);
    buffer_->listen();
    wake_bound_ = false;
    return;
  }
#endif
  arm_expired_ = arm_expired_ || arm_to_start_ms_ > PreRollBuffer::MAX_ARM_TO_START_MS;
  buffer_->start(now, wake_sound_->state || arm_expired_);
  buffer_->listen();
  wake_bound_ = false;
  passthrough_ = arm_expired_ || effective_mute_ || wake_sound_->state;
  if (buffer_->trimmed_frames() != 0)
    ESP_LOGD(TAG, "History trimmed_ms=%u (1000 ms total limit)",
             static_cast<unsigned>(buffer_->trimmed_frames() / 16));
}

#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
void PreRollMicrophone::chime_played_(uint32_t frames, int64_t timestamp) {
  LockGuard lock(mutex_);
  const int64_t now = esp_timer_get_time();
  expire_chime_(now);
  if (!chime_ || chime_->closed || !chime_->announcement_seen || chime_->later_announcement_seen ||
      frames == 0 || timestamp <= 0)
    return;
  const int64_t end_ticks = timestamp * TICKS_PER_US;
  if (!chime_->last_callback_us) {
    const auto rate = announcement_speaker_->get_audio_stream_info().get_sample_rate();
    if (rate == 0)
      return;
    // Round the duration down to put the first muted tick at or after the actual start.
    chime_->start_ticks = end_ticks - static_cast<int64_t>(frames) * 1000000 * TICKS_PER_US / rate;
    chime_->diagnostics.arm_to_chime_start_ms = (chime_->start_ticks - chime_->arm_us * TICKS_PER_US) /
                                               (1000 * TICKS_PER_US);
  }
  chime_->end_us = timestamp;
  chime_->last_callback_us = now;
  chime_->diagnostics.chime_length_ms = (end_ticks - chime_->start_ticks) / (1000 * TICKS_PER_US);
  update_chime_window_();
}

void PreRollMicrophone::chime_player_state_(media_player::MediaPlayerState state) {
  LockGuard lock(mutex_);
  const int64_t now = esp_timer_get_time();
  expire_chime_(now);
  if (!chime_ || chime_->closed)
    return;
  if (state == media_player::MEDIA_PLAYER_STATE_ANNOUNCING) {
    if (chime_->announcement_end_us) {
      chime_->later_announcement_seen = true;
      return;
    }
    chime_->announcement_seen = true;
  } else if (chime_->announcement_seen && !chime_->announcement_end_us) {
    chime_->announcement_end_us = now;
  }
}

void PreRollMicrophone::expire_chime_(int64_t now) {
  if (!chime_ || chime_->closed)
    return;
  const auto elapsed = now - chime_->arm_us;
  const bool heard = chime_->last_callback_us.has_value();
  const bool not_heard = !heard && elapsed >= CHIME_FIRST_CALLBACK_LIMIT_US;
  // The media player can finish decoding before the speaker finishes playing.
  const bool quiet = heard && chime_->announcement_end_us &&
                     now - std::max(*chime_->last_callback_us, *chime_->announcement_end_us) >= CHIME_QUIET_US;
  const bool limit = elapsed >= CHIME_CLOSE_LIMIT_US;
  if (limit && !quiet && !not_heard)
    ESP_LOGW(TAG, "Wake sound callback limit reached");
  if (not_heard || quiet || limit)
    close_chime_(not_heard);
}

void PreRollMicrophone::close_chime_(bool not_heard) {
  chime_->closed = true;
  chime_->diagnostics.chime_not_heard = not_heard;
  if (not_heard) {
    chime_->diagnostics.arm_to_chime_start_ms = 0;
    chime_->diagnostics.chime_length_ms = 0;
    ESP_LOGW(TAG, "chime_not_heard");
  }
}

void PreRollMicrophone::update_chime_window_() {
  const int64_t delay_us = static_cast<int64_t>(wake_sound_mute_delay_ms_) * 1000;
  const int64_t end = (chime_->end_us + delay_us + CHIME_TAIL_US) * TICKS_PER_US;
  buffer_->set_mute_window(chime_->start_ticks + (delay_us - CHIME_LEAD_US) * TICKS_PER_US, end);
}

int64_t PreRollMicrophone::release_horizon_(int64_t now) const {
  if (chime_->closed)
    return INT64_MAX;
  // The speaker must report playback within 60 ms. At release, [t - delay - tail,
  // t - delay + lead] ends at or before now - slack. Its playback has been reported.
  // The latest reported playback end is sufficient; no open mute end is necessary.
  return (now + static_cast<int64_t>(wake_sound_mute_delay_ms_) * 1000 - CHIME_LEAD_US - CHIME_REPORT_SLACK_US) *
         TICKS_PER_US;
}

void PreRollMicrophone::record_chime_delivery_(int64_t now, int64_t first_tick) {
  if (!chime_ || !replay_gate_ms_)
    return;
  auto &d = chime_->diagnostics;
  if (first_tick > 0 && now * TICKS_PER_US > first_tick)
    d.max_lag_ms = std::max(d.max_lag_ms, static_cast<uint32_t>((now * TICKS_PER_US - first_tick) /
                                                               (1000 * TICKS_PER_US)));
  if (chime_->last_delivery_us)
    d.max_gap_ms = std::max(d.max_gap_ms, static_cast<uint32_t>((now - *chime_->last_delivery_us) / 1000));
  chime_->last_delivery_us = now;
}

void PreRollMicrophone::cancel_chime_() {
  if (!chime_)
    return;
  if (!chime_->cancelled)
    chime_->diagnostics.muted_ms = buffer_->muted_frames() / 16;
  chime_->closed = true;
  chime_->cancelled = true;
}
#endif

void PreRollMicrophone::loop() {
  finish_turn_if_idle();
  auto *va = voice_assistant::global_voice_assistant;
  auto *connection = va == nullptr ? nullptr : va->get_api_connection();
  const bool ready = connection != nullptr && connection->try_to_clear_buffer(false);
  bool complete = false;
  {
    LockGuard lock(mutex_);
    update_mute_();
    if (listeners_ != 0 && source_->is_running())
      state_ = microphone::STATE_RUNNING;
    if (!buffer_)
      return;
    bool regular_wake = wake_bound_;
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
    const auto now_us = chime_ ? esp_timer_get_time() : 0;
    expire_chime_(now_us);
    const auto first_tick = chime_ ? buffer_->next_capture_tick() : 0;
    if (chime_wake_()) {
      buffer_->set_release_horizon(release_horizon_(now_us));
      if (!passthrough_ && replay_gate_ms_)
        fast_loop_.start();
    }
    regular_wake &= !chime_wake_();
#endif
    if (regular_wake && !arm_expired_ &&
        AssistLiveComponent::monotonic_ms() - arm_ms_ > PreRollBuffer::MAX_ARM_TO_START_MS) {
      arm_expired_ = true;
      buffer_->reset_turn();
    }
    StereoFrame frames[256];
#ifdef USE_ASSIST_LIVE_PRE_ROLL_BUFFER_FEEDBACK
    // Final validation fixes each VA channel at 16-bit mono.
    const size_t free_frames = va == nullptr ? 0 : va->get_microphone_buffer_free() / sizeof(int16_t);
    const auto count = buffer_->pop_with_buffer_free(AssistLiveComponent::monotonic_ms(), ready, frames, 256,
                                                    free_frames);
#else
    const auto count = buffer_->pop(AssistLiveComponent::monotonic_ms(), ready, frames, 256);
#endif
    if (count != 0) {
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
      record_chime_delivery_(now_us, first_tick);
#endif
      output_.resize(count * sizeof(StereoFrame));
      std::memcpy(output_.data(), frames, output_.size());
      // Output and capture share the mutex to keep the pass-through splice ordered.
      publish_audio_(output_, audio_stream_info_);
      passthrough_ = buffer_->passthrough();
    }
    if (passthrough_)
      fast_loop_.stop();
    if (buffer_->overflows() != reported_overflows_) {
      reported_overflows_ = buffer_->overflows();
      ESP_LOGW(TAG, "Pre-roll overflow count=%u dropped_ms=%u dropped_history_ms=%u",
               static_cast<unsigned>(reported_overflows_),
               static_cast<unsigned>(buffer_->dropped_frames() / 16),
               static_cast<unsigned>(buffer_->dropped_history() / 16));
    }
    complete = !wake_bound_ && !arm_pending_ && buffer_->history_remaining() == 0;
  }
  if (complete)
    parent_->pre_roll_complete();
}

void PreRollMicrophone::log_turn_() {
  char gate_ms[21] = "unknown";
  if (replay_gate_ms_)
    std::snprintf(gate_ms, sizeof(gate_ms), "%" PRIu64, *replay_gate_ms_);
  ESP_LOGD(TAG, "Turn wake_ms=%" PRIu64 " replay_gate_ms=%s"
           " history_samples=%u live_samples=%u overflow_count=%u dropped_ms=%u trimmed_ms=%u",
           buffer_->detection_ms(), gate_ms,
           static_cast<unsigned>(buffer_->history_sent()),
           static_cast<unsigned>(buffer_->live_sent()),
           static_cast<unsigned>(buffer_->overflows()),
           static_cast<unsigned>(buffer_->dropped_frames() / 16),
           static_cast<unsigned>(buffer_->trimmed_frames() / 16));
  ESP_LOGD(TAG, "Turn queue first_live_ms=%" PRId32 " history_end_ms=%" PRId32
           " turn_end_ms=%u passthrough_reached=%u",
           buffer_->first_live_queue_ms(), buffer_->history_end_queue_ms(),
           static_cast<unsigned>(buffer_->queue_delay_ms()),
           static_cast<unsigned>(buffer_->passthrough_reached()));
  ESP_LOGD(TAG, "Turn arm_to_start_ms=%" PRIu64 " arm_expired=%u",
           arm_to_start_ms_, static_cast<unsigned>(arm_expired_));
}

void PreRollMicrophone::stop() {
  bool preserve_reply = false;
  {
    LockGuard lock(mutex_);
    if (listeners_ == 0 || --listeners_ != 0)
      return;
    source_->stop();
    state_ = microphone::STATE_STOPPED;
    fast_loop_.stop();
    passthrough_ = false;
    // The wake detector keeps the physical input active during the reply stop.
    preserve_reply = reply_pending_;
  }
  if (!preserve_reply)
    clear();
}

void PreRollMicrophone::finish_turn() {
  {
    LockGuard lock(mutex_);
    if (!turn_active_)
      return;
    if (buffer_) {
      last_pre_roll_ms_ = replay_gate_ms_ ? buffer_->pre_roll_ms() : 0;
      log_turn_();
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
      cancel_chime_();
      if (chime_) {
        const auto &d = chime_->diagnostics;
        ESP_LOGD(TAG, "Turn chime arm_to_chime_start_ms=%" PRId32 " chime_length_ms=%" PRIu32
                 " muted_ms=%" PRIu32 " max_lag_ms=%" PRIu32 " max_gap_ms=%" PRIu32
                 " wake_sound_mute_delay_ms=%" PRIu32 " chime_not_heard=%u",
                 d.arm_to_chime_start_ms, d.chime_length_ms, d.muted_ms, d.max_lag_ms, d.max_gap_ms,
                 d.wake_sound_mute_delay_ms,
                 static_cast<unsigned>(d.chime_not_heard));
      }
#endif
#ifdef USE_ASSIST_LIVE_DIAGNOSTICS
      diagnostics_.finish_turn(*buffer_, arm_to_start_ms_, arm_expired_, replay_gate_ms_.has_value());
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
      if (chime_)
        diagnostics_.set_chime(chime_->diagnostics);
#endif
#endif
      buffer_->reset_turn();
    }
#ifdef USE_ASSIST_LIVE_DIAGNOSTICS
    else {
      diagnostics_.finish_turn_without_buffer(replay_gate_ms_.has_value(), direct_delivery_);
      direct_delivery_ = false;
    }
#endif
    replay_gate_ms_.reset();
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
    chime_.reset();
#endif
    turn_active_ = wake_bound_ = arm_pending_ = passthrough_ = false;
    fast_loop_.stop();
  }
  parent_->pre_roll_complete();
  parent_->command_stream_end();
}

void PreRollMicrophone::finish_turn_if_idle() {
  auto *va = voice_assistant::global_voice_assistant;
  if (va != nullptr && !va->is_running())
    finish_turn();
}

bool PreRollMicrophone::turn_active() {
  LockGuard lock(mutex_);
  return turn_active_;
}

void PreRollMicrophone::clear() {
  finish_turn();
  LockGuard lock(mutex_);
  if (buffer_)
    buffer_->stop();
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
  chime_.reset();
#endif
  arm_pending_ = wake_bound_ = passthrough_ = reply_pending_ = false;
}

void PreRollMicrophone::set_privacy_mute(bool muted) {
  LockGuard lock(mutex_);
  privacy_mute_ = muted;
  update_mute_();
}

bool PreRollMicrophone::history_complete() {
  LockGuard lock(mutex_);
  return !buffer_ || (!wake_bound_ && !arm_pending_ && buffer_->history_remaining() == 0);
}

uint32_t PreRollMicrophone::pre_roll_ms() {
  LockGuard lock(mutex_);
  return buffer_ && turn_active_ && replay_gate_ms_ ? buffer_->pre_roll_ms() : last_pre_roll_ms_;
}

void PreRollMicrophone::dump_config() {
  ESP_LOGCONFIG(TAG, "Pre-roll: %u ms lookback, %u PCM bytes (PSRAM preferred)",
                static_cast<unsigned>(length_ms_),
                static_cast<unsigned>(capacity_ * sizeof(StereoFrame)));
  if (!buffer_)
    ESP_LOGW(TAG, "Pre-roll buffer missing, starts=%u", static_cast<unsigned>(passthrough_starts_));
}
}
#endif
