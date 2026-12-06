# Optional microphone history

The project is experimental and has no release.
The default example has no microphone history.
Keep this option off until a device test gives satisfactory results.

## Configuration

`examples/voice-pe-pre-roll.yaml` adds `examples/pre-roll.yaml` to the default example.
`tests/probes/pre-roll.yaml` supplies the same option for a device test with external secrets.
It does not change the transport probe protocol.
Keep the include paths and the local component path correct in an external copy.
Do not flash the compile fixture or use its fake credentials on a device.

```yaml
assist_live:
  pre_roll:
    id: pre_roll_mic
    microphone: i2s_mics
    length_ms: 200
    wake_sound: wake_sound
    buffer_feedback: false
```

`microphone` identifies the physical source: 16 kHz, 32-bit stereo PCM.
`wake_sound` identifies the stock wake-sound switch. This ID is mandatory.
`length_ms` must be an integer from 1 through 1000.
The default configuration has no `pre_roll` section.

The default `length_ms` is 200 ms. A device test measured this value with one speaker.
With 200 ms, 13 of 13 wake-word turns kept the first command word and had no words from the end of the wake word.
With 450 ms, the end of the wake word became more words at the start of the transcript.
Other speakers can make a different value necessary.

`buffer_feedback` defaults to `false` and keeps the time-based replay estimate.
Set it to `true` only with an ESPHome version that supplies `VoiceAssistant::get_microphone_buffer_free()`.
An `external_components` override of `voice_assistant` can also supply this public interface.
Stock ESPHome 2026.11.2 does not supply it.
The option adds `USE_VOICE_ASSISTANT_MICROPHONE_BUFFER_STATE` to enable the interface.

The pinned Python configuration interface cannot find this C++ getter.
Without the getter, C++ compilation stops with a missing-member error for `get_microphone_buffer_free`.

The component sets the `voice_assistant.microphone` ID values during `FINAL_VALIDATE_SCHEMA`.
The stock two-source configuration is mandatory: physical `channels` 0 and 1, 16-bit output, and `gain_factor` 1.
The source count, source IDs, `channels`, and `gain_factor` must stay unchanged.
A change stops configuration with a named error.
`micro_wake_word`, its stop model, and other microphone users stay on the physical microphone.

The stock anonymous mute `actions` continue to select the physical microphone.
The virtual microphone is a public C++ `microphone::Microphone` subclass.
Its ID is not a candidate for automatic microphone selection.
Only the component connects VA to that ID.

The public ESPHome 2026.11.2 `FINAL_VALIDATE_SCHEMA` context supplies the configuration.
The examined core validators do not change microphone IDs.
After an ESPHome upgrade, the resolved-config and generated-code checks must give satisfactory results before use.

## Turn selection

The overlay keeps the stock mute, timer, Stop, standalone announcement, and wake-sound decisions.
A `Stop` detection while a reply restart waits, also during the wake sound, cancels the restart. The stock `Stop` model is usually off at that time (see the README), so this applies only when the model is on. It does not go to the start step for `IDLE`, so it does not start a turn. It keeps the applicable stock stops: it stops a ringing timer, the voice assistant, and an announcement.
The reply-window and reply-restart substitutions each default to `'false'`, also in this overlay.
Keep them off until device tests give satisfactory results.

Only with `assist_live_reply_restart: 'true'` does a named wake during VA reply playback change from stop-only to stop and restart.
It puts the timing `action` first, before the wake sound and its 300 ms interval.
It adds an arm call immediately before `voice_assistant.start`, after that interval.
One call immediately after that start connects the arm to the wake request.
The `then:` mapping replaces the stock list.

A resolved-config test checks the reply-only branch and pending-request guards before it removes those documented changes.
It then removes the two arm calls and the timing `action`, and compares the complete stock handlers.

A button, follow-up, or announcement does not arm history.
By default, the wake-sound switch must be off at the arm and at the replay gate.
See [Wake sound trade-off](#wake-sound-trade-off) before you use history with the wake sound on.

The post-start call checks public VA `is_running()` after the synchronous wake request.
The pre-start call accepts an arm only while VA is in `IDLE`.
Thus, a wake handler after a sound interval cannot arm an active button request.
An arm without that paired call cannot give history to a button start.
If VA does not start, the component clears the arm and its PCM.

The replay gate is `on_listening`, the public STT-start signal after the HA handshake.
The component holds all frames from the arm until this gate, also with microphone sources that stay enabled.
The two VA rings have empty buffers before this signal.
The component sends no historical frame to VA before this gate.

For a wake without wake sound mute, the detection-to-gate interval has a 1000 ms limit.
At 1001 ms or more, the component clears PCM and gives the turn no history.
It discards new PCM until the gate or turn end.
The log field `arm_to_start_ms` gives detection-to-gate time, not detection-to-microphone-start time.
`arm_expired` identifies an interval above the limit.

Mute clears the PCM queue and the arm. The component keeps no new history while mute is active.
Unmute cannot use previous history.
Stop, error, disconnect, and shutdown clear the queue.

## Wake sound

### Wake sound trade-off

The recommended setup keeps **Wake sound** off. Use the LED ring as the listening signal.
If you use the chime, wait for it to end before you speak. More commands can give incorrect transcripts.

The Voice PE microphone receives the chime. Most of its energy is at 790–940 Hz, in the voice frequency range.
The Voice PE audio processor does not remove it.
In offline tests without the chime, the transcript was the same as the command text for 98.0 % of commands.
With the chime in the audio, the result was 75.5 % when the user spoke about 0.4 s after it ended.
When the user spoke during the chime, the result was 48–61 %.

With the wake sound on, stock ESPHome waits 300 ms, then starts to listen without microphone history.
The chime fills the first part of the recording. Four of six commands did not give a satisfactory result in the stock device test.
See the [verification record](verification.md#wake-sound-and-voice-recognition-2026-12-06) for the test method and other results.

### Wake sound mute (not recommended)

The `wake_sound_mute` option and `wake_sound_mute_delay_ms` stay available.
The interval from the playback report to the chime in the microphone stream changed between builds. It was approximately 130–290 ms.
The mute sets samples to `0`. This also removes words that the user speaks during the chime.

The wake sound mute option is off by default. To enable it with the stock Voice PE overlay, add:

```yaml
assist_live:
  pre_roll:
    wake_sound_mute: true
    wake_sound_mute_delay_ms: 300
    buffer_feedback: true
    announcement_speaker: announcement_resampling_speaker
    announcement_player: external_media_player
```

Set `announcement_speaker`, `announcement_player`, and `buffer_feedback: true` when `wake_sound_mute` is `true`.
See [Configuration](#configuration) for the necessary ESPHome microphone-buffer interface.
When the wake-sound switch is on, the wake handler starts to monitor playback and requests the stock sound.
It starts VA without the 300 ms wait. Button starts and reply restarts do not change.
If the mute buffer is not available, the handler uses the stock 300 ms wait.

Audio flows after the replay gate, also when the speaker plays the wake sound.
The component does not wait for the sound to end. The server ends input after 600 ms without audio.

While the component monitors the chime, the minimum sample age for output is `max(0, 80 ms − configured interval)`.
This rule is correct only if the speaker reports playback in 60 ms or less.
When monitoring ends, the rule adds no wait. The usual replay pacing and capture intervals continue.

The microphone stream can receive the sound after the speaker reports it.
`wake_sound_mute_delay_ms` moves the mute interval to correct for this difference.
Use an integer from 0 to 1000 ms. The default is 300 ms. Use 0 for the unshifted interval.
The component adds this value to the speaker start and end times.
It sets each PCM sample to `0` from 20 ms before the adjusted start to 120 ms after the adjusted end.

Speaker callbacks give the playback times. Only the first announcement after the arm counts.
The most recent playback report gives the end of the mute interval.
If the player stays in `ANNOUNCING` but playback stops, the end of the mute interval does not change.
Monitoring ends when the player stops `ANNOUNCING` and there is no callback for 60 ms.
The component sends all other samples without change. `buffer_feedback` is necessary for catch-up.

The component ignores speaker callbacks before the first `ANNOUNCING` state.
Callbacks do not identify the sound. A previous announcement can give a callback after this state starts.
In this case, the mute interval can start before the wake sound.

The first speaker callback and entry to `ANNOUNCING` must occur in less than 1000 ms after the arm.
If one does not occur, the component logs `chime_not_heard` and does not mute the sound interval.

At 1500 ms after arm, the component stops monitoring the chime. If this limit ends monitoring, the component logs one warning.
It cannot classify samples that have no capture timestamp. These samples stay unchanged.
Privacy mute, Stop, and a canceled turn or VA error clear the mute state and the queue.

The queue has room for the lookback and 1516 ms of new audio if the replay gate is late.
If the replay gate is late and the queue is full, the queue keeps the lookback.
It discards the oldest audio after the mute interval first. The `overflows` and `dropped_ms` records count discarded audio.
The queue stores one capture timestamp for each unit of input. It calculates sample times from that timestamp.

The debug log reports `arm_to_chime_start_ms`, `chime_length_ms`, and `wake_sound_mute_delay_ms`.
`max_lag_ms` gives the largest sample age when the component supplies audio after the replay gate.
This value includes lookback samples. `max_gap_ms` gives the longest time without audio after the replay gate.
It includes the time from the gate to the first audio output and the times between successive outputs.
It also reports `chime_not_heard` and `muted_ms`. `muted_ms` measures PCM that the wake sound mute sets to `0`.

#### Measure the microphone time offset

1. Set `wake_sound_mute_delay_ms` to 0. Record the STT input. Do not speak after the wake word.
2. Find the start of the exact-zero interval in the recording. Find the start of the chime in the same recording.
3. Measure the time between these two starts in milliseconds. Subtract the 20 ms margin at the start.
4. Do the measurement again to check the result. Set `wake_sound_mute_delay_ms` to this result.
5. With the new value, check that the recording has no chime. Check that voice before and after the mute interval stays clear.

## Reply stop and restart

This path uses `assist_live_reply_restart: 'true'`. It is off by default. Enable it independently of `assist_live_reply_window`.
The detector usually reports no wake word in the middle of a reply in the current device checks.
With 2 s or more of reply left, it accepted 0 of 4 cases.
The cutoff window, when enabled, also includes timer rings and device sounds because they use announcement playback.

A named wake during a VA reply captures the lookback at the detection time, before it stops the reply.
The physical wake detector keeps the shared microphone active while VA stops.
The component appends new frames to the same ring during this interval.
The requested microphone stop keeps only this pending reply capture. Other stop operations clear the queue as before.

After VA and the announcement stop, the usual arm immediately before `voice_assistant.start` uses that capture without a second history selection.
The post-start call connects it to the new wake turn.
Thus, the turn keeps the initial detection time, the lookback, and the bridge across stop and start.
The turn has no duplicate frame at detection or start.
The replay gate, 1000 ms detection-to-gate limit, 1000 ms total history limit, and oldest-end removal counters stay unchanged.

The reply-stop wait has a 500 ms limit. A timeout logs the failure and cancels the request without a start.
Stop, mute, or a VA error during the wait also cancels the request and clears its history.
A wake word during the wait stops a ringing timer and cancels the request.

With the wake sound on, the turn gets no history. Thus the 1000 ms detection-to-start limit does not apply to the check after the chime.
A second named wake during the wait does not make one more request.
The logs give `detection_to_idle_ms` and `detection_to_start_ms` for each restart.
The `pre_roll_ms` value counts only history actually sent, after the oldest-end removal.

The post-chime check also prevents a start if a timer or a new announcement becomes active during the chime.

Native tests use a 300 ms stop interval and numbered stereo frames.
They check the initial detection time, no missing or duplicate frames, the two boundary points, and counted oldest-end removal at the total limit.
These tests do not measure capture continuity on the device.

The I2S task calls the capture callback, and the main loop calls the turn hooks. All of them use one mutex.
A native test runs the capture callback in a second task while the main task runs the turn hooks.
A ThreadSanitizer build of this test must give no data race. The test also checks that the left and right outputs stay aligned and that the frames stay in order.

Design source: [assist-live `docs/design.md`, Satellite pre-roll, Wake word during a reply](https://github.com/legion-works/assist-live/blob/main/docs/design.md#satellite-pre-roll).

## Logical turn boundaries

The pinned VA can finish a response without stopping its microphone sources.
An enabled stock source does not call the virtual microphone start again.
Thus, microphone start and stop alone cannot identify all turns.
Logical turn state does not change the count of enabled sources.
It does not change stock source state or start/stop pairing.

`on_stt_end` finishes the logical turn and logs one summary.
`on_end`, the public `IDLE` state, and an actual microphone stop are idempotent fallbacks.
Finish clears replay, the arm, PCM, queue measurements, and pass-through state for that turn.
The completed `pre_roll_ms` value stays available until the next logical turn.
An unarmed `on_start` sets this value to 0 before the timing event.

Between turns, the component keeps only bounded rolling history and forwards current frames directly to enabled sources.
It does not keep queued live audio through a response or `IDLE` interval.
A new wake can arm while a previous stock `on_end` list waits in an error phase.
That previous list cannot finish a newer active turn or change its timing event.
The added `actions` follow the unchanged stock `actions`.

## Audio order and limits

Wake detection holds the start index of the recent stereo history.
New frames append after that index, through VA microphone start and the HA handshake.
The two signals use one frame index and one queue.
History ends at the replay-gate index. Live audio starts at the next index.
No sample is missing or duplicated at that boundary when the queue does not overflow.

The configured interval is before detection.
The detection-to-gate bridge also counts as history.
Total history has a 1000 ms maximum, with that bridge.
If necessary, the replay gate removes the oldest frames and counts `trimmed_ms`.
With wake sound mute, the component keeps those frames and counts at most 1000 ms as history.
The newest history stays continuous with live audio.

Public wake detection supplies no acoustic word-end timestamp.
Device calibration must select an interval that starts near the acoustic wake-word end.
An interval that is too long can send the wake-word tail to STT.
History stays in RAM. It does not go to flash or an `idle` network stream.

## Pacing and overflow

The public `on_listening` signal enables replay after HA starts STT.
Replay sends a maximum of 16 ms of stereo frames for each operation, at a maximum rate of 2x.
The public API connection must report write readiness.
With `buffer_feedback: false`, the component also limits the estimated increase in backlog to 256 ms:

```text
frames handed to VA <= 16 * (elapsed_ms_since_replay_start + 256)
```

The formula uses only 1x VA drain, the rate necessary for live audio.
The stock rings each hold 512 ms. The estimated increase in backlog is 256 ms or less.
With history above 256 ms, this limit can keep some live audio in the component queue until turn end.
When the queue becomes empty, live callbacks go directly to VA, as in the stock path.

With `buffer_feedback: true`, the main loop reads the minimum free bytes across the configured VA microphone rings.
It reads this value one time for each admission decision, not from the audio callback.
Each VA buffer holds 16-bit samples at 16 kHz.
The component sends an audio unit only with 8192 free bytes plus the bytes for that unit in each buffer.
Thus, each ring keeps a minimum of 256 ms of free space after admission.
The 2x rate limit and API connection-readiness check stay unchanged.

The component does not use elapsed-time credit with this option.
With fast VA drain, replay gets to pass-through near one history interval after the gate.
This is a native model result, not a measured device result.

The queue holds the configured interval plus 1000 ms by default.
A long stall drops the oldest full 16 ms units and increments the overflow and dropped-frame counters.
Dropped history does not contribute to `pre_roll_ms`.
A satisfactory device test must have 0 queue overflows and 0 dropped frames.

Stock ESPHome 2026.11.2 has no public interface for VA ring occupancy.
The fallback estimate is not proof that a stock ring cannot overflow during a network stall.
The opt-in public interface supplies free space, not a record of each audio-consumption operation.
The component does not access `protected` VA members.

## Events, logs, and RAM

`mic_open.data.pre_roll_ms` is an integer in the HMAC-signed event data.
It gives the length of historical audio actually handed to VA, from 0 through 1000 ms.
A turn without history gives 0. The proxy timestamp continues to identify `voice_assistant.on_start`.
For a history turn, the component sends the event after history replay ends, or when the turn stops.
Thus, dropped history does not count in the event value.

Debug logs give device monotonic times for wake detection and the replay gate.
Each finished turn logs `history_samples`, `live_samples`, `overflow_count`, `dropped_ms`, and `trimmed_ms`.
The sample counts refer to frames for each signal, not the sum of the two signals.
Logs contain no PCM content.

ESPHome discards API log messages when the write buffer is full.
ESPHome does not retry these messages.
Missing logs alone are not proof that a turn had no history.

The log gives queue time intervals at three points:

- First live handoff.
- History end.
- Turn end.

The first two values are `-1` before these points.
If `passthrough_reached` is 1, live callbacks went directly to VA.
Measure these intervals in the device test, especially with history above 256 ms.

At 16 kHz, 32-bit stereo, one second of history costs 128000 PCM bytes.
With the wake sound mute option off, the one-second queue margin makes the maximum queue allocation 256000 bytes.
With the option off, the 200 ms setting uses 153600 PCM bytes.
The ESPHome `RAMAllocator` prefers PSRAM and falls back to internal RAM.
There is also a 2048-byte output-vector reserve, a 2048-byte loop stack buffer, and small state objects.

Setup also makes a 2048-byte `silence_` buffer.
Muted callbacks use it in units of at most 256 stereo frames.
The adapter makes no new heap allocation in a muted callback.
The component does not replace or borrow the stock VA or wake-word buffers.

If the component cannot get memory for the queue, it logs one warning and does not stop VA.
The same occurs if the physical microphone does not supply 16 kHz, 32-bit stereo PCM.
The component then starts and stops the physical microphone for VA and sends its audio directly, with no history.

Privacy mute continues to send samples with the value 0. Each turn reports `pre_roll_ms` 0.
Set `assist_live_reply_restart: 'true'` to let a named wake word restart a reply without history.
A missing history buffer does not enable this option.
The component counts the starts without history and gives the count in its configuration log.

## Device test

The native tests use numbered synthetic stereo frames, not recorded voice.
A device test must measure command coverage, time intervals, memory, and native-function behavior.
Use approved synthetic or licensed audio for continuous wake-and-command trials.
Measure acoustic wake end independently of the detection log.
Check the two HA signal selections and the history-to-live boundary.

Test wake sound on and off, mute, button starts, follow-ups, announcements, timer stop, and the stop word.
Test slow API connections, stalled connections, and connections after a stall.
Test button starts during wake processing and cancellation before microphone start.
Examine `arm_to_start_ms` and `arm_expired`, with wake sound on and off.
Reject a usual run with dropped frames, queue overflow, missing command onset, or a changed stock function.
The native and compile gates do not include a device test.

## Sources

- [Stock wake handler](https://github.com/esphome/home-assistant-voice-pe/blob/2644f4c794271d735d182ca7ebf899ed46164f4e/home-assistant-voice.yaml#L1739-L1780): the usual branch starts VA after the mute, timer, stop, and announcement decisions.
- [VA microphone enable](https://github.com/esphome/esphome/blob/c407b715e5d1e75bab42e78cecb0e46e2b54ab8f/esphome/components/voice_assistant/voice_assistant.cpp#L328-L350): the loop starts microphone sources in `START_MICROPHONE`.
- [Public STT signal](https://github.com/esphome/esphome/blob/c407b715e5d1e75bab42e78cecb0e46e2b54ab8f/esphome/components/voice_assistant/voice_assistant.cpp#L862-L865): STT start calls `on_listening`.
- [Configuration validation](https://github.com/esphome/esphome/blob/c407b715e5d1e75bab42e78cecb0e46e2b54ab8f/esphome/config.py#L1230-L1242): the public context holds the validated result object.
- [Code generation](https://github.com/esphome/esphome/blob/c407b715e5d1e75bab42e78cecb0e46e2b54ab8f/esphome/__main__.py#L812-L823): `to_code` receives sections from `CORE.config`.
- [Public start request](https://github.com/esphome/esphome/blob/c407b715e5d1e75bab42e78cecb0e46e2b54ab8f/esphome/components/voice_assistant/voice_assistant.cpp#L726-L738): `request_start` supplies no start-origin token.
- [Public active state](https://github.com/esphome/esphome/blob/c407b715e5d1e75bab42e78cecb0e46e2b54ab8f/esphome/components/voice_assistant/voice_assistant.h#L182): `is_running` includes microphone-start and microphone-stop states.
- [Default loop interval](https://github.com/esphome/esphome/blob/c407b715e5d1e75bab42e78cecb0e46e2b54ab8f/esphome/core/application.h#L529): the nominal interval is 16 ms.
- [Stock source pairing](https://github.com/esphome/esphome/blob/c407b715e5d1e75bab42e78cecb0e46e2b54ab8f/esphome/components/microphone/microphone_source.cpp#L24-L37): an enabled source does not forward the next start.
- [Ring allocation and clearing](https://github.com/esphome/esphome/blob/c407b715e5d1e75bab42e78cecb0e46e2b54ab8f/esphome/components/voice_assistant/voice_assistant.cpp#L135-L188): VA makes the two rings before the start request to HA.
- [Audio callbacks](https://github.com/esphome/esphome/blob/c407b715e5d1e75bab42e78cecb0e46e2b54ab8f/esphome/components/voice_assistant/voice_assistant.cpp#L46-L63): each source writes only to its live ring.
- [Response end](https://github.com/esphome/esphome/blob/c407b715e5d1e75bab42e78cecb0e46e2b54ab8f/esphome/components/voice_assistant/voice_assistant.cpp#L534-L555): VA waits while its announcement plays. If playback did not start before the timeout, VA goes to `IDLE` without a follow-up turn.
- [Run-end selection](https://github.com/esphome/esphome/blob/c407b715e5d1e75bab42e78cecb0e46e2b54ab8f/esphome/components/voice_assistant/voice_assistant.cpp#L983-L997): with no pending TTS response, VA waits for the microphone to stop before it goes to `IDLE`.
- [API log writes](https://github.com/esphome/esphome/blob/c407b715e5d1e75bab42e78cecb0e46e2b54ab8f/esphome/components/api/api_server.cpp#L775-L785): if the API cannot send a log message, it does not try again.
