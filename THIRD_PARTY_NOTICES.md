# Third-party notices

## ESPHome

ESPHome is the external build framework. This repository does not copy its source.
Its Python code and other non-runtime parts use the MIT license.
Its C++ runtime uses the GNU General Public License version 3.

Source: <https://github.com/esphome/esphome/tree/3f5bf1bbae1b1ec51d5e010e6eff7590f5911dee>

License: <https://github.com/esphome/esphome/blob/3f5bf1bbae1b1ec51d5e010e6eff7590f5911dee/LICENSE>

## Home Assistant Voice PE package

The example and fixture use the official package URL. This repository does not copy the package or its assets.
The upstream license uses MIT for non-runtime files and GPL version 3 for runtime files.
The package downloads stock sounds, wake-word models, and voice-kit firmware during a build.
No such asset is part of this source repository.
Before you supply firmware, review all downloaded assets and their source and license obligations.

Source: <https://github.com/esphome/home-assistant-voice-pe/tree/2644f4c794271d735d182ca7ebf899ed46164f4e>

License: <https://github.com/esphome/home-assistant-voice-pe/blob/2644f4c794271d735d182ca7ebf899ed46164f4e/LICENSE>

## Development dependencies

`pytest` uses the MIT license. It is a test tool, not firmware code.
`uv.lock` records the external Python dependency versions.
This repository does not vendor those packages.

## Native JSON tests

The native tests download the ArduinoJson `7.4.3` header and check its SHA-256.
The header stays in a temporary directory, not this repository.
ArduinoJson uses the MIT license. The firmware uses the same version through ESPHome.

Source: <https://github.com/bblanchon/ArduinoJson/releases/tag/v7.4.3>

## Native microphone tests

The microphone tests use PCM conversion from ESP Audio Libraries `4.1.0`.
The tests download the source archive, check its SHA-256, and build the conversion code in a temporary directory.
ESPHome uses the same library in firmware. The C++ code uses GPL version 3.

Source: <https://github.com/esphome-libs/esp-audio-libs/tree/e06373fa41529064cb852e2312a32a8148ddaaac>

License: <https://github.com/esphome-libs/esp-audio-libs/blob/e06373fa41529064cb852e2312a32a8148ddaaac/LICENSE>
