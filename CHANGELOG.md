# Changelog

## 0.1.0-alpha.1 (2026-12-06)


### Features

* add an optional pre-roll microphone for words directly after the wake word ([532747d](https://github.com/legion-works/assist-live-esphome/commit/532747d31b35532dc60d3e393fb0b30d9bd8b7bc))
* add authenticated device timing events to the firmware component ([0966789](https://github.com/legion-works/assist-live-esphome/commit/096678966187e10b91e3b5c4fec5cce8d9652f68))
* add optional diagnostic entities for pre-roll and the timing sender ([d931dac](https://github.com/legion-works/assist-live-esphome/commit/d931dac60175737749a5ac574ef8ac6976a9d3f5))
* add the device transport probe firmware and staging tool ([f34b27f](https://github.com/legion-works/assist-live-esphome/commit/f34b27f2cb2131b527c8aa84fd041584dc84cc64))
* optional wake sound hold that mutes only the chime ([ae27887](https://github.com/legion-works/assist-live-esphome/commit/ae2788701cbb5f636239b56776ab0b4b9e3f83b6))
* pace pre-roll replay on voice assistant buffer space when available ([f02e244](https://github.com/legion-works/assist-live-esphome/commit/f02e244672684e9ccb5df147102ac5140843c576))
* **pre-roll:** use the measured 200 ms history default ([5cdbd38](https://github.com/legion-works/assist-live-esphome/commit/5cdbd38757e4a0ff774a953e601dbdc421f1d1dd))
* shift the wake sound mute by the microphone path delay ([437519b](https://github.com/legion-works/assist-live-esphome/commit/437519b29e6a3b9c129eb5249afcdd4afc300904))
* **wake:** start a new turn on a wake word during a reply ([113a3c1](https://github.com/legion-works/assist-live-esphome/commit/113a3c19636dca0c11c083761b5238439c460e84))
* **wake:** use the most sensitive wake cutoff while a reply plays ([2b7c3b8](https://github.com/legion-works/assist-live-esphome/commit/2b7c3b8599ad0df35be9acd83efd71684aef4d39))


### Bug Fixes

* charge compressed input and global PAX copies to the release check budget ([c080fa6](https://github.com/legion-works/assist-live-esphome/commit/c080fa6a678fac1830dde6e75630b42160149136))
* check the factory image layout per chip and the ESPHome version of the build ([42fb22d](https://github.com/legion-works/assist-live-esphome/commit/42fb22d6d0078ffefb39ea696126c1d41a76c90f))
* confirm WebSocket delivery, handle close codes, and clean up on shutdown ([ffec233](https://github.com/legion-works/assist-live-esphome/commit/ffec23387c2af575dacb8d261907ab87a58b4751))
* consume a pending Stop without a new turn and report the real gate and audio path ([a7a11b3](https://github.com/legion-works/assist-live-esphome/commit/a7a11b302e78db42eab980286499d506c056640c))
* end the fallback command stream on disconnect and protect probe outputs ([67ac379](https://github.com/legion-works/assist-live-esphome/commit/67ac37953a995eff70fa7abe4f7839af67a951be))
* examine dual-format archives both ways and bound archive headers in the release check ([c19afa7](https://github.com/legion-works/assist-live-esphome/commit/c19afa740a4f81681f9438aaa585f329ae0099e3))
* harden firmware event secrets, retries, and data checks ([98c7385](https://github.com/legion-works/assist-live-esphome/commit/98c73858d0a9594ed9b96a53a36249f3befc972f))
* harden the device probe and firmware checks before the first flash ([92b4457](https://github.com/legion-works/assist-live-esphome/commit/92b4457804c2eb3e81ea7bc5b4824b18adae04c1))
* mute the wake sound without holding the microphone stream ([4680eb3](https://github.com/legion-works/assist-live-esphome/commit/4680eb31e006e642bc701a015691d7b1a3d77757))
* **pre_roll:** keep the voice assistant working without the history buffer ([11ff854](https://github.com/legion-works/assist-live-esphome/commit/11ff854949a30e9c8fc2793fabcd24142de7dfb9))
* **pre_roll:** start the reply restart turn without the history buffer ([eb4cdee](https://github.com/legion-works/assist-live-esphome/commit/eb4cdee6e230e8be8fbc4351a9e39b0fdc21a4f2))
* **pre-roll:** align the member default and the recorded first-word limit ([de80a1f](https://github.com/legion-works/assist-live-esphome/commit/de80a1fcb709e47c58672a5b511d36e5bb731a4d))
* probe archives with separate streams on Python 3.12 ([e4ef10f](https://github.com/legion-works/assist-live-esphome/commit/e4ef10ff52f05d239c949d63e9041575afd64046))
* publish diagnostic counters only when their value changes ([13b5512](https://github.com/legion-works/assist-live-esphome/commit/13b551239d2f3b5f448a16a90f5dbaf439dc6569))
* record the listening gate and direct audio in no-buffer turn diagnostics ([5a6061a](https://github.com/legion-works/assist-live-esphome/commit/5a6061a90d0efbb1e0531ee80f773e070a97d591))
* record the wake-word detection time before the wake sound ([843eade](https://github.com/legion-works/assist-live-esphome/commit/843eade7fc89797e599f80891d2eb5ab49555c38))
* refuse aliased probe reports, keep secret text out of probe errors, and bound release checks ([925f7a0](https://github.com/legion-works/assist-live-esphome/commit/925f7a0e72bf345ead79d07eb4cff4bbe94a8a5c))
* remove the muted-path allocation and limit the pre-roll arm window ([8fb1f53](https://github.com/legion-works/assist-live-esphome/commit/8fb1f531f5da1634471e937650d7192ca8c3caa5))
* reset pre-roll state on every voice turn ([9e8146e](https://github.com/legion-works/assist-live-esphome/commit/9e8146e955c39459bac382295f5a23a0da043dfe))
* **wake:** close the reply window reliably and keep both options off by default ([2015f00](https://github.com/legion-works/assist-live-esphome/commit/2015f002b837865e4101ac433e906ba3540f2504))

## Changelog

## Unreleased

- Add the source-only `assist_live` component. It sends authenticated timing events to the server with UDP or a WebSocket.
- Add an example and compile fixture that extend the stock Voice PE package.
- Add the source-only boundary test and bootstrap checker.
- Add optional microphone history for wake-word turns with the wake sound off. The lookback defaults to 200 ms.
- Clear microphone history at each voice-turn boundary, also when the stock microphone sources stay enabled.
- Keep live audio and reply restart available without history if the history allocation or PCM format check is unsatisfactory. Mute continues to send 0 samples.
- Add optional Home Assistant diagnostic entities for completed turns and the timing sender. Publish counters only when their values change.
- Add optional replay pacing from public voice-assistant buffer space. An ESPHome version or component override that supplies the interface is necessary.
- Record wake detection before the wake sound. Include the length of history sent in the authenticated microphone timing event.
- Add reply-window and reply-restart options. Each is off by default. The window uses Very sensitive cutoffs through playback and for 2000 ms after playback ends.
- With reply restart on, a named wake during a voice-assistant reply stops playback and starts a new wake turn after the stop. The wait has a 500 ms limit.
- Keep available microphone history through reply stop and restart. Stop, mute, error, disconnect, and a wake that stops a ringing timer cancel a pending restart.
