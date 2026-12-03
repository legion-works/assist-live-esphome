// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>
#include <algorithm>
#include <cstring>

namespace esphome::assist_live {
struct StereoFrame { int32_t left, right; };
class PreRollBuffer {
public:
  // Keep replay backlog bounded. See the public design record:
  // https://github.com/legion-works/assist-live/blob/main/docs/design.md
  static constexpr uint32_t MAX_EXTRA_BACKLOG_MS = 256;
  // VA makes and clears the two new-turn rings before STT start.
  static constexpr uint64_t MAX_ARM_TO_START_MS = 1000;
  PreRollBuffer(StereoFrame *memory, size_t history, size_t capacity,
                uint32_t sample_rate = 16000)
      : memory_(memory), history_(history), capacity_(capacity), rate_(sample_rate) {}

  // The caller serializes capture, turn hooks, and output with one mutex.
  void push(const StereoFrame *frames, size_t count) {
    if (muted_)
      return;
    for (size_t i = 0; i < count; ++i) {
      if (pending() == capacity_) {
        const size_t drop = std::min(pending(), block_frames());
        if (active_ || armed_) {
          dropped_ += drop;
          dropped_history_ += active_ ? std::min<uint64_t>(drop, history_remaining()) : drop;
          ++overflows_;
        }
        read_ += drop;
      }
      memory_[write_++ % capacity_] = frames[i];
      if (!active_ && !armed_ && pending() > history_)
        read_ = write_ - history_;
    }
  }

  void arm(uint64_t now) {
    if (muted_ || active_)
      return;
    discard_front_(pending() - std::min<size_t>(history_, pending()));
    armed_ = true;
    detection_ms_ = now;
    dropped_ = dropped_history_ = overflows_ = trimmed_ = 0;
  }

  void start(uint64_t now, bool wake_sound) {
    start_(now, wake_sound, false);
  }

#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
  static constexpr size_t CAPTURE_BLOCK_FRAMES = 256;
  static constexpr int64_t CAPTURE_TICKS_PER_FRAME = 125;
  struct CaptureBlock {
    int64_t first_tick;
    size_t next;
    uint16_t begin, end;
  };

  void set_capture_blocks(CaptureBlock *blocks, size_t slots) {
    blocks_ = blocks;
    slots_ = slots;
  }

  void push_timed_block(const uint8_t *data, size_t count, int64_t first_tick) {
    if (muted_)
      return;
    while (count != 0) {
      const size_t frames = std::min(count, CAPTURE_BLOCK_FRAMES);
      while (pending() + frames > capacity_ || (free_ == NO_BLOCK && used_slots_ == slots_)) {
        const auto history_left = history_remaining();
        const auto drop = preserve_lookback_ ? discard_wake_bridge_() :
                                             discard_front_(std::min(pending(), block_frames()));
        if (drop == 0)
          return;
        if (active_ || armed_) {
          dropped_ += drop;
          dropped_history_ += active_ ? std::min<uint64_t>(drop, history_left) :
                                       (preserve_lookback_ ? 0 : drop);
          ++overflows_;
        }
      }
      const size_t slot = alloc_block_();
      auto &block = blocks_[slot];
      block = {first_tick, NO_BLOCK, 0, static_cast<uint16_t>(frames)};
      std::memcpy(memory_ + slot * CAPTURE_BLOCK_FRAMES, data, frames * sizeof(StereoFrame));
      if (last_ == NO_BLOCK)
        first_ = slot;
      else
        blocks_[last_].next = slot;
      last_ = slot;
      write_ += frames;
      if (!active_ && !armed_ && pending() > history_)
        discard_front_(pending() - history_);
      count -= frames;
      data += frames * sizeof(StereoFrame);
      if (first_tick != 0)
        first_tick += static_cast<int64_t>(frames) * CAPTURE_TICKS_PER_FRAME;
    }
  }

  void protect_wake_lookback() { preserve_lookback_ = true; lookback_frames_ = pending(); }
  void start_chime_wake(uint64_t now) { start_(now, false, true); }
  void set_release_horizon(int64_t tick) { release_tick_ = tick; }
  int64_t next_capture_tick() const {
    return first_ == NO_BLOCK ? 0 : frame_tick_(blocks_[first_], blocks_[first_].begin);
  }

  void set_mute_window(int64_t begin, int64_t end) {
    mute_begin_ = begin;
    mute_end_ = end;
  }

  bool overlaps_mute_window(int64_t first, int64_t last) const {
    return mute_end_ != 0 && first != 0 && first <= mute_end_ && last >= mute_begin_;
  }

  size_t muted_frames() const { return muted_frames_; }
#endif

 private:
  void start_(uint64_t now, bool wake_sound, bool chime_wake) {
    if (!armed_ || wake_sound || muted_ || (!chime_wake && now - detection_ms_ > MAX_ARM_TO_START_MS)) {
      discard_front_(pending());
      detection_ms_ = 0;
      dropped_ = dropped_history_ = overflows_ = trimmed_ = 0;
    }
    trimmed_ = !chime_wake && pending() > rate_ ? pending() - rate_ : 0;
    discard_front_(trimmed_);
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
    preserve_lookback_ = false;
#endif
    // Report a maximum of 1000 ms of history even if the replay gate is late.
    history_end_ = std::min<uint64_t>(write_, read_ + rate_);
    armed_ = false;
    active_ = true;
    listening_ = false;
    start_ms_ = next_ms_ = now;
    history_sent_ = live_sent_ = handed_ = 0;
    history_end_queue_ms_ = history_remaining() == 0 ? static_cast<int32_t>(queue_delay_ms()) : -1;
    first_live_queue_ms_ = -1;
    passthrough_reached_ = false;
  }

 public:
  void listen() { listening_ = true; }

  void stop() {
    size_t storage_frames = capacity_;
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
    if (blocks_ != nullptr)
      storage_frames = slots_ * CAPTURE_BLOCK_FRAMES;
    first_ = last_ = free_ = NO_BLOCK;
    used_slots_ = lookback_frames_ = 0;
    preserve_lookback_ = false;
#endif
    std::memset(memory_, 0, storage_frames * sizeof(StereoFrame));
    read_ = write_ = history_end_ = 0;
    armed_ = active_ = listening_ = false;
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
    mute_begin_ = mute_end_ = 0;
    release_tick_ = INT64_MAX;
    muted_frames_ = 0;
#endif
  }

  void reset_turn() {
    stop();
    history_sent_ = live_sent_ = handed_ = 0;
    dropped_ = dropped_history_ = overflows_ = trimmed_ = 0;
    detection_ms_ = start_ms_ = next_ms_ = 0;
    first_live_queue_ms_ = history_end_queue_ms_ = -1;
    passthrough_reached_ = false;
  }

  void mute(bool muted) {
    if (muted)
      stop();
    muted_ = muted;
  }

  size_t pop(uint64_t now, bool ready, StereoFrame *out, size_t maximum) {
    return pop_(now, ready, out, maximum, false, 0);
  }

  size_t pop_with_buffer_free(uint64_t now, bool ready, StereoFrame *out, size_t maximum,
                              size_t free_frames) {
    return pop_(now, ready, out, maximum, true, free_frames);
  }

private:
  size_t pop_(uint64_t now, bool ready, StereoFrame *out, size_t maximum,
              bool feedback, size_t free_frames) {
    if (!active_ || !listening_ || !ready || muted_ || now < next_ms_)
      return 0;
    size_t count = std::min({pending(), maximum, block_frames()});
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
    if (blocks_ != nullptr && release_tick_ != INT64_MAX) {
      size_t eligible = 0;
      for (auto slot = first_; slot != NO_BLOCK && eligible < count; slot = blocks_[slot].next) {
        const auto &block = blocks_[slot];
        const auto first = frame_tick_(block, block.begin);
        if (first != 0 && first > release_tick_)
          break;
        const auto frames = std::min<size_t>(block.end - block.begin, count - eligible);
        const auto available = first == 0 ? frames : std::min<size_t>(frames,
            (release_tick_ - first) / CAPTURE_TICKS_PER_FRAME + 1);
        eligible += available;
        if (available != frames)
          break;
      }
      count = eligible;
    }
#endif
    if (feedback) {
      const size_t reserve = MAX_EXTRA_BACKLOG_MS * rate_ / 1000;
      if (free_frames < reserve + count)
        return 0;
    } else {
      // VA has 512 ms rings. At most 256 ms is extra backlog over 1x live audio.
      const uint64_t credit = (now - start_ms_ + MAX_EXTRA_BACKLOG_MS) * rate_ / 1000;
      if (handed_ >= credit)
        return 0;
      count = std::min<uint64_t>(count, credit - handed_);
    }
    if (count == 0)
      return 0;
    const size_t historical = std::min<uint64_t>(count, history_remaining());
    for (size_t i = 0; i < count; ++i) {
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
      if (blocks_ != nullptr) {
        const auto &block = blocks_[first_];
        const auto ticks = frame_tick_(block, block.begin);
        if (mute_end_ != 0 && ticks != 0 && ticks >= mute_begin_ && ticks <= mute_end_) {
          out[i] = {};
          ++muted_frames_;
        } else {
          out[i] = memory_[first_ * CAPTURE_BLOCK_FRAMES + block.begin];
        }
        discard_front_(1);
        continue;
      }
#endif
      out[i] = memory_[read_++ % capacity_];
    }
    history_sent_ += historical;
    live_sent_ += count - historical;
    handed_ += count;
    if (history_remaining() == 0 && history_end_queue_ms_ < 0)
      history_end_queue_ms_ = queue_delay_ms();
    if (count != historical && first_live_queue_ms_ < 0)
      first_live_queue_ms_ = queue_delay_ms();
    next_ms_ = now + std::max<uint64_t>(1, (count * 1000 + 2 * rate_ - 1) / (2 * rate_));
    return count;
  }

public:
  void account_passthrough(size_t frames) {
    if (frames == 0)
      return;
    live_sent_ += frames;
    handed_ += frames;
    if (first_live_queue_ms_ < 0)
      first_live_queue_ms_ = 0;
    passthrough_reached_ = true;
  }
  size_t pending() const { return static_cast<size_t>(write_ - read_); }
  size_t history_remaining() const { return read_ < history_end_ ? history_end_ - read_ : 0; }
  size_t history_sent() const { return history_sent_; }
  size_t live_sent() const { return live_sent_; }
  size_t dropped_frames() const { return dropped_; }
  size_t dropped_history() const { return dropped_history_; }
  size_t trimmed_frames() const { return trimmed_; }
  size_t overflows() const { return overflows_; }
  uint64_t handed_frames() const { return handed_; }
  uint32_t pre_roll_ms() const { return history_sent_ * 1000 / rate_; }
  bool passthrough() const { return active_ && listening_ && pending() == 0; }
  bool active() const { return active_; }
  int32_t history_end_queue_ms() const { return history_end_queue_ms_; }
  int32_t first_live_queue_ms() const { return first_live_queue_ms_; }
  uint32_t queue_delay_ms() const { return pending() * 1000 / rate_; }
  bool passthrough_reached() const { return passthrough_reached_; }
  uint64_t detection_ms() const { return detection_ms_; }
  uint64_t start_ms() const { return start_ms_; }
  size_t block_frames() const { return rate_ * 16 / 1000; }

 private:
  size_t discard_front_(size_t count) {
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
    if (blocks_ != nullptr) {
      size_t remaining = count;
      while (remaining != 0) {
        auto &block = blocks_[first_];
        const auto step = std::min<size_t>(remaining, block.end - block.begin);
        block.begin += step;
        remaining -= step;
        if (block.begin == block.end)
          free_block_(NO_BLOCK, first_);
      }
    }
#endif
    read_ += count;
    return count;
  }

#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
  static constexpr size_t NO_BLOCK = static_cast<size_t>(-1);

  static int64_t frame_tick_(const CaptureBlock &block, size_t offset) {
    return block.first_tick == 0 ? 0 : block.first_tick + static_cast<int64_t>(offset) * CAPTURE_TICKS_PER_FRAME;
  }

  size_t alloc_block_() {
    if (free_ == NO_BLOCK)
      return used_slots_++;
    const auto slot = free_;
    free_ = blocks_[slot].next;
    return slot;
  }

  void free_block_(size_t previous, size_t slot) {
    auto &block = blocks_[slot];
    if (previous == NO_BLOCK)
      first_ = block.next;
    else
      blocks_[previous].next = block.next;
    if (last_ == slot)
      last_ = previous;
    block.next = free_;
    free_ = slot;
  }

  size_t drop_block_tail_(size_t previous, size_t slot, size_t offset) {
    auto &block = blocks_[slot];
    const auto frames = block.end - offset;
    block.end = offset;
    if (block.begin == block.end)
      free_block_(previous, slot);
    read_ += frames;
    return frames;
  }

  size_t discard_wake_bridge_() {
    size_t lookback = lookback_frames_;
    size_t fallback = NO_BLOCK, fallback_prev = NO_BLOCK, fallback_start = 0;
    size_t prev = NO_BLOCK;
    for (size_t slot = first_; slot != NO_BLOCK; prev = slot, slot = blocks_[slot].next) {
      const auto &block = blocks_[slot];
      const auto in_lookback = std::min<size_t>(lookback, block.end - block.begin);
      lookback -= in_lookback;
      const size_t begin = block.begin + in_lookback;
      if (begin == block.end)
        continue;
      if (fallback == NO_BLOCK) {
        fallback = slot;
        fallback_prev = prev;
        fallback_start = begin;
      }
      const auto tick = frame_tick_(block, begin);
      if (mute_end_ == 0)
        return drop_block_tail_(prev, slot, begin);
      if (tick != 0 && frame_tick_(block, block.end - 1) > mute_end_) {
        const size_t offset = tick > mute_end_ ? begin : begin + (mute_end_ - tick) / CAPTURE_TICKS_PER_FRAME + 1;
        return drop_block_tail_(prev, slot, offset);
      }
    }
    // A full queue can end inside the chime window before the replay gate.
    return fallback == NO_BLOCK ? 0 : drop_block_tail_(fallback_prev, fallback, fallback_start);
  }

#endif

  StereoFrame *memory_;
  size_t history_, capacity_;
  uint32_t rate_;
  uint64_t read_{0}, write_{0}, history_end_{0};
  uint64_t detection_ms_{0}, start_ms_{0}, next_ms_{0}, handed_{0};
  size_t history_sent_{0}, live_sent_{0}, dropped_{0}, dropped_history_{0}, overflows_{0}, trimmed_{0};
  int32_t history_end_queue_ms_{-1}, first_live_queue_ms_{-1};
  bool passthrough_reached_{false};
  bool armed_{false}, active_{false}, listening_{false}, muted_{false};
#ifdef USE_ASSIST_LIVE_WAKE_SOUND_MUTE
  CaptureBlock *blocks_{nullptr};
  size_t slots_{0}, used_slots_{0}, first_{NO_BLOCK}, last_{NO_BLOCK}, free_{NO_BLOCK};
  size_t lookback_frames_{0};
  bool preserve_lookback_{false};
  int64_t mute_begin_{0}, mute_end_{0};
  int64_t release_tick_{INT64_MAX};
  size_t muted_frames_{0};
#endif
};
}
