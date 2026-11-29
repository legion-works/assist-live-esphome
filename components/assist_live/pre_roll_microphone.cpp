// SPDX-License-Identifier: GPL-3.0-or-later
#include "pre_roll_microphone.h"
#ifdef USE_ASSIST_LIVE_PRE_ROLL
#include "assist_live.h"
#include "esphome/components/api/api_connection.h"
#include "esphome/components/voice_assistant/voice_assistant.h"
#include "esphome/core/log.h"
#include <cinttypes>
#include <cstdio>

namespace esphome::assist_live {
static const char *const TAG = "assist_live.pre_roll";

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
    RAMAllocator<StereoFrame> allocator;
    memory_ = allocator.allocate(capacity_);
    if (memory_ == nullptr) {
      capacity_ = 0;
      ESP_LOGW(TAG, "Pre-roll PCM allocation failed; pass-through without history");
    } else {
      std::memset(memory_, 0, capacity_ * sizeof(StereoFrame));
      buffer_.reset(new PreRollBuffer(memory_, length_ms_ * 16, capacity_));
    }
  }
  source_->add_data_callback([this](const microphone::AudioCapture &capture) { receive_(capture); });
}

void PreRollMicrophone::update_mute_() {
  const bool muted = privacy_mute_ || source_->get_mute_state();
  if (muted == effective_mute_)
    return;
  effective_mute_ = muted;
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
    push_frames_(data);
  if (listeners_ != 0 && !arm_pending_ && !wake_bound_ &&
      (idle || passthrough_ || effective_mute_)) {
    deliver_(capture);
    if (turn_active_)
      buffer_->account_passthrough(data.size() / sizeof(StereoFrame));
    return;
  }
  if (idle || (wake_bound_ && arm_expired_) || data.size() % sizeof(StereoFrame) != 0) {
    // The stock I2S source delivers whole stereo frames.
    return;
  }
  push_frames_(data);
}

void PreRollMicrophone::push_frames_(std::span<const uint8_t> data) {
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
  if (wake_sound_->state)
    return;
  arm_ms_ = AssistLiveComponent::monotonic_ms();
  arm_pending_ = true;
  arm_expired_ = false;
  passthrough_ = false;
  buffer_->arm(arm_ms_);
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
  if (va == nullptr || !va->is_running() || effective_mute_ || wake_sound_->state) {
    buffer_->stop();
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
  arm_expired_ = arm_expired_ || arm_to_start_ms_ > PreRollBuffer::MAX_ARM_TO_START_MS;
  buffer_->start(now, wake_sound_->state || arm_expired_);
  buffer_->listen();
  wake_bound_ = false;
  passthrough_ = arm_expired_ || effective_mute_ || wake_sound_->state;
  if (buffer_->trimmed_frames() != 0)
    ESP_LOGD(TAG, "History trimmed_ms=%u (1000 ms total limit)",
             static_cast<unsigned>(buffer_->trimmed_frames() / 16));
}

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
    if (wake_bound_ && !arm_expired_ &&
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
#ifdef USE_ASSIST_LIVE_DIAGNOSTICS
      diagnostics_.finish_turn(*buffer_, arm_to_start_ms_, arm_expired_, replay_gate_ms_.has_value());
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
