// SPDX-License-Identifier: GPL-3.0-or-later
#include <algorithm>
#include <cassert>
#include <coroutine>
#include <cstdarg>
#include <cstdio>
#include <cstdint>
#include <exception>
#include <functional>
#include <iostream>
#include <string>
#include <utility>
#include <vector>
std::vector<std::string> events, logs;
std::vector<uint32_t> wake_times;
uint64_t now{100};
uint32_t reply_wake_detected_ms{0}, tick_lag{0};
bool announcing{true}, reply_wake_pending{false};
int voice_assistant_phase{5};
std::string injection;
bool expired{false};
void detect(const std::string &wake_word);
void cancel();
void on_error();
uint32_t millis() { return static_cast<uint32_t>(now) - tick_lag; }
uint64_t millis_64() { return now; }
struct Switch { bool state{false}; } master_mute_switch, timer_ringing, wake_sound;
namespace media_player { enum State { MEDIA_PLAYER_STATE_ANNOUNCING }; }
struct Player { int state{media_player::MEDIA_PLAYER_STATE_ANNOUNCING}; } external_media_player;
struct VoiceAssistant {
  bool running{true};
  unsigned starts{0}, stops{0};
  std::vector<std::string> started_words;
  bool is_running() const { return running; }
  void stop() { ++stops; events.push_back("stop"); }
  void start(const std::string &word) {
    assert(!running && "reply restart must wait for idle");
    running = true;
    ++starts;
    started_words.push_back(word);
    events.push_back("start");
  }
} va;
struct Microphone {
  bool captured{false};
  void capture_reply_wake() { captured = true; events.push_back("capture"); }
  bool reply_wake_ready() const { return captured && !master_mute_switch.state && !va.running; }
  void wake_detected() { assert(!va.running); events.push_back("arm"); }
  void wake_started() { events.push_back("bound"); }
  void clear() { captured = false; events.push_back("cancel history"); }
} pre_roll_mic;

struct ScriptRun {
  struct promise_type;
  using Handle = std::coroutine_handle<promise_type>;
  struct promise_type {
    uint64_t deadline{0};
    std::function<bool()> ready;
    ScriptRun get_return_object() { return {Handle::from_promise(*this)}; }
    std::suspend_always initial_suspend() const noexcept { return {}; }
    std::suspend_always final_suspend() const noexcept { return {}; }
    void return_void() const noexcept {}
    void unhandled_exception() const { std::terminate(); }
  };
  Handle handle;
};

struct Pause {
  uint64_t duration;
  std::function<bool()> ready = {};
  bool await_ready() const { return ready && ready(); }
  void await_suspend(ScriptRun::Handle handle) {
    handle.promise().deadline = now + duration;
    handle.promise().ready = std::move(ready);
  }
  void await_resume() const {}
};

ScriptRun restart(std::string wake_word);

// A single-mode script rejects another execute until the current run ends or stops.
class SingleRestartScript {
 public:
  ~SingleRestartScript() { stop(); }
  void execute(const std::string &word) {
    if (run_) return;
    run_ = restart(word).handle;
    resume_();
  }
  void poll() {
    if (!run_) return;
    const auto &wait = run_.promise();
    if (now >= wait.deadline || (wait.ready && wait.ready())) resume_();
  }
  void stop() {
    if (resuming_) {
      // A terminal action can stop its own script. Keep its frame until it returns.
      canceled_ = true;
    } else if (run_) {
      run_.destroy();
      run_ = {};
    }
  }

 private:
  void resume_() {
    resuming_ = true;
    run_.resume();
    resuming_ = false;
    if (canceled_ || run_.done()) stop();
    canceled_ = false;
  }
  ScriptRun::Handle run_{};
  bool resuming_{false}, canceled_{false};
} assist_live_restart_reply_wake;
struct CancelScript { void execute() { cancel(); } } assist_live_cancel_reply_wake;

void set_reply_active(bool active) {
  va.running = announcing = active;
  external_media_player.state = active ? media_player::MEDIA_PLAYER_STATE_ANNOUNCING : -1;
}

void settle_reply_wait() {
  const auto detected_at = now;
  if (!injection.empty()) {
    now += 100;
    if (injection == "mute") {
      master_mute_switch.state = true;
      cancel();
    } else if (injection == "error") {
      on_error();
    } else if (injection == "timer") {
      timer_ringing.state = true;
      detect("Hey Jarvis");
    } else {
      detect(injection);
    }
  }
  now = detected_at + 300;
  if (tick_lag) tick_lag = 37;
  if (!expired) {
    set_reply_active(false);
  } else {
    now = detected_at + 500;
  }
  assist_live_restart_reply_wake.poll();
}
void log_line(const char *, const char *format, ...) {
  char buffer[160];
  va_list args;
  va_start(args, format);
  vsnprintf(buffer, sizeof(buffer), format, args);
  va_end(args);
  logs.emplace_back(buffer);
}
#define id(value) value
#define ESP_LOGI log_line
#define ESP_LOGW log_line
void cancel() { CANCEL_BODY }
ScriptRun restart(std::string wake_word) { RESTART_BODY }
void detect(const std::string &wake_word) { HANDLER_BODY }
void on_error() { ERROR_BODY }
std::string scenario;
void chime_wait() {
  const auto deadline = now + 300;
  // ESPHome 2026.11.2 runs due timers before wake dispatch in the component loop.
  // See core/application.h:735,779 and components/micro_wake_word/micro_wake_word.cpp:495-506.
  now = deadline - 1;
  assist_live_restart_reply_wake.poll();
  if (scenario.find("stop_during_chime") == 0 && std::count(events.begin(), events.end(), "chime") == 1) {
    assert(reply_wake_pending && !va.running && !announcing);
    if (scenario == "stop_during_chime_with_announcement") announcing = true;
    if (scenario == "stop_during_chime_with_timer") timer_ringing.state = true;
    detect("Stop");
  }
  if (scenario == "timer_during_chime") timer_ringing.state = true;
  if (scenario == "announcement_during_chime") {
    announcing = true;
    external_media_player.state = media_player::MEDIA_PLAYER_STATE_ANNOUNCING;
  }
  now = deadline;
  if (tick_lag) tick_lag = 73;
  assist_live_restart_reply_wake.poll();
  if (scenario == "stop_at_chime_deadline") detect("Stop");
}
int main(int argc, char **argv) {
  assert(argc == 2);
  scenario = argv[1];
  const bool split_clock = scenario.find("split_clock") == 0;
  if (split_clock) tick_lag = 13;
  if (scenario == "split_clock_wrap") now = (uint64_t{1} << 32) - 16;
  const auto detected_at = static_cast<uint32_t>(now);
  if (scenario == "chime" || scenario == "split_clock_chime" || scenario == "stop_at_chime_deadline" ||
      scenario.find("during_chime") != std::string::npos)
    wake_sound.state = true;
  if (scenario == "timer") timer_ringing.state = true;
  if (scenario == "muted") master_mute_switch.state = true;
  if (scenario == "listening") voice_assistant_phase = 2;
  if (scenario == "thinking") voice_assistant_phase = 4;
  if (scenario == "announcement") va.running = false;
  if (scenario == "timeout") expired = true;
  if (scenario == "pending_stop") injection = "Stop";
  if (scenario == "pending_wake") injection = "Hey Jarvis";
  if (scenario == "pending_mute") injection = "mute";
  if (scenario == "pending_error") injection = "error";
  if (scenario == "pending_timer") injection = "timer";
  detect(scenario == "stop" ? "Stop" : "Okay Nabu");
  assert(!events.empty() && events.front() == "wake" && wake_times.front() == detected_at && "timing first at detection");
  if (scenario == "cancel_wait_then_new_wake") {
    assert(reply_wake_pending && va.starts == 0 && "the first wake must wait for idle");
    now += 100;
    detect("Stop");
    assert(!reply_wake_pending && !pre_roll_mic.captured);
    detect("Hey Jarvis");
    now += 300;
    va.running = false;
    assist_live_restart_reply_wake.poll();
    assert(va.started_words.empty() && "the second wake must still wait for playback to end");
    set_reply_active(false);
    assist_live_restart_reply_wake.poll();
    now += 200;
    assist_live_restart_reply_wake.poll();
    assert(va.started_words == std::vector<std::string>{"Hey Jarvis"} &&
           "the canceled wait must release the script for the second wake");
    std::cout << "PASS " << scenario << '\n';
    return 0;
  }
  if (reply_wake_pending) settle_reply_wait();
  if (scenario == "stop_during_chime_then_new_reply_wake") {
    const auto first_chime_deadline = now + 300;
    assert(events.back() == "chime" && reply_wake_pending && va.started_words.empty());
    now += 100;
    detect("Stop");
    assert(!reply_wake_pending && !pre_roll_mic.captured);
    set_reply_active(true);
    detect("Hey Jarvis");

    now += 100;
    set_reply_active(false);
    assist_live_restart_reply_wake.poll();
    assert(std::count(events.begin(), events.end(), "chime") == 2 &&
           "canceling the first delay must let the second wake reach its chime");
    const auto before_old_deadline = events;
    const auto logs_before_old_deadline = logs;
    now = first_chime_deadline;
    assist_live_restart_reply_wake.poll();
    assert(events == before_old_deadline && logs == logs_before_old_deadline &&
           va.started_words.empty() && reply_wake_pending && "the canceled delay must not fire");

    now = first_chime_deadline + 200;
    assist_live_restart_reply_wake.poll();
    assert(va.started_words == std::vector<std::string>{"Hey Jarvis"} && !reply_wake_pending &&
           "only the second wake starts a replacement");
    std::cout << "PASS " << scenario << '\n';
    return 0;
  }
  if (wake_sound.state && std::count(events.begin(), events.end(), "chime") == 1)
    chime_wait();
  if (scenario == "success_then_new_reply_wake") {
    assert(va.started_words == std::vector<std::string>{"Okay Nabu"});
    const bool pending_after_first = reply_wake_pending;
    set_reply_active(true);
    detect("Hey Jarvis");
    settle_reply_wait();
    assert((va.started_words == std::vector<std::string>{"Okay Nabu", "Hey Jarvis"}) &&
           "the pending flag must not block a later reply wake");
    assert(!pending_after_first && !reply_wake_pending && "a successful restart must clear the pending flag");
    std::cout << "PASS " << scenario << '\n';
    return 0;
  }
  const bool starts = scenario == "reply" || scenario == "pending_wake" || scenario == "chime" ||
                      scenario == "stop_at_chime_deadline" || split_clock;
  assert(va.starts == unsigned(starts) && "only named reply wake starts a replacement turn");
  if (starts) {
    assert(events[1] == "capture" && events[2] == "stop");
    const auto arm = std::find(events.begin(), events.end(), "arm");
    assert(arm != events.end() && *(arm + 1) == "start" && *(arm + 2) == "bound");
    assert(std::find(logs.begin(), logs.end(), "Reply wake detection_to_idle_ms=300") != logs.end());
    assert(std::find(logs.begin(), logs.end(), wake_sound.state ?
                    "Reply wake detection_to_start_ms=600" : "Reply wake detection_to_start_ms=300") != logs.end());
  }
  if (scenario == "stop" || scenario == "listening" || scenario == "thinking")
    assert(va.stops == 1 && events.size() == 2);
  if (scenario == "timer") assert(!timer_ringing.state && va.stops == 0);
  if (scenario == "muted") assert(va.stops == 0);
  if (scenario == "timeout")
    assert(std::any_of(logs.begin(), logs.end(), [](const auto &line) { return line.find("idle wait expired") != std::string::npos; }));
  if (scenario == "pending_stop" || scenario == "pending_mute" || scenario == "pending_error")
    assert(!pre_roll_mic.captured && !reply_wake_pending);
  if (scenario == "pending_stop") assert(va.stops == 2 && "Stop still stops a running assistant");
  if (scenario == "pending_error")
    assert(va.starts == 0 && "an error during the stop wait cancels the restart");
  if (scenario == "pending_timer") {
    assert(!timer_ringing.state && "a wake word stops a timer that rings during the stop wait");
    assert(!pre_roll_mic.captured && !reply_wake_pending && va.starts == 0 && va.stops == 1 &&
           "the timer stop cancels the pending restart");
  }
  if (scenario.find("during_chime") != std::string::npos) {
    assert(!pre_roll_mic.captured && !reply_wake_pending);
    assert(va.starts == 0 && "chime races must cancel the pending restart");
  }
  if (scenario == "stop_during_chime")
    assert(va.stops == 1 && std::count(events.begin(), events.end(), "chime") == 1 &&
           "Stop cancels without starting a second chime");
  if (scenario == "stop_during_chime_with_announcement")
    assert(!announcing && "Stop still stops an announcement");
  if (scenario == "stop_during_chime_with_timer")
    assert(!timer_ringing.state && "Stop still stops a ringing timer");
  if (scenario == "stop_at_chime_deadline")
    assert(va.stops == 2 && events.back() == "stop" && !reply_wake_pending &&
           "the due chime timer starts VA before Stop reaches the stock stop action");
  std::cout << "PASS " << scenario << '\n';
}
