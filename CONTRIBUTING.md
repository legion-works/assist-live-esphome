# Contributing

This repository is archived and accepts no changes. The text below is a record.

The component is an alpha.
Discuss changes to the component boundary before implementation.
Keep each change small for review.

## Development

Install `uv`, Task, `actionlint`, and Gitleaks.
Use Python `>=3.12.0,<3.15` and a system C++20 compiler for the native tests.

The development lock is not for Intel macOS.
On that platform, the [ESPHome `2026.11.3` package](https://pypi.org/pypi/esphome/2026.11.3/json) specifies `cryptography==50.0.2`.
The [aioesphomeapi `46.25.1` package](https://pypi.org/pypi/aioesphomeapi/46.25.1/json) specifies `cryptography<49.0.0`.
On an Intel Mac, use an x86-64 Linux virtual machine or a container with Python, the compiler, and the tools listed above.

The native tests download the ArduinoJson header and the ESP Audio Libraries source archive.
The tests check the SHA-256 of each file.
Use the checked-in lock file. Run the complete check from the repository root:

```sh
uv sync --locked
task check
```

The mandatory `task check` command includes all format, lint, type, unit, license, source-only, configuration, compile, and secret checks.
The default work root is `${XDG_CACHE_HOME:-$HOME/.cache}/assist-live-esphome`.
Set `ESPHOME_WORK_DIR` to change it.
The Taskfile sets `ESPHOME_DATA_DIR` to `<work-root>/data` and `ESPHOME_BUILD_PATH` to `<work-root>/build`.

The firmware checks use CMake `3.30.2`, the recommended version in the ESP-IDF `5.5.6` tool list.
Task and CI use the ESPHome-managed CMake installation through `ESPHOME_IDF_DEFAULT_TOOLS_FORCE=required;cmake`.
The pre-compile check prints the selected executable path and version. A different version stops the check.
The compile-log check also reads the actual build's `CMakeCache.txt` and stops on a version mismatch.
The system `cmake --version` does not identify the compiler's CMake when ESPHome selects a managed copy.

Run the documentation checker on each Markdown file that you change.
Do not add build output or actual credentials to Git.
Do not flash the compile fixture or connect to a device for these checks.
Keep actual flash credentials in an external secrets directory.

## Source and licenses

Keep the stock voice, wake-word, timer, and media functions.
Use `GPL-3.0-or-later` for component source.
Record new external dependencies and their licenses in `THIRD_PARTY_NOTICES.md`.
Use synthetic test audio or audio with a permitted open license and the necessary consent.
Write documentation and comments in ASD-STE100 Simplified Technical English.

Get explicit operator approval before publication or cloud tests.
