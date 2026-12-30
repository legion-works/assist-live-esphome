# assist-live-esphome

**This repository is archived since 2026-12-30.** The project does not change, test, or repair this firmware. This also applies to security defects. Use the standard firmware of your satellite.

- The assist-live integration and server operate with the standard firmware. The server then gets no device times, and each turn record ends with the status `incomplete`. See [turn status](https://github.com/legion-works/assist-live-server/blob/main/docs/protocol.md#turn-status).
- Voice PE firmware `26.12.0` and subsequent versions can keep the words that you say immediately after the wake word. To use this function, set "Next-generation voice" to on in Home Assistant Labs. On one small home server, a Voice PE stopped its answers while this function was on. The project did not find the cause. Do a test before you use it each day.
- To remove this component from a Voice PE, install the [standard Voice PE firmware](https://esphome.github.io/home-assistant-voice-pe/).

The text below is a record of the last alpha.

**First public alpha: `0.1.0-alpha.1`.** Install from [source](#source-install-for-the-first-release). Pin `external_components` to `v0.1.0-alpha.1`. No compiled firmware is available.

The component sends authenticated device timing events through UDP or WebSocket.
It reports wake detection, a microphone-start proxy, and playback-state proxies.
See [device timing events](docs/protocol.md) for credentials, configuration, and signal limits.
The example extends the stock Home Assistant Voice Preview Edition (Voice PE) package.
The stock package keeps control of voice, wake words, timers, and the media player.

## Alpha limits

- The wake sound tests use recordings from one Voice PE in one room. These results do not apply to other devices or rooms.
- Keep the Voice PE wake sound off. See the [wake sound trade-off](docs/pre-roll.md#wake-sound-trade-off).
- Keep the experimental reply window and reply restart options off. See [Example](#example).

The project makes no measured claims about latency, pause safety, or accuracy.

## Development check

Install `uv`, Task, `actionlint`, and Gitleaks.
Native tests use a system C++20 compiler.
Run the complete check from the repository root:

```sh
uv sync --locked
task check
```

The default work root is `${XDG_CACHE_HOME:-$HOME/.cache}/assist-live-esphome`.
Set `ESPHOME_WORK_DIR` to change it.
The Taskfile sets `ESPHOME_DATA_DIR` to `<work-root>/data` and `ESPHOME_BUILD_PATH` to `<work-root>/build`.
The check includes compilation and secret checks of the source output and the repository.

The lock file and CI select ESPHome `2026.11.3`.
The development lock is not for Intel macOS.
On that platform, the upstream dependencies specify different versions of `cryptography`.
This compile check is not a hardware compatibility claim.

The first compile downloads the build tools and external dependencies.
A device or a live server connection is not necessary for the compile.

The stock Voice PE package fetches its `voice_kit` source from its moving `dev` branch before the local pin.
Thus the build is not fully reproducible or offline.

WARNING: Do not flash the compile fixture. Its credentials are fake.
Do not connect to a device for this check.

## Source install for the first release

1. Use ESPHome `2026.11.3`.
2. Download the source archive for `v0.1.0-alpha.1` from [GitHub Releases](https://github.com/legion-works/assist-live-esphome/releases). Open the archive.
3. From `examples/`, copy `voice-pe.yaml` and the `wake-word*.yaml` files to your ESPHome configuration directory.
4. In `voice-pe.yaml`, replace only the local `assist_live` entry in `external_components` with the entry below.
   Keep the `voice_kit` entry.
5. Make sure that `ref` is the same release tag that you used for the source archive.
6. Set the values in your external `secrets.yaml`. See [Example credentials](#example-credentials).
7. Run `esphome compile voice-pe.yaml` in your ESPHome configuration directory.

```yaml
  - source:
      type: git
      url: https://github.com/legion-works/assist-live-esphome
      ref: v0.1.0-alpha.1
    components: [assist_live]
    refresh: never
```

For optional microphone history, also copy `voice-pe-pre-roll.yaml` and `pre-roll.yaml` to that directory.
For this option, run `esphome compile voice-pe-pre-roll.yaml`.
Keep `buffer_feedback` off with stock ESPHome `2026.11.3`.
The release contains source only. ESPHome builds the firmware locally.

## Example

Use [examples/voice-pe.yaml](examples/voice-pe.yaml) as a source template.
The example in the repository uses its local `components/` directory for development.

Keep actual flash credentials in an external secrets directory.
Copy the example to that directory. Change its local component path to your source checkout.
Keep the `wake-word*.yaml` fragments together, or point the wake include to the source checkout.

### Example credentials

Put the actual `secrets.yaml` adjacent to that copy, not in this repository.
Set `wifi_ssid` and `wifi_password` for the Voice PE.

Set `assist_live_device`, `assist_live_hmac_key`, and `assist_live_server` in the external secrets file.
The example uses them as the anonymous device identifier, 32-byte hexadecimal HMAC key, and server address.
It selects UDP timing events. No transport selection result is available.

Keep **Wake sound** off on the Voice PE. Use the LED ring as the listening signal.
If you use the chime, wait for it to end before you speak. More commands can give incorrect transcripts.
See the [wake sound trade-off](docs/pre-roll.md#wake-sound-trade-off) for test results.

The optional [microphone history](docs/pre-roll.md) keeps audio from before wake detection for wake-word turns with the wake sound off.
Its lookback defaults to 200 ms. The base example keeps it off.
Use [examples/voice-pe-pre-roll.yaml](examples/voice-pe-pre-roll.yaml) for the history option and [device diagnostics](docs/diagnostics.md).
The diagnostics report completed-turn measurements and timing-sender counters through optional Home Assistant entities.

The experimental `assist_live_reply_window` and `assist_live_reply_restart` options are each `'false'` by default, also with pre-roll.
Keep them off until device tests give satisfactory results. Enable them independently.
With the window on, replies and announcements use the stock Very sensitive cutoffs.
Announcements include timer rings and device sounds.
The current sensitivity applies again 2000 ms after playback ends, with checks at 25 ms intervals.

With restart on, a named wake word during the VA reply phase can restart a turn if an announcement is playing.
VA must stop and the announcement must end. The wait for the two has a 500 ms limit.

If the handler gets a `Stop` detection during that wait or the 300 ms interval for the wake sound, it cancels the restart.
The stock Voice PE package turns on the `Stop` model only 1 s after an announcement starts and turns it off when announcements end.
Thus the `Stop` model usually does not find a spoken `Stop` during this wait or the wake sound.
The restart then continues.
`Stop` cannot start a new turn in these cases. It can stop VA, an announcement, or a ringing timer.
A wake word that stops a ringing timer during the wait also cancels the restart.

See [the wake policy](ARCHITECTURE.md#reply-wake-window) for limits and logs.

## Documentation

- [Architecture](ARCHITECTURE.md)
- [Repository structure](STRUCTURE.md)
- [Development rules](CONTRIBUTING.md)
- [Verification record](docs/verification.md)
- [Vulnerability reports](SECURITY.md)
- [Third-party notices](THIRD_PARTY_NOTICES.md)

## License

The component source uses `GPL-3.0-or-later`.
The GNU General Public License version 3 or a subsequent version applies.
See [LICENSE](LICENSE) for the full version 3 text.
This repository supplies source only. It does not supply compiled firmware.
Before you supply compiled firmware, get a different license review.

A Legion Works project.
