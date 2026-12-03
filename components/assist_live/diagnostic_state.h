// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "pre_roll_buffer.h"
#include <array>
#include <cmath>

namespace esphome::assist_live {
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
struct ChimeDiagnostics {
  int32_t arm_to_chime_start_ms{0};
  uint32_t chime_length_ms{0}, muted_ms{0}, max_lag_ms{0}, max_gap_ms{0};
  uint32_t wake_sound_mute_delay_ms{0};
  bool chime_not_heard{false};
};
#endif
enum TurnSensor : size_t {
  PRE_ROLL_MS, REPLAY_GATE_DELAY_MS, HISTORY_TRIMMED_MS, OVERFLOWS, DROPPED_MS,
  FIRST_LIVE_QUEUE_MS, HISTORY_END_QUEUE_MS, TURN_END_QUEUE_MS, TURN_SENSOR_COUNT
};
enum CounterSensor : size_t {
  EVENTS_SENT, EVENTS_CONFIRMED, EVENTS_DROPPED, EVENTS_REFUSED,
  SENDER_INITIALIZATION_FAILURES, EXPIRED_GATES, COUNTER_SENSOR_COUNT
};
struct TurnDiagnostics {
  std::array<float, TURN_SENSOR_COUNT> values{};
  uint32_t expired_gates{0};
  bool passthrough{false};
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
  ChimeDiagnostics chime;
#endif
};

class DiagnosticState {
public:
  void finish_turn(const PreRollBuffer &buffer, uint64_t gate_delay, bool expired,
                   bool gate_reached = true) {
    if (expired)
      ++expired_gates_;
    turn_.values = {
        gate_reached ? static_cast<float>(buffer.pre_roll_ms()) : 0.0f,
        gate_reached ? static_cast<float>(gate_delay) : NAN,
        static_cast<float>(buffer.trimmed_frames() / 16),
        static_cast<float>(buffer.overflows()),
        static_cast<float>(buffer.dropped_frames() / 16),
        buffer.first_live_queue_ms() < 0 ? NAN : static_cast<float>(buffer.first_live_queue_ms()),
        buffer.history_end_queue_ms() < 0 ? NAN : static_cast<float>(buffer.history_end_queue_ms()),
        static_cast<float>(buffer.queue_delay_ms())};
    turn_.expired_gates = expired_gates_;
    turn_.passthrough = buffer.passthrough_reached();
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
    turn_.chime = {};
#endif
    pending_ = true;
  }
  void finish_turn_without_buffer(bool gate_reached, bool direct_delivery) {
    turn_.values.fill(0.0f);
    turn_.values[REPLAY_GATE_DELAY_MS] = gate_reached ? 0.0f : NAN;
    turn_.values[FIRST_LIVE_QUEUE_MS] = direct_delivery ? 0.0f : NAN;
    turn_.values[HISTORY_END_QUEUE_MS] = NAN;
    turn_.expired_gates = expired_gates_;
    turn_.passthrough = direct_delivery;
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
    turn_.chime = {};
#endif
    pending_ = true;
  }
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
  void set_chime(const ChimeDiagnostics &chime) { turn_.chime = chime; }
#endif
  bool take_turn(TurnDiagnostics &turn) {
    if (!pending_)
      return false;
    turn = turn_;
    pending_ = false;
    return true;
  }
  bool counters_due(uint64_t now) {
    if (published_ && now - published_ms_ < 1000)
      return false;
    published_ = true;
    published_ms_ = now;
    return true;
  }

protected:
  TurnDiagnostics turn_;
  uint32_t expired_gates_{0};
  uint64_t published_ms_{0};
  bool pending_{false}, published_{false};
};
}
