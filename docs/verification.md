# Verification record

## Dependency sources

Record date: `2026-10-24`.

The ESPHome `2026.10.0` PyPI metadata gives `info.requires_python` as `<3.15,>=3.12.0`.
`pyproject.toml` uses that range and pins `esphome==2026.10.0` in the development group.

`pytest` is the other development dependency. `uv.lock` records locked versions.

Source: <https://pypi.org/pypi/esphome/2026.10.0/json>

The official Voice PE repository uses the `dev` branch and supplies `home-assistant-voice.yaml`.
Tag `26.9.0` resolves to commit `2644f4c794271d735d182ca7ebf899ed46164f4e`.
That package declares `min_version: 2026.6.0`, below the pinned compiler version.
The compile gate must give a satisfactory result before this record can show a correct build.
This is not a general compatibility guarantee.

Source: <https://github.com/esphome/home-assistant-voice-pe/blob/2644f4c794271d735d182ca7ebf899ed46164f4e/home-assistant-voice.yaml>

The package URL uses a full commit and `refresh: never`.
The local configuration adds a last `voice_kit` source at that same commit.
ESPHome installs external component sources in order. The last source supplies the component code.
The stock package fetches its internal `dev` source before that last pin.

The sound substitutions use the same commit, not the upstream `dev` URLs.
Stock wake-word release URLs and compiler-supplied models stay unchanged.
Those upstream downloads limit a fully offline or bit-for-bit build.

The user example uses local source at `../components`, not an unpublished GitHub component.
The compile fixture uses `../../components`.
The token and server secrets flow only into substitutions with no consumer, not component code.
No live connection or device is necessary for compilation.

Network access to `github.com` and `raw.githubusercontent.com` is necessary for compilation.
CI variants with new template keys must update the exact-set checker and the YAML in the same change.

## Source-only boundary

Date: `2026-10-24`.

Command:

```sh
cd "$WORKSPACE/assist-live-esphome"
uv run --no-project --with pytest pytest tests/test_package.py -q
```

Result before project metadata or component source:

```text
E       AssertionError: assert False
tests/test_package.py:4: AssertionError
1 failed in 0.01s
```

The missing file was `components/assist_live/assist_live.h`.

## Public-tree checks

Date for each command in this section: `2026-10-24`.

The ancestor check before `git init -b main` gave `PASS no Git ancestor`.
The repository is its own Git root. Each subsequent Git command used this root check:

```sh
cd "$WORKSPACE/assist-live-esphome"
test "$(git rev-parse --show-toplevel)" = "$(pwd -P)" && echo "PASS own Git root"
```

Result:

```text
PASS own Git root
```

The complete bootstrap command was:

```sh
cd "$WORKSPACE/assist-live-esphome"
export UV_LINK_MODE=copy
uv sync --locked && uv run pytest tests/test_package.py -q && uv run esphome config tests/fixtures/voice-pe.yaml && uv run esphome compile tests/fixtures/voice-pe.yaml && uv run python tools/check_bootstrap.py
```

The command gave exit code `0`. The result lines were:

```text
Resolved 108 packages in 1ms
Checked 88 packages in 0.84ms
1 passed in 0.01s
INFO Configuration is valid!
INFO Successfully compiled program.
PASS firmware bootstrap
```

The shell printed `SUCCESS firmware compile gate` after all checks completed.
That line is a shell result marker, not ESPHome output.
`UV_LINK_MODE=copy` selects copy mode for the cache and environment on different filesystems.
The first sync used automatic hardlink fallback and gave a warning. The locked sync above did not give that warning.

### Fixture ignore file

ESPHome `2026.10.0` writes a default `.gitignore` adjacent to the configuration if that file is missing.
Source: `esphome/writer.py:747-750`, function `write_gitignore` in the installed package.
Its default `/secrets.yaml` rule hides the fake fixture secrets despite the root negation.
The first bootstrap checker stopped with:

```text
FAIL firmware bootstrap: fake secrets are not ignored
```

The repository supplies `tests/fixtures/.gitignore` with only `/.esphome/` to prevent that default file.
The second complete compile kept the supplied file unchanged.

Commands before and after the second compile:

```sh
cp tests/fixtures/.gitignore "$VERIFY_TMP/fixture.gitignore.before"
uv run esphome compile tests/fixtures/voice-pe.yaml
cmp tests/fixtures/.gitignore "$VERIFY_TMP/fixture.gitignore.before"
git check-ignore -v tests/fixtures/secrets.yaml tests/fixtures/.esphome/build
```

`VERIFY_TMP` is an external temporary directory. Results:

```text
PASS fixture ignore file unchanged
.gitignore:12:!tests/fixtures/secrets.yaml tests/fixtures/secrets.yaml
tests/fixtures/.gitignore:1:/.esphome/ tests/fixtures/.esphome/build
```

The negation line means the fake secrets file is not ignored.
Git ignores the build directory. No build output is in the publication file list.
Source files are part of the Git history. Build output is not part of that history.

### Upstream warning baseline

The configuration command gives five warnings from stock Voice PE `26.9.0`.
Its commit is `2644f4c794271d735d182ca7ebf899ed46164f4e`.
The earlier five-warning compile count came from an incremental build, not a clean build.
A clean build adds 19 compiler warning lines from eight third-party diagnostics.
No warning suppression applies.

Counts below refer to one clean compile and one subsequent incremental compile.
Compiler source paths are relative to the named component.

| Component and version | Source | Warning | Clean count | Incremental count |
| --- | --- | --- | --- | --- |
| Voice PE `26.9.0` | `esphome/components/voice_kit/__init__.py:142-145` | Missing `synchronous=` on `voice_kit.flash` | 1 | 1 |
| Voice PE `26.9.0` | `home-assistant-voice.yaml:293` | GPIO0 strapping pin | 1 | 1 |
| Voice PE `26.9.0` | `home-assistant-voice.yaml:523` | GPIO3 strapping pin | 1 | 1 |
| Voice PE `26.9.0` | `home-assistant-voice.yaml:595` | Deprecated `rgb_order` | 1 | 1 |
| Voice PE `26.9.0` | `home-assistant-voice.yaml:992` | GPIO45 strapping pin | 1 | 1 |
| `esphome/micro-opus` `0.4.1` | `silk/NLSF2A.c:54` | `cos_LSF_QA`, `-Wmaybe-uninitialized` | 2 | 0 |
| `espressif/esp-tflite-micro` `1.3.3~1` | `tensorflow/lite/kernels/internal/reference/mul.h:150` | `params`, `-Wshadow` | 3 | 0 |
| `espressif/esp-tflite-micro` `1.3.3~1` | `tensorflow/lite/kernels/internal/reference/mul.h:209` | `params`, `-Wshadow` | 3 | 0 |
| `espressif/esp-tflite-micro` `1.3.3~1` | `tensorflow/lite/kernels/internal/reference/mul.h:249` | `params`, `-Wshadow` | 3 | 0 |
| `espressif/esp-tflite-micro` `1.3.3~1` | `tensorflow/lite/kernels/internal/reference/sub.h:264` | `params`, `-Wshadow` | 2 | 0 |
| `espressif/esp-tflite-micro` `1.3.3~1` | `tensorflow/lite/kernels/internal/reference/sub.h:284` | `params`, `-Wshadow` | 2 | 0 |
| `espressif/esp-tflite-micro` `1.3.3~1` | `tensorflow/lite/kernels/internal/reference/sub.h:308` | `params`, `-Wshadow` | 2 | 0 |
| `espressif/esp-tflite-micro` `1.3.3~1` | `tensorflow/lite/kernels/internal/reference/sub.h:420` | `params`, `-Wshadow` | 2 | 0 |

The compiler version sources are in the clean build's `dependencies.lock`:

- `dependencies.esphome/micro-opus.version`, lines `93-102`: `0.4.1`.
- `dependencies.espressif/esp-tflite-micro.version`, lines `124-137`: `1.3.3~1`.

The managed-component manifests give those same versions:

- `managed_components/esphome__micro-opus/idf_component.yml:13`.
  Its `repository_info.commit_sha` at line `10` is `8354085908683c6130e32a832aeec8a7ca115c51`.
- `managed_components/espressif__esp-tflite-micro/idf_component.yml:19`.
  Its `repository_info.commit_sha` at line `16` is `78e5532e682d3863a3c2985c3a74eed0a9ebaa61`.

Complete configuration warning text:

```text
WARNING register_action('voice_kit.flash', ...) is missing the synchronous= parameter. Defaulting to synchronous=False (safe but prevents StringRef optimization). Check the C++ class: use synchronous=False if play_next_() is deferred to a callback, timer, or loop(); use synchronous=True if play_next_() always runs before the initial play/play_complex call returns
WARNING GPIO0 is a strapping pin and should only be used for I/O with care.
Attaching external pullup/down resistors to strapping pins can cause unexpected failures.
See https://esphome.io/guides/faq/#why-am-i-getting-a-warning-about-strapping-pins
WARNING GPIO3 is a strapping pin and should only be used for I/O with care.
Attaching external pullup/down resistors to strapping pins can cause unexpected failures.
See https://esphome.io/guides/faq/#why-am-i-getting-a-warning-about-strapping-pins
WARNING [esp32_rmt_led_strip] 'rgb_order' is deprecated, use 'channel_colors: GRB'. Will be removed in 2027.3.0
WARNING GPIO45 is a strapping pin and should only be used for I/O with care.
Attaching external pullup/down resistors to strapping pins can cause unexpected failures.
See https://esphome.io/guides/faq/#why-am-i-getting-a-warning-about-strapping-pins
```

The configuration and clean-compile logs contain 0 warnings from `components/assist_live/` or the local fixture.
The compiler baseline uses the component name, component-relative path, source line, warning flag, and complete message.
The same text from local component, fixture, or example lines stops the check.

A new third-party warning after an upstream change stops CI and must have a reviewed baseline update.
The stock package's moving `dev` fetch can cause such changes.

### Formatting and lint

Date: `2026-10-24`.

`task check` is the mandatory gate.
It uses the project Ruff configuration and locked development tools.
Its format and lint commands are:

```sh
uv run ruff format --check .
uv run ruff check .
```

Results:

```text
6 files already formatted
All checks passed!
```

The earlier bootstrap state used unpinned `uvx ruff` commands.
Those commands are not the current gate.

### Documentation and privacy

Run the ASD-STE100 checker on each root Markdown file and on this record.
Use the private denylist to examine the files from `git ls-files -co --exclude-standard` output.
Do not print the private terms. Also check for local home paths and private IPv4 addresses.
The bootstrap checker accepts an optional external `--denylist` file for the same check.
No private term is part of this repository.

The documentation checker gave these results:

| File | Findings | Exit code |
| --- | --- | --- |
| `README.md` | 0 | 0 |
| `ARCHITECTURE.md` | 0 | 0 |
| `STRUCTURE.md` | 0 | 0 |
| `CHANGELOG.md` | 0 | 0 |
| `AGENTS.md` | 0 | 0 |
| `CODE_OF_CONDUCT.md` | 0 | 0 |
| `CONTRIBUTING.md` | 0 | 0 |
| `SECURITY.md` | 0 | 0 |
| `THIRD_PARTY_NOTICES.md` | 0 | 0 |
| `docs/verification.md` | 0 | 0 |

The publication privacy check examined 24 files:

```text
denylist_matches: 0
local_home_paths: 0
private_ipv4: 0
PASS publication privacy scan
```

The bootstrap check with the external private denylist gave `PASS firmware bootstrap`.

### Code analysis

A static analysis snapshot includes `$WORKSPACE/assist-live-esphome`.

The Python analyzer gave 0 errors and 0 warnings.
The generic YAML analyzer reported four `Unresolved tag: !secret` errors in the example.
The C++ analyzer could not find a compile database or a different workspace marker.
These are tool limits, not ESPHome configuration or compile failures.
The actual ESPHome config and compile commands are the validation checks for these files.

## Template validation

Date: `2026-10-24`.

The README states the moving `dev` dependency and the offline and reproducibility limits.
The checker reads template YAML without access to external secrets or ESPHome global configuration.
It checks the fake secrets file first. YAML read and parser errors give a named failure without a traceback.

The example and fixture use the same package and component constants.
Only their device names, local component paths, and comments are different.
The checker examines all raw GitHub URLs and `ref` values in the two templates for the pinned commit.
The checker accepts only the current set of top-level template keys.

### Mutation checks

The mutation runner copied only the publication files into different temporary Git repositories.
It did not change or delete the working fixture secrets.
Command in each temporary copy:

```sh
uv run python tools/check_bootstrap.py
```

Initial regression results:

```text
PASS control: exit=0; PASS firmware bootstrap
RED missing-secrets: exit=1; AttributeError: 'NoneType' object has no attribute 'parent'
RED example-dev-sound: exit=0; PASS firmware bootstrap
RED example-voice-assistant: exit=0; PASS firmware bootstrap
```

The first mutation removes the fake secrets file in its copy.
The second changes one example sound URL to the `dev` branch.
The third adds `voice_assistant: {}` to the example.
Command in each temporary copy:

```sh
uv run python tools/check_bootstrap.py
```

Current regression results:

```text
PASS control: exit=0; PASS firmware bootstrap
PASS missing-secrets: exit=1; FAIL firmware bootstrap: unreadable YAML: tests/fixtures/secrets.yaml
PASS example-dev-sound: exit=1; FAIL firmware bootstrap: examples/voice-pe.yaml: pinned raw GitHub URL
PASS example-voice-assistant: exit=1; FAIL firmware bootstrap: examples/voice-pe.yaml: must not redefine stock voice, wake words, timers, or media player
```

Each negative check gives exit code `1` and a named failure without a traceback.
The control copy gives exit code `0`.

### Compile validation

The complete bootstrap command in this record ran again with a one-hour timeout.
It gave exit code `0`:

```text
PASS own Git root
1 passed in 0.00s
INFO Configuration is valid!
INFO Successfully compiled program.
PASS firmware bootstrap
PASS config: stock_warnings=5; new_warnings=0; own_source_warnings=0
PASS compile: stock_warnings=5; new_warnings=0; own_source_warnings=0
PASS full literal gate chain; exit 0
```

The complete warning lines are the same as the upstream baseline in this record.
The static analysis snapshot gave generic YAML and clangd limits, with no Python diagnostics.
The source-only publication boundary and the four fake secrets stay unchanged.

The Ruff format and lint checks gave `13 files already formatted` and `All checks passed!`.
The 10 repository Markdown files each have 0 STE findings.
The initial publication privacy check gave:

```text
{'files': 24, 'denylist_matches': 0, 'local_home_paths': 0, 'private_ipv4': 0}
PASS publication privacy scan
PASS own Git root; fake secrets visible; build ignored; index empty; no remotes
```

## Cross-repository checks

Date: `2026-10-24`.

Scope: the three bootstrap repositories, `assist-live`, `assist-live-server`, and `assist-live-esphome`.
Checks examined shared contracts, conventions, comments, documentation, and privacy across Git history.
The public record uses project state, and the firmware checker uses named stdout failures.

The public record uses topic headings and project state without internal provenance.
The firmware checker sends named failure lines to stdout, as the other repositories do.
The package test resolves its source root from `__file__` and uses that root for the Git command.
The record keeps the upstream warning table and source citations.
CI compares warnings with the baseline and stops on each new warning.

## Package test invocation

Date: `2026-10-24`.

The test uses `Path(__file__).resolve().parents[1]` for its source root.
Its file assertions and `git ls-files` command use that root, not the working directory.
The Git subprocess receives `cwd=ROOT`.

Command:

```sh
cd "$WORKSPACE/assist-live-esphome/tests"
uv run pytest test_package.py -q
```

The relative-path regression gave these initial results:

```text
E       AssertionError: assert False
test_package.py:4: AssertionError
1 failed in 0.01s
```

The root-relative test gives:

```text
1 passed in 0.01s
```

## Checker output

Date: `2026-10-24`.

The checker prints `FAIL firmware bootstrap: <message>` on stdout and gives a non-zero exit code.
Success also uses stdout. A missing fake-secret file in a temporary copy checks the failure stream.
The temporary copy uses the same public command:

```sh
uv run python tools/check_bootstrap.py
```

Result:

```text
PASS failure stream: exit=1; stdout='FAIL firmware bootstrap: unreadable YAML: tests/fixtures/secrets.yaml\n'; stderr=''
```

## Bootstrap validation results

Date: `2026-10-24`.

The complete bootstrap command in this record gave exit code `0` with a one-hour timeout:

```text
PASS own Git root
1 passed in 0.04s
INFO Configuration is valid!
INFO Successfully compiled program.
PASS firmware bootstrap
PASS config: stock_warnings=5; new_warnings=0; own_source_warnings=0
PASS compile: stock_warnings=5; new_warnings=0; own_source_warnings=0
PASS full literal gate chain; exit 0
```

The public-tree checker examines the working tree and its Git history.
`PRIVATE_DENYLIST` is an external private input file. Its contents are not part of this repository.

Command:

```sh
cd "$WORKSPACE/assist-live-esphome"
uv run --project "$WORKSPACE/assist-live" python "$WORKSPACE/assist-live/tools/check_public_tree.py" --history --root . --private-denylist "$PRIVATE_DENYLIST"
```

Results:

```text
PASS own Git root
PASS history secrets commits=1
PASS public data matches=0
```

## Device loop startup

Date: 2026-10-24 (UTC).

The resolved startup tests first gave two failures:

```sh
uv run pytest tests/test_probe_device.py -k resolved -q
```

```text
FAILED tests/test_probe_device.py::test_resolved_probe_keeps_stock_boot_and_starts_from_loop
FAILED tests/test_probe_device.py::test_resolved_config_has_only_probe_additions_and_external_credentials
2 failed, 29 deselected in 21.24s
```

The package merge put the probe start after the stock `delay: 1s` and `delay: 10min`.
It also changed the stock startup `priority` from `375` to `-100`.
The probe starts one time from `esphome.on_loop` at this time.
It does not declare `esphome.on_boot`.
The resolved startup `priority` and all stock startup steps agree with the fixture.

The worker uses FreeRTOS `priority` 0 on core 0.
ESPHome's loop uses `priority` 1 on core 1 in the dual-core Voice PE build.
Source: ESPHome `2026.10.0`, `esphome/components/esp32/core.cpp:24-28,41-45`.
A device test must measure the actual effect on native audio.

The tests list all differences between the two resolved configurations.
Only probe fields, external credentials, device names, build paths, and the missing placeholder component can have different values.
The [device probe record](research/q1-device-probe.md#resolved-configuration-contract) lists each permitted field.

A mutation put the start back in `on_boot` with `priority: 375`, the stock value.
The tests found that mutation:

```text
FAILED tests/test_probe_device.py::test_probe_extends_stock_without_native_overrides
FAILED tests/test_probe_device.py::test_resolved_probe_keeps_stock_boot_and_starts_from_loop
FAILED tests/test_probe_device.py::test_resolved_config_has_only_probe_additions_and_external_credentials
3 failed, 28 deselected in 18.34s
```

The source then changed back to the isolated loop start.
The unmodified probe test run gave:

```sh
uv run pytest tests/test_probe_device.py -q
```

```text
31 passed in 16.15s
```

The resolved tests invoke the locked ESPHome Python package.
They use external data and build roots and can fetch the pinned public package sources.
No different external tool or CI install step is necessary.
Device trial: not run (no test device at this time).

The loop-start firmware used a new external build root and the same fake compile-only secrets:

```sh
uv run python tools/probe_device.py stage --config tests/probes/transport.yaml \
  --secrets "$DEVICE_SECRETS" --output "$RUNROOT/q1-config"
ESPHOME_DATA_DIR="$RUNROOT/data" ESPHOME_BUILD_PATH="$RUNROOT/build" \
  uv run esphome config "$RUNROOT/q1-config/transport.yaml" >"$RUNROOT/config.log" 2>&1
ESPHOME_DATA_DIR="$RUNROOT/data" ESPHOME_BUILD_PATH="$RUNROOT/build" \
  ESPHOME_DEFAULT_COMPILE_PROCESS_LIMIT=2 \
  uv run esphome compile "$RUNROOT/q1-config/transport.yaml" >"$RUNROOT/compile.log" 2>&1
uv run python tools/check_release.py --config-log "$RUNROOT/config.log" \
  --compile-log "$RUNROOT/compile.log"
ESPHOME_WORK_DIR="$STOCK_WORK_ROOT" UV_LINK_MODE=copy task check
UV_PROJECT_ENVIRONMENT="$FLOOR_ENV" UV_LINK_MODE=copy \
  uv run --locked --python 3.12 pytest tests/ -q
```

```text
PASS probe staged; no upload or device connection
INFO Successfully compiled program.
PASS compile warnings: new_warnings=0
PASS config warnings: new_warnings=0
INF no leaks found
8 files already formatted
All checks passed!
Success: no issues found in 8 source files
77 passed in 19.14s
PASS firmware bootstrap
PASS source-only release
77 passed in 17.91s
```

Firmware revision: `sha256-c483c3d7bd2cb1e0fd2e40ce4f79b20cb7ca8791ade325ad9d200184a2087463`.
The source output has `StartupTrigger(375.0f)` and a different `LoopTrigger` for the probe start.
The SDK configuration output has two FreeRTOS cores.
No upload, flash, or device connection occurred.

## Continuous checks

Date: `2026-10-24`.

`task check` runs the locked tool install, format check, lint, type check, unit tests,
bootstrap checks, source-only checks, configuration validation, compile, and secret checks.
The lint rules are `E`, `F`, `W`, `I`, `B`, and `UP`. All rule sets apply.
The Python target is `3.12`, from the ESPHome metadata above.

The supported-version matrix contains only ESPHome `2026.10.0`.
A second version must compile correctly before it goes into the matrix.
No hardware compatibility claim follows from this compile check.

The first release-check test gave this failure:

```sh
cd "$WORKSPACE/assist-live-esphome"
uv run pytest tests/test_release.py -q
```

```text
E       ModuleNotFoundError: No module named 'tools'
1 failed in 0.04s
```

The pytest configuration adds the repository root to the import path.

### GitHub Actions pins

Each pin came from `gh api repos/OWNER/REPO/git/ref/tags/TAG`.
Each tag below points directly to a commit, not an annotated tag.

| Action | Tag | Commit |
| --- | --- | --- |
| `actions/checkout` | `v4.3.1` | `34e114876b0b11c390a56381ad16ebd13914f8d5` |
| `actions/setup-python` | `v6.1.0` | `83679a892e2d95755f2dac6acb0bfd1e9ac5d548` |
| `astral-sh/setup-uv` | `v7.1.2` | `85856786d1ce8acfbcc2f13a5f3fbd6b938f9f41` |
| `go-task/setup-task` | `v1.0.0` | `0ab1b2a65bc55236a3bc64cde78f80e20e8885c2` |
| `actions/cache` | `v4.3.0` | `0057852bfaa89a56745cba8c7296529d2fc39830` |
| `googleapis/release-please-action` | `v4.3.0` | `c2a5a2bd6a758a0937f1ddb1e8950609867ed15c` |

The workflow downloads use SHA-256 checks from the GitHub release API asset metadata.
The commands were `gh api repos/gitleaks/gitleaks/releases/tags/v8.30.0`
and `gh api repos/rhysd/actionlint/releases/tags/v1.7.12`.

| Archive | SHA-256 |
| --- | --- |
| `gitleaks_8.30.0_linux_x64.tar.gz` | `79a3ab579b53f71efd634f3aaf7e04a0fa0cf206b7ed434638d1547a2470a66e` |
| `actionlint_1.7.12_linux_amd64.tar.gz` | `8aca8db96f1b94770f1b0d72b6dddcb1ebb8123cb3712530b08cc387b349a3d8` |

### Build directories and secret checks

ESPHome `2026.10.0` reads `ESPHOME_BUILD_PATH` and `ESPHOME_DATA_DIR`.
The first sets the build parent directory. The second sets the data directory.
Sources:

- `esphome/core/config.py:500-503` in ESPHome `2026.10.0`.
- `esphome/core/__init__.py:829-833` in ESPHome `2026.10.0`.
- <https://github.com/esphome/esphome/blob/2026.10.0/esphome/core/config.py>
- <https://github.com/esphome/esphome/blob/2026.10.0/esphome/core/__init__.py>

The upstream tag points to `704551a6c93c29a311802f7ee97d67a9e9bce718`.
The Taskfile uses a stable external cache directory, not the repository.
`ESPHOME_WORK_DIR` can change its root.
The default is `${XDG_CACHE_HOME:-$HOME/.cache}/assist-live-esphome`.

CI uses the runner temporary directory.
The cache key includes the ESPHome version, the lock file, and the fixture files.
It includes PlatformIO downloads, the ESP-IDF tools cache, and ESPHome data.
The compile check keeps network access to GitHub and `raw.githubusercontent.com`.

`gitleaks dir .` examines Git-ignored directories.
The initial check found 54 results in downloaded upstream source in the previous build tree.
Those results came from libsodium, noise-c, and WebSocket example private keys.
It found no fake fixture value in the C++ source output.
The previous build tree stays in an external directory.

After each correct compile, Gitleaks checks the `src` output directory explicitly.
It then checks the complete repository directory.
No rule ignores a directory or a full file.
Default Gitleaks rules stay enabled.
The custom fixture rule ignores only four specified fake values, each at the fixture path.
A different Wi-Fi password at that path stops the check, also with low entropy.

### Warning checks and source archives

The log checker compares structured warnings with the configuration and compiler entries above.
It removes ANSI codes and timestamps before it compares messages.
The FAQ continuation URL is not a different warning.
A URL with `-warning-` does not stop the gate.
A new `WARNING` message or compiler diagnostic stops the gate.
The log must also contain the configuration or compile success line.

The source-only gate checks `git ls-files -co --exclude-standard` and supplied release archives.
It refuses compiled suffixes, ELF headers, ESP image headers, and compiled files in archives.
The source-archive workflow makes a source archive in the runner temporary directory.
It checks that archive and uploads nothing.

Release workflows run only through manual dispatch.
Their first step stops unless `ASSIST_LIVE_RELEASES_APPROVED` is `true`.
The operator sets this repository `variable` only after explicit publication approval.
Only the release `job` has write access.
No workflow ran on GitHub during these local checks.

`ci-complete` has a dependency on all other `jobs` and runs with `always()`.
Its tests parse the workflow and run its actual gate command.
Failure, cancellation, or a skipped `job` stops the necessary check.

Mutation results in an isolated source copy:

```text
PASS mutation renamed ESP image: exit=1
PASS mutation fixture password: exit=1; leaks=1
PASS mutation new compile warning: exit=1
PASS mutation changed baseline message: exit=1
PASS workflow source archive: checked without publication
```

### Clean-build warnings

The baseline comes from a clean build in a new external build root.
Before compilation, `test ! -e "$ESPHOME_WORK_DIR"` gave exit code `0`.
`CCACHE_DISABLE=1` disabled the compiler cache.
The toolchain downloads stayed in their initial cache.
The compile gave 19 third-party compiler warning lines, plus five configuration warnings:

- `silk/NLSF2A.c:54` gives two `-Wmaybe-uninitialized` warnings about `cos_LSF_QA`.
- `reference/mul.h:150,209,249` gives nine `-Wshadow` warnings about `params`.
- `reference/sub.h:264,284,308,420` gives eight `-Wshadow` warnings about `params`.

The build root comes from the external `ESPHOME_WORK_DIR` value.
The check command copied the clean-build log to `clean-compile.log` before a second `task compile` command.
The second compile used the same build root.
The check command copied that log to `incremental-compile.log`.

Commands:

```sh
cd "$WORKSPACE/assist-live-esphome"
export CCACHE_DISABLE=1
uv run pytest tests/test_release.py -q && task check && uv run python tools/check_release.py --source-only && gitleaks dir . --redact --exit-code 1
uv run python tools/check_release.py --compile-log "$ESPHOME_WORK_DIR/clean-compile.log"
uv run python tools/check_release.py --compile-log "$ESPHOME_WORK_DIR/incremental-compile.log"
```

Results:

```text
PASS fresh build root absent; compiler cache disabled
34 passed in 0.17s
6 files already formatted
All checks passed!
Success: no issues found in 6 source files
45 passed in 0.82s
PASS firmware bootstrap
PASS source-only release
PASS config warnings: new_warnings=0
INFO Successfully compiled program.
PASS compile warnings: new_warnings=0
PASS source-only release
PASS clean-compile.log: config_warnings=5 compiler_warnings=19 new_warnings=0
PASS incremental-compile.log: config_warnings=5 compiler_warnings=0 new_warnings=0
```

The complete chain gave exit code `0`.
The warning check accepted the clean-build log and the incremental-build log.
Gitleaks examined the `src` output and the repository directory, with no findings.
The unchanged-text local-source tests and the changed-message mutation checks stop the gate as intended.

### Release version source

Date: `2026-10-24`.

At bootstrap, the release configuration used the Python strategy and the root `pyproject.toml`.
Its `[project].version` and `.release-please-manifest.json` each contained `0.0.0`.

The pinned release action's `package-lock.json` selects release-please `17.1.2`.
Source key: `packages["node_modules/release-please"].version`.
That version's tag points to `5d62849f23940e3dc1dd08beb2732792c2f6ea0e`.
The Python strategy reads `pyproject.toml` and selects its `[project]` table.
Its updater changes the `version` value in that table, not a new version file.

Sources:

- `src/strategies/python.ts:84-97` in release-please `17.1.2`.
- `src/updaters/python/pyproject-toml.ts:51-72` in release-please `17.1.2`.
- <https://github.com/googleapis/release-please/blob/5d62849f23940e3dc1dd08beb2732792c2f6ea0e/src/strategies/python.ts>
- <https://github.com/googleapis/release-please/blob/5d62849f23940e3dc1dd08beb2732792c2f6ea0e/src/updaters/python/pyproject-toml.ts>

The bootstrap configuration test checked that the strategy's version source was a file and agreed with the release manifest.
With the simple strategy, that test stopped because `version.txt` was missing:

```text
assert version_file.is_file()
E       AssertionError: assert False
1 failed in 0.02s
```

For the alpha, the simple strategy updates `version.txt` and `.release-please-manifest.json`.
The configuration test checks that the two versions agree. The Python project file is only for the development environment.

The development group uses `pytest==9.1.1`, the version from the bootstrap lock file.
No test or dependency requirement made the lower `8.4.2` version necessary.
The lock file and complete test suite use that version.

Verification results:

```text
pytest 9.1.1
46 passed in 0.46s
```

The subsequent complete gate uses a warm incremental firmware compile.
The earlier clean-build and incremental-build baseline logs stay unchanged.

## Archive probe on Python 3.12

Date: 2026-10-24 (UTC).

The first hosted CI run used Python 3.12. One unit test gave a failure:

```text
FAILED tests/test_release.py::test_source_passes_and_failures_are_collected
'component.cpp: unreadable archive (ReadError)'
```

On Python 3.12, `zipfile.is_zipfile` does not put the stream back at offset 0.
`tarfile.is_tarfile` then read from the end of the stream.
It identified a source file as a tar archive.
On Python 3.14, `zipfile.is_zipfile` puts the stream back at offset 0, so the local test run did not show the problem.
The release checker gives each archive probe its own stream at this time.

```sh
uv run --locked --python 3.12 pytest tests/ -q
uv run --locked pytest tests/ -q
```

```text
before the change, Python 3.12: 1 failed, 33 passed (tests/test_release.py)
after the change, Python 3.12: 46 passed
after the change, Python 3.14: 46 passed
```

## Device transport probe

Date: 2026-10-24 (UTC).

Device trial: not run (no test device at this time).
The probe extends the stock Voice PE package without native audio or voice replacements.
The [device probe record](research/q1-device-probe.md) gives its event format, authentication, and subsequent device steps.

The first standalone test run stopped because the result reader was not available:

```sh
uv run pytest tests/test_probe_device.py -q
```

```text
E       ModuleNotFoundError: No module named 'tools.probe_device'
1 failed in 0.01s
```

After implementation, the same command gave:

```text
29 passed in 0.05s
```

The tests check external file copies, necessary secrets, fixture refusal, packet authentication, replay refusal, changed boots, and recorded sample reports.
They also check the armed command arguments without network access and the masked WebSocket frame reader.
Host-generated sample data is not a device result.

The probe used external scratch paths and obviously fake credentials for compilation only:

```sh
uv run python tools/probe_device.py stage --config tests/probes/transport.yaml \
  --secrets "$DEVICE_SECRETS" --output "$RUNROOT/q1-config"
ESPHOME_DATA_DIR="$RUNROOT/data" ESPHOME_BUILD_PATH="$RUNROOT/build" \
  uv run esphome config "$RUNROOT/q1-config/transport.yaml" >"$RUNROOT/config.log" 2>&1
ESPHOME_DATA_DIR="$RUNROOT/data" ESPHOME_BUILD_PATH="$RUNROOT/build" \
  ESPHOME_DEFAULT_COMPILE_PROCESS_LIMIT=2 \
  uv run esphome compile "$RUNROOT/q1-config/transport.yaml" >"$RUNROOT/compile-final.log" 2>&1
uv run python tools/check_release.py --config-log "$RUNROOT/config.log" \
  --compile-log "$RUNROOT/compile-final.log"
gitleaks dir "$RUNROOT/build/assist-live-probe/src" \
  --config .gitleaks.toml --redact --exit-code 1
```

```text
PASS probe staged; no upload or device connection
INFO Configuration is valid!
INFO Successfully compiled program.
PASS compile warnings: new_warnings=0
PASS config warnings: new_warnings=0
INF no leaks found
```

ESPHome `2026.10.0` used ESP-IDF `5.5.6`.
The compiled image and source output stayed in the external build root.
No upload, flash, or device connection occurred.
The compile fixture's secret file did not change.

The first compile identified a missing explicit `tcp_transport` dependency.
The next compile identified an ambiguous `socket` name after ESPHome's namespace imports.
The probe explicitly includes the built-in transport and uses `::socket`.
The two changes do not change the stock package.

The two explicit SDK keys are correct in ESP-IDF `5.5.6`:

```text
CONFIG_WS_TRANSPORT=y
CONFIG_LWIP_MAX_SOCKETS=15
```

The SDK configuration output contains these values.
The [device probe record](research/q1-device-probe.md#build-configuration) gives the Kconfig sources and the socket settings.
A device test must measure heap use and native function behavior.

A clean stock-fixture compile and the first clean probe configuration gave the same CMake notices at `build.cmake:631` and `project.cmake:765`.
The two logs also mapped the same legacy stack-memory key.
The probe does not set that legacy key.
The incremental probe compile gave exit code 0, with no CMake notices or compiler warnings.
The warning checker does not check CMake notices.

Repository and floor-Python gates:

```sh
ESPHOME_WORK_DIR="$RUNROOT/stock" UV_LINK_MODE=copy task check
UV_PROJECT_ENVIRONMENT="$RUNROOT/venv312" UV_LINK_MODE=copy \
  uv run --locked --python 3.12 pytest tests/ -q
```

```text
8 files already formatted
All checks passed!
Success: no issues found in 8 source files
75 passed in 0.53s
PASS firmware bootstrap
PASS source-only release
PASS config warnings: new_warnings=0
INFO Successfully compiled program.
PASS compile warnings: new_warnings=0
INF no leaks found
75 passed in 0.38s
```

The tests add no external command dependency.
CI installs the pinned tools that the repository gate uses.

The ASD-STE100 checker examined this record and `docs/research/q1-device-probe.md`, with 0 findings for each file.
The privacy self-scan examined all publishable files, with 0 private-data findings.
The public-data checker used this command:

```sh
uv run --project "$WORKSPACE/assist-live" python \
  "$WORKSPACE/assist-live/tools/check_public_tree.py" --root . \
  --private-denylist "$PRIVATE_DENYLIST"
```

```text
PASS own Git root
PASS public data matches=0
```

## Trial identity and server boot windows

Date: 2026-10-24 (UTC).

The device probe record gives different rules for trial identity and production server boot windows.
One trial uses one boot of one firmware revision. The trial reader rejects a change during that trial.
The production server accepts a new boot identifier as a new sequence and a new clock window.
Source: `docs/design.md` in the `legion-works/assist-live` repository.
Its device event section states: "A new boot ID starts a new sequence and clock window."
The server-side transport probe must test post-restart events.

The record and code comments also include the `ready` handshake exemption.
The handshake does not consume the first measurement's `(boot_id, seq 0)` pair or set the trial identity.
Python parsing ignores comments. The Python syntax tree agrees with `HEAD`.
Runtime behavior did not change.

```sh
ESPHOME_WORK_DIR="$STOCK_WORK_ROOT" UV_LINK_MODE=copy task check
UV_PROJECT_ENVIRONMENT="$FLOOR_ENV" UV_LINK_MODE=copy \
  uv run --locked --python 3.12 pytest tests/ -q
```

```text
8 files already formatted
All checks passed!
Success: no issues found in 8 source files
77 passed in 12.07s
PASS firmware bootstrap
PASS source-only release
PASS config warnings: new_warnings=0
INFO Successfully compiled program.
PASS compile warnings: new_warnings=0
INF no leaks found
77 passed in 12.46s
```

The ASD-STE100 checker gave 0 findings for each of the two changed Markdown files.
The public-data checker gave `PASS public data matches=0`.
The privacy self-scan gave 0 denylist, local-path, and private-address findings.
`git diff --check` gave exit code 0.

Device trial: not run (no test device at this time).

## Pre-flash source checks

Date: 2026-10-25 (UTC).

The probe starts only after task creation gives `pdPASS`.
An unsuccessful task creation logs an error. The loop tries a maximum of three times.
The device identifier comes from the ESPHome node name and stays in the decoded events and trial report.

An armed run must have an explicit `--bind` address.
It refuses `docs/research/q1-device-probe.md` as a trial output path.
The procedure uses `docs/research/q1-device-trial.md` for the trial result.

The source-only check refuses `.hex` images and checks ESP image headers and factory partition offsets.
An isolated `0xE9` byte at offset 4096 does not identify an image.
The warning check compares component versions with the build's `dependencies.lock`.
It compares CMake warnings with the ESP-IDF `5.5.6` baseline and checks the `idf` entry in the build's `dependencies.lock`.
Only the two documented upstream CMake notices are in that baseline.

Initial regression command:

```sh
uv run --locked pytest tests/test_release.py tests/test_probe_device.py tests/test_ci.py \
  -q --tb=short -k 'not resolved'
```

```text
32 failed, 63 passed, 2 deselected in 2.16s
FAILED tests/test_release.py::test_new_cmake_warning_is_refused
```

The new CMake warning tests gave `assert False` because the checker ignored those warnings.
The native ESPHome framework-layout tests also stopped before the path check accepted that layout.
The configuration keeps the same warning baseline for native ESPHome and PlatformIO framework paths.

Static and floor-version commands:

```sh
uv run --locked ruff format --check .
uv run --locked ruff check .
uv run --locked mypy
UV_PROJECT_ENVIRONMENT="$FLOOR_ENV" UV_LINK_MODE=copy \
  uv run --locked --python 3.12 pytest tests/ -q
actionlint
```

```text
8 files already formatted
All checks passed!
Success: no issues found in 8 source files
106 passed in 13.55s
```

`actionlint` gave exit code 0.
18 changes to the new guards each made the selected tests stop with a failure.
A native C++ harness checked the start guard with one unsuccessful task creation followed by success.
It also checked task-creation failures again and again, and the three-try limit.
Changes to the start guard, retry limit, and error log each stopped a runtime assertion.

All Taskfile `uv run` commands use `--locked`.
The complete gate includes Python 3.12 tests in the ignored `.venv-floor` directory.
The CI compile task copies and compiles the probe with obviously fake credentials in runner temporary storage.
The Gitleaks check and warning check apply to the source output of each configuration.
The root secret gate also checks Git history. CI checks out the complete history.

Device trial: not run (no test device at this time).
No flash, upload, or device connection occurred.

The complete firmware gate used this command:

```sh
ESPHOME_WORK_DIR="$BUILD_ROOT" UV_LINK_MODE=copy task check
```

Result: exit code 0. The default Python and the local Python 3.12 suites each ran 112 tests.
The stock fixture and the probe each compiled and gave 0 new warnings.

```text
8 files already formatted
All checks passed!
Success: no issues found in 8 source files
112 passed in 15.03s
112 passed in 11.15s
PASS firmware bootstrap
PASS source-only release
PASS config warnings: new_warnings=0
INFO Successfully compiled program.
PASS compile warnings: new_warnings=0
PASS probe staged; no upload or device connection
INFO Successfully compiled program.
PASS compile warnings: new_warnings=0
INF no leaks found
INF 6 commits scanned.
INF no leaks found
```

The different Python 3.12 command above gave `112 passed in 14.74s`.
The actual compiled app and factory image bytes also stopped the source-only content check with a `.txt` name.
The checks used synthetic data and compile-only credentials. No device supplied data.

## Trial identifier privacy and native startup tests

Date: 2026-10-25 (UTC).

The stock package adds a hardware-address suffix to the runtime node name.
The reader replaces the full device identifier with a per-trial HMAC-SHA256 identifier before it stores each measurement.
This also removes the configured name from the public output.
Only external scratch storage keeps the random 32-byte salt, in a private file with mode `0600`.
The same trial keeps the same identifier. A different trial uses a new salt.

The trial report and its `.events.jsonl` file contain decoded data with trial identifiers.
Only the external packet log can contain the raw identifier and signed packets.
The salt and packet log must not be in a repository.
No trial result file is available before a receiver run.

The initial regression command selected privacy, native startup, and CI history tests:

```sh
uv run --locked pytest tests/test_probe_device.py tests/test_ci.py -q --tb=short \
  -k 'mac_suffix or trial_token or trial_salt or native_start_guard or missing_native_compiler or history_scans'
```

```text
FAILED tests/test_probe_device.py::test_mac_suffix_is_private_in_report_and_evidence
AssertionError: FAIL native start guard: missing harness source
7 failed, 2 passed, 55 deselected in 0.19s
```

The native harness source is `tests/native/start_guard.cpp`.
The test compiles the actual start function from `tests/probes/transport_probe.h` with the system C++ compiler.
It runs the control and three changed functions that set the guard before success, remove the retry limit, or remove the error log.
An unavailable compiler stops the test with a named failure. The test does not skip that condition.
The CI Ubuntu runner supplies the system C++ compiler.

The CI contract test checks `fetch-depth: 0` before each Git-history secret check.
The check includes Taskfile dependencies.
The `feature.yml` template uses the firmware-specific request about credentials, device names, addresses, and recordings.
All operator commands in the device probe procedure use `uv run --locked`.

The unit and static checks used these commands:

```sh
uv run --locked ruff format --check .
uv run --locked ruff check .
uv run --locked mypy
uv run --locked pytest tests/ -q
```

```text
All checks passed!
Success: no issues found in 8 source files
121 passed in 15.48s
```

Eight negative tests changed the identifier, salt, checkout, and start-guard rules.
Each change made the selected test stop with a failure.
The three C++ changes compiled before their runtime assertions stopped.
Device trial: not run (no test device at this time).
No flash, upload, or device connection occurred.

The complete gate and Python 3.12 check used these commands:

```sh
ESPHOME_WORK_DIR="$BUILD_ROOT" UV_LINK_MODE=copy task check
UV_PROJECT_ENVIRONMENT="$FLOOR_ENV" UV_LINK_MODE=copy \
  uv run --locked --python 3.12 pytest tests/ -q
actionlint
```

The complete gate gave exit code 0:

```text
8 files already formatted
All checks passed!
Success: no issues found in 8 source files
121 passed in 14.80s
121 passed in 13.48s
PASS firmware bootstrap
PASS source-only release
PASS config warnings: new_warnings=0
INFO Successfully compiled program.
PASS compile warnings: new_warnings=0
PASS probe staged; no upload or device connection
INFO Successfully compiled program.
PASS compile warnings: new_warnings=0
INF no leaks found
INF 6 commits scanned.
INF no leaks found
```

The different Python 3.12 command gave `121 passed in 15.03s`.
`actionlint` gave exit code 0.

## CMake toolchain parity

Date: 2026-10-25 (UTC).

The local firmware build used the ESPHome-managed CMake `3.30.2`.
Its compile log runs `<IDF_TOOLS_PATH>/tools/cmake/3.30.2/bin/cmake`.
Its `CMakeCache.txt` records that command and version `3.30.2`.
The local system command reports `cmake version 4.4.4`, but that is not the firmware build's executable.

The hosted compiler used an Ubuntu runner image. Its software list contains CMake `4.4.4`.
The hosted log contains four third-party deprecation warnings, from the ESP-NN and TFLite Micro `cmake_minimum_required` calls.
The hosted step printed only the last compile-log lines. It did not record the resolved CMake executable path or version command.
The historical executable path is not available from that log.

By default, ESPHome `2026.10.0` does not install optional CMake when `PATH` has a CMake executable.
The `ESPHOME_IDF_DEFAULT_TOOLS_FORCE` setting changes that selection.
ESP-IDF `5.5.6` marks CMake as `on_request` and recommends version `3.30.2`.
Its tool resolver prefers an installed managed version. Without that version, an optional tool can use the system `PATH`.
The build can use a different CMake version on each system.

Task and CI use the managed CMake installation.
The pre-compile check uses the same ESPHome framework environment as the firmware build.
It checks the ESP-IDF recommendation and the actual executable version against `3.30.2`.
It prints the executable path and version and gives a named failure on mismatch.
The compile-log check also checks the command and version from the actual build cache.

The third-party deprecations are not in the warning baseline.
The pinned build must give 0 new warnings.

Initial regression command:

```sh
uv run --locked pytest tests/test_release.py tests/test_ci.py -q --tb=short \
  -k 'ci_deprecation_fragment or cmake_cache_drift or cmake_preflight or resolver_checks_manifest or cmake_is_forced'
```

```text
FAILED tests/test_release.py::test_ci_deprecation_fragment_reports_cmake_drift
8 failed, 69 deselected in 0.27s
```

The test used all four hosted deprecation lines and a build cache for CMake `4.4.4`.
It stopped because the checker did not identify the toolchain mismatch.
The release and CI suites then gave `77 passed in 0.56s`.

Pre-compile check:

```sh
ESPHOME_IDF_DEFAULT_TOOLS_FORCE='required;cmake' \
  uv run --locked python tools/check_release.py --toolchain
```

```text
Skipping cmake@3.30.2 (already installed)
INFO CMake toolchain: path=<IDF_TOOLS_PATH>/tools/cmake/3.30.2/bin/cmake version=3.30.2
PASS CMake toolchain: version=3.30.2
```

Sources, accessed 2026-10-25 (UTC):

- ESP-IDF tool list: <https://github.com/espressif/esp-idf/blob/v5.5.6/tools/tools.json>, `cmake` entry.
- ESP-IDF tool resolution: <https://github.com/espressif/esp-idf/blob/v5.5.6/tools/idf_tools.py#L2312-L2342>.
- ESPHome installation selection: <https://github.com/esphome/esphome/blob/2026.10.0/esphome/espidf/framework.py#L1284-L1296>.
- ESPHome tool-path resolution: <https://github.com/esphome/esphome/blob/2026.10.0/esphome/espidf/get_idf_tool_paths.py#L31-L45>.
- ESPHome build executable selection: <https://github.com/esphome/esphome/blob/2026.10.0/esphome/espidf/toolchain.py#L200-L209>.
- Hosted image software list: <https://github.com/actions/runner-images/blob/ubuntu26/20261012.163/images/ubuntu/Ubuntu2604-Readme.md>, CMake `4.4.4`.

No device, flash, or upload operation occurred.

The two managed components each use `cmake_minimum_required(VERSION 3.5)`.
A minimal project with that same call reproduces the hosted deprecation with system CMake `4.4.4`.
The same project gives no deprecation with the managed CMake `3.30.2`.
Each configuration command gives exit code 0.

The complete gate used a new external build root:

```sh
ESPHOME_WORK_DIR="$BUILD_ROOT" UV_LINK_MODE=copy task check
UV_PROJECT_ENVIRONMENT="$FLOOR_ENV" UV_LINK_MODE=copy \
  uv run --locked --python 3.12 pytest tests/ -q
actionlint
```

The complete gate gave exit code 0:

```text
8 files already formatted
All checks passed!
Success: no issues found in 8 source files
129 passed in 13.56s
129 passed in 13.05s
PASS firmware bootstrap
PASS source-only release
PASS config warnings: new_warnings=0
INFO CMake toolchain: path=<IDF_TOOLS_PATH>/tools/cmake/3.30.2/bin/cmake version=3.30.2
PASS CMake toolchain: version=3.30.2
INFO Successfully compiled program.
INFO CMake build: path=<IDF_TOOLS_PATH>/tools/cmake/3.30.2/bin/cmake version=3.30.2
PASS compile warnings: new_warnings=0
PASS probe staged; no upload or device connection
INFO Successfully compiled program.
INFO CMake build: path=<IDF_TOOLS_PATH>/tools/cmake/3.30.2/bin/cmake version=3.30.2
PASS compile warnings: new_warnings=0
INF no leaks found
INF 7 commits scanned.
INF no leaks found
```

The different Python 3.12 command gave `129 passed in 15.84s`.
`actionlint` gave exit code 0.
Six changes to the installation policy, manifest check, version checks, and check order each made a selected test stop with a failure.
The stock fixture and probe each compiled from a new build tree with CMake `3.30.2` and 0 new warnings.
No hosted run of this change occurred at this time.

## Authenticated firmware timing

Date: `2026-10-25` (UTC).

The server protocol is the authority for encoding. See [Device timing events](protocol.md) for configuration and signal limits.
The firmware fixture is a byte-identical copy of the server vectors.

The initial vector test gave this result:

```text
ModuleNotFoundError: No module named 'tests.event_vectors'
1 failed in 0.01s
```

Commands:

```sh
uv run --locked pytest tests/ -q
ESPHOME_WORK_DIR="$CHECK_TMP" task check
UV_LINK_MODE=copy UV_PROJECT_ENVIRONMENT="$CHECK_TMP/venv312" uv run --locked --python 3.12 pytest tests/ -q
```

The complete gate gave exit code 0 with these result lines:

```text
11 files already formatted
All checks passed!
Success: no issues found in 11 source files
141 passed in 62.94s (0:01:02)
141 passed in 65.67s (0:01:05)
PASS
PASS
PASS firmware bootstrap
PASS source-only release
PASS config warnings: new_warnings=0
PASS config warnings: new_warnings=0
INFO Successfully compiled program.
PASS compile warnings: new_warnings=0
INFO Successfully compiled program.
PASS compile warnings: new_warnings=0
PASS probe staged; no upload or device connection
INFO Successfully compiled program.
PASS compile warnings: new_warnings=0
INF no leaks found
INF 7 commits scanned.
INF no leaks found
```

The two production compiles select UDP and WebSocket explicitly.
The different Python 3.12 command gave `141 passed in 60.86s (0:01:00)`.
`actionlint` gave exit code 0. The warning rules for pinned upstream components did not change.

Vector-copy commands:

```sh
cmp "$SERVER_SOURCE/protocol/device-vectors.json" tests/fixtures/device-vectors.json
sha256sum "$SERVER_SOURCE/protocol/device-vectors.json" tests/fixtures/device-vectors.json
uv run --locked python -m tests.event_vectors
```

`cmp` gave exit code 0. The two SHA-256 values were:

```text
b74cf28042f22e9bd85520a864f335e0f61fddbd99559ce458f78cd5b540bc89
```

The native command gave two `PASS` lines.
It compiles the actual codec and component code with the system C++ compiler.
A missing compiler gives a named failure, not a skip.
The vector harness checks all bytes at the HMAC input and the tag at the output.
The pinned ESP-IDF mbedTLS function supplies HMAC-SHA256 in firmware.
The native test does not test the ESP-IDF hash function on a device.

Native simulations check boot changes, increasing sequences, overflow drops, worker failure, DNS caching, retry, and transport output.
The timestamp lambda reads two different device times at two calls.
The configuration checks keep all stock components and all stock callback steps unchanged.
Only the listed telemetry steps append to the stock wake and command callbacks.
The media-player callback adds to the stock callback list.

### Credential output

The component uses a `_DeviceKey` value with a masked `repr`, `str`, and type-specific YAML representation.
Only code generation reads its private bytes.
Usual and `--show-secrets` configuration tests for the two transports find no complete fake HMAC key in stdout or stderr.
Other value types keep their previous YAML output.

Native log capture for the two variants gave `secret_matches=0` for the fake key canary and its hexadecimal text.
A negative compile test shows that the C++ key buffer has `protected` access.
It has no getter, entity, or diagnostic field.
Fixture credentials are public fake values. The checks used no actual device credential.

The firmware must contain the key. A search of `main.cpp` is not a check for safe key storage.
Keep all build output private and do not publish firmware images.
The stock ESPHome password display can keep bytes between terminal control codes after package loading.
This upstream limit does not change the component's HMAC-key rule. See the source URLs in `docs/protocol.md`.

### Behavioral mutations

Each mutation compiled and then caused a test failure:

1. Remove `stage` from the signed bytes: canonical-byte assertion failure.
2. Use little-endian integers: canonical-byte assertion failure.
3. Restart the sequence without a new boot identifier: increasing-sequence assertion failure.
4. Use host time as device time: monotonic-time assertion failure.
5. Wait on a full send queue: zero-wait assertion failure.
6. Print the key: secret-canary output assertion failure.
7. Mark a media-player proxy as measured: playback-quality assertion failure.

All seven mutations compiled before the behavioral test.

Device trial not run: no test device at this time.
The `mic_open` source is the public `voice_assistant.on_start` proxy, not a first-packet measurement.
The device trial must measure its interval to the actual command-audio stream start.
Transport selection, sample-callback validation, and native-function latency measurements stay open.

### Public source checks

Command:

```sh
uv run --project "$WORKSPACE/assist-live" python "$WORKSPACE/assist-live/tools/check_public_tree.py" --root . --private-denylist "$PRIVATE_DENYLIST" --history
```

Result:

```text
PASS own Git root
PASS history secrets commits=7
PASS public data matches=0
```

A source check also gave `denylist_matches=0`, `home_path_matches=0`, and `private_ipv4_matches=0` across 69 public files.

## Firmware data and build controls

Date: `2026-10-25` (UTC).

The key-output check uses each window of six or more key bytes.
It checks raw ASCII, lowercase hexadecimal text, and decimal text with and without separators.
The same check runs on captured runtime logs and configuration output.
Decimal log fields, decimal CSV output, and an eight-byte hexadecimal prefix each cause a test failure.

A native test uses two `std::thread` objects to start and end 100 turns.
It checks one `mic_open` event for each turn and no drop.
The command state uses `std::atomic<bool>` with `exchange`.
The production templates do not contain the probe-token substitution.

The worker parses JSON with ArduinoJson `7.4.3` and compares canonical bytes before signing.
Tests refuse malformed JSON, duplicate keys, incorrect key order, whitespace, invalid UTF-8, and values above the documented limits.
The native tests download the same pinned header and check its SHA-256.
See [runtime limits](protocol.md#automation-and-runtime-limits) for the numeric and nesting restrictions.

UDP socket initialization and WebSocket transport initialization can retry after five seconds.
Tests check the retry interval, failure counter, and warning output.
The CMake preflight reads the IDF version from the fixture dependency lock.
The actual build lock must use the same IDF version.
The local and CI preflights select only `esp32s3`.

Commands:

```sh
ESPHOME_WORK_DIR="$CHECK_TMP" PRIVATE_DENYLIST="$PRIVATE_DENYLIST" task check
UV_LINK_MODE=copy UV_PROJECT_ENVIRONMENT="$CHECK_TMP/venv312" uv run --locked --python 3.12 pytest tests/ -q
uv run --locked pytest tests/test_event_vectors.py -q
actionlint
```

The complete gate gave exit code 0:

```text
13 files already formatted
All checks passed!
Success: no issues found in 13 source files
171 passed in 62.72s (0:01:02)
171 passed in 65.71s (0:01:05)
PASS
PASS
PASS firmware bootstrap
PASS source-only release
PASS config warnings: new_warnings=0
PASS config warnings: new_warnings=0
PASS CMake toolchain: version=3.30.2
INFO Successfully compiled program.
PASS compile warnings: new_warnings=0
INFO Successfully compiled program.
PASS compile warnings: new_warnings=0
PASS CMake toolchain: version=3.30.2
PASS probe staged; no upload or device connection
INFO Successfully compiled program.
PASS compile warnings: new_warnings=0
PASS own Git root
PASS history secrets commits=10
PASS public data matches=0
```

The two production builds and the unchanged probe each recorded managed CMake `3.30.2` in the actual build cache.
Source and history secret checks gave `no leaks found`.
The different Python 3.12 command gave `171 passed in 66.89s (0:01:06)`.
The event suite gave `16 passed in 52.46s`. `actionlint` gave exit code 0.
The vector `cmp` gave exit code 0. The two SHA-256 values stayed `b74cf28042f22e9bd85520a864f335e0f61fddbd99559ce458f78cd5b540bc89`.

The 16 native and output mutations, 13 Python and pipeline mutations, and seven initial numbered mutations each caused a test failure.
Native behavioral mutations compiled before the assertion failure.
No compiler failure counts as a behavioral result.

The public-data check is mandatory in `task check` and CI.
With no external denylist, its output includes `NOT CHECKED private denylist` and `PASS public data matches=0`.
Private-path and private-address checks run in that mode.
The external denylist run gave `PASS public data matches=0`.

Device trial not run: no test device at this time.

## Sender control frames and shutdown

Run date: 2026-10-25 (UTC).

The WebSocket sender reads control frames with a `0 ms` timeout and a 125-byte buffer.
It keeps one pending event until it receives a pong with the same eight-byte payload.
A close, send failure, or one-second confirmation timeout counts that event as dropped.
The sender does not send the event again.

The server processes each event result before its next receive call.
A refused event closes the connection before the confirmation pong.
The confirmation is not proof of durable storage.
A missing pong can count an event that the server accepted as dropped.

Close codes `1008` and `1009` increment the refusal counter and write a warning.
Subsequent events use a 60-second retry interval.
HTTP `503` uses 5, 10, 20, 40, and then 60 seconds.
Transport failures use five seconds. Each closed transport uses new objects for its next connection.

The codec clears its HMAC digest after use. The key setter clears its temporary copy.
`on_shutdown()` requests worker shutdown. `teardown()` stays `false` until the worker completes cleanup.
The worker closes its socket or transports and clears the stored key before `vTaskDelete`.
The native tests examine cleanup at that call, before stack cleanup can hide a missing operation.

`Application::safe_reboot()` waits for teardown. `Application::reboot()` does not wait for the worker.
A resolver wait or the shutdown deadline can stop cleanup before it is complete.
The component does not use a destructor for shutdown.

### Initial test results

Commands:

```sh
uv run --locked pytest tests/test_event_vectors.py::test_cpp_and_server_vectors_match tests/test_event_vectors.py::test_runtime_keeps_audio_nonblocking_and_credentials_private tests/test_release.py::test_build_lock_error_names_compiled_source -q
uv run --locked pytest tests/test_ci.py::test_worktree_checks_accept_unstaged_deletions -q
```

The initial cleanup and diagnostic tests gave `5 failed in 2.17s`.
The native assertions included:

```text
Assertion `test_zeroized_sizes.size() == 1 && test_zeroized_sizes.back() == 32' failed.
Assertion `test_zeroized_sizes.size() == wipes + 1 && test_zeroized_sizes.back() == 32' failed.
```

The necessary build-lock error was `cannot read compiled IDF version source: dependencies.lock`.
They received `cannot read fixture IDF baseline version source`.
The sender close test then gave `1 failed, 4 passed in 2.80s`:

```text
Assertion `!closed.send(packet) && test_text_writes == writes' failed.
```

The ESP32 compile refused an invalid destructor override:

```text
error: 'esphome::assist_live::AssistLiveComponent::~AssistLiveComponent()' marked 'override', but does not override
```

The native `Component` declaration agrees with the pinned ESPHome header.
Eight checks compare the necessary `Component` and `Action` declarations with ESPHome `2026.10.0`.
They also compare destructor virtuality. Shutdown uses the lifecycle hooks.

The unstaged-deletion tests gave `2 failed in 0.10s`.
The bootstrap check reported `FileNotFoundError` for a removed file.
The release check printed `FAIL source-only release: deleted-source.py: unreadable source file`.
Implicit checks subtract `git ls-files --deleted -z`. An explicitly named unreadable path gives a failure.

### Complete checks

All recorded load values were below 32 before the full checks.
Commands from the firmware repository:

```sh
task check
UV_PROJECT_ENVIRONMENT=.venv-floor uv run --locked --python 3.12 pytest tests/ -q
actionlint
cmp tests/fixtures/device-vectors.json "$WORKSPACE/assist-live-server/protocol/device-vectors.json"
sha256sum tests/fixtures/device-vectors.json "$WORKSPACE/assist-live-server/protocol/device-vectors.json"
```

The full check used an external build directory through `ESPHOME_WORK_DIR`.
It exited with code 0. Result lines:

```text
11 files already formatted
All checks passed!
Success: no issues found in 11 source files
190 passed in 63.80s (0:01:03)
190 passed in 63.09s (0:01:03)
PASS
PASS
PASS firmware bootstrap
PASS source-only release
PASS config warnings: new_warnings=0
PASS config warnings: new_warnings=0
PASS CMake toolchain: version=3.30.2
INFO Successfully compiled program.
PASS compile warnings: new_warnings=0
INFO Successfully compiled program.
PASS compile warnings: new_warnings=0
PASS CMake toolchain: version=3.30.2
PASS probe staged; no upload or device connection
INFO Successfully compiled program.
PASS compile warnings: new_warnings=0
NOT CHECKED public tree
```

The two timing variants and the unchanged probe compiled.
The different Python 3.12 run gave `190 passed in 64.56s (0:01:04)`.
`actionlint` and `cmp` each exited with code 0.
The two vector SHA-256 values stayed `b74cf28042f22e9bd85520a864f335e0f61fddbd99559ce458f78cd5b540bc89`.
Source, generated-source, and history Gitleaks checks reported `no leaks found`.

Forty numbered mutations each caused the necessary test failure.
The 24 native mutations compiled before their behavioral assertions stopped the tests.
Two header-contract mutations and 14 pipeline or Python mutations each caused a test failure.
The mutations include the checker URL, history flag, download failure, optional denylist, and local fallback.

### One public-data checker

The authoritative checker stays in the assist-live integration repository.
This repository has no copy, copied test suite, or checker license file.
The checker imports only Python standard-library modules. Its external commands are Git and Gitleaks.
CI supplies these tools. The actionlint installation stays at the shared, SHA-256-checked `1.7.12` release archive.

CI downloads only the checker file from integration `main` into `RUNNER_TEMP`.
A download failure stops CI. No second Git repository is necessary.
The CI command uses Python 3.14, history scanning, and the optional external denylist.
The download and authoritative check gave:

```text
PASS own Git root
PASS history secrets commits=11
PASS public data matches=0
```

The history count gives the number of commits for the refs at command time. It can change with the available refs.
The local privacy task uses the sibling checker when that file is available.
Without that sibling file, it reports `NOT CHECKED public tree`, as the complete check above did.
The different authoritative check command is:

```sh
uv run --no-project --python 3.14 python "$WORKSPACE/assist-live/tools/check_public_tree.py" --history --root . --private-denylist "$PRIVATE_DENYLIST"
```

Device trial not run: no test device at this time.

The ASD-STE100 check used an external checker:

```sh
python "$STE_CHECKER" docs/protocol.md docs/verification.md STRUCTURE.md THIRD_PARTY_NOTICES.md
```

Each file gave 0 findings and exit code 0.
The last authoritative privacy check gave the three `PASS` lines above.
The different literal self-check reported:

```text
publishable_files=72 denylist_matches=0 home_path_matches=0 private_ipv4_matches=0
```

## Public documentation checks

Record date: 2026-10-29 (UTC).

The `README.md`, `ARCHITECTURE.md`, and `SECURITY.md` files give the authenticated timing sender's behavior, not the earlier placeholder.
The example uses `assist_live_device`, `assist_live_hmac_key`, and `assist_live_server` secrets.
The compile fixture contains six fake values.
The dated probe record points to the current device timing document without changes to its historical findings.
External code citations use commit pins for ESPHome `2026.10.0`, ESP-IDF `5.5.6`, and the server protocol.

The source boundary, runtime behavior, and tests do not change with these documentation corrections.
No new code guard makes a mutation test necessary.
Device trial not run: no test device at this time.

Gate commands from the repository root use external work and denylist paths:

```sh
ESPHOME_WORK_DIR="$CHECK_TMP" PRIVATE_DENYLIST="$PRIVATE_DENYLIST" task check
python3 "$STE_CHECKER" README.md ARCHITECTURE.md SECURITY.md THIRD_PARTY_NOTICES.md docs/protocol.md docs/research/q1-device-probe.md docs/verification.md
python3 "$PUBLIC_TREE_CHECKER" --root . --private-denylist "$PRIVATE_DENYLIST"
git diff --check
```

The full task includes the Python `3.12` test run and the UDP, WebSocket, and probe compiles.
The different public-tree command is necessary when the sibling checker is not available to the task.

## Optional stereo microphone history

Record date: `2026-10-29` (UTC).

The default example keeps the physical microphone connections unchanged.
The optional example adds a public virtual microphone for VA only.
`docs/pre-roll.md` gives the configuration, RAM costs, timing limits, and device-test procedure.

The initial schema test stopped with:

```text
MultipleInvalid: extra keys not allowed @ data['pre_roll']
```

The native history test stopped at `snapshot includes detection-to-start bridge` before the queue implementation.
The total-history test stopped at `total history including bridge is capped at 1000 ms` before the 1000 ms limit.
The queue-time test stopped at `history-end delay is captured at the splice` before the diagnostic counters.

The test command gave:

```sh
uv run --locked pytest tests/test_pre_roll.py -q
```

```text
14 passed
```

These tests check schema limits, the wake-sound ID, stock source changes, and the resolved configurations.
The stock anonymous mute `actions` and `micro_wake_word` continue to select the physical microphone.
The native tests check stereo frame order, `ring wrap`, mute, turn selection, pacing, stalls, overflow, and queue time intervals.
The 1000 ms history test includes a 200 ms bridge and removes 200 ms from the oldest end.

Six scratch mutations compiled and stopped at named assertions:

| Changed decision | Assertion |
|---|---|
| Ignore write readiness | `full consumer gets no writes` |
| Ignore wake sound | `button and chime have no history` |
| Ignore mute clear | `mute clears and prevents retention` |
| Increase the backlog limit | `extra VA backlog is at most 256 ms` |
| Ignore total-history limit | `total history including bridge is capped at 1000 ms` |
| Ignore overflow count | `queue overflow is counted` |

The enabled compile command gave:

```sh
task compile-pre-roll
```

```text
PASS CMake toolchain: version=3.30.2
INFO Successfully compiled program.
PASS compile warnings: new_warnings=0
```

The complete repository acceptance command is `task check`.
It includes Python 3.12 tests, default and enabled firmware compiles, warning checks, and secret checks.
The enabled compile uses the example overlay and the fake compile-only secrets.
The default example stays off until a satisfactory device test.

No public API gives accurate VA ring occupancy.
The component limits the estimated increase in backlog to 256 ms and counts queue overflow.
The device test must examine queue time intervals and `passthrough_reached`, especially with history above 256 ms.
The public final-validation context connects only VA to the virtual microphone.
An ESPHome upgrade must give satisfactory resolved-config and generated-code results before use.

Device trial not run. These checks do not include a device connection or flash.

### Muted callbacks and short-lived wake arms

Record date: `2026-10-30` (UTC).

The adapter makes one 2048-byte `silence_` buffer during setup.
The native adapter test compiles the actual microphone implementation with the pinned public microphone header.
It counts C++ allocations during muted receive callbacks for 8, 1000, 2048, and 4096 input bytes.
Each handoff has at most 256 stereo frames. The test checks each byte for 0 and keeps the total byte count.

The initial counted-allocation test stopped at `muted real receive path allocates nothing`.
The initial expiry test stopped at `33 ms arm fails closed to no history`.
The timing test stopped at `timing event precedes the wake-sound delay`.
After the changes, the command gave:

```sh
uv run --locked pytest tests/test_pre_roll.py -q --tb=short
```

```text
15 passed
```

Two scratch mutations compiled and stopped at the named native assertions:

- A new `silence` vector in each callback: `muted real receive path allocates nothing`.
- A 1000 ms arm limit: `33 ms arm fails closed to no history`.

The enabled handler sends the timing event before the stock wake-sound interval.
The arm call is immediately before the native start request and does nothing when wake sound is on.
The native adapter accepts an arm at 32 ms and refuses it at 33 ms.
The turn log records the measured arm age and expiry.
The public VA interface supplies no start-origin token. It cannot close the remaining 32 ms interval.
`docs/pre-roll.md` gives that limit and its device-test requirements.

The full acceptance commands are `task check`, the canonical public-data check, the ASD-STE100 check, and `git diff --check`.
The canonical public-data check must run explicitly when the sibling checker is not available from a worktree.
No device connection or flash is part of these checks.

## Wake detection time before the wake sound

Record date: `2026-10-30` (UTC).

The default example and the pre-roll probe use one shared wake handler in `examples/wake-word.yaml`.
The timing `action` reads the device clock before the stock sound and its 300 ms interval.
The pre-roll overlay changes only the arm slot before the native start request.
The default arm slot does nothing.

The initial test stopped at `wake timestamp must precede the stock sound and delay`.
The resolved-config tests set the wake sound to `ALWAYS_ON`.
They compare the remaining handler with the actual pinned stock package, without the component.
The tests also check the default example, the pre-roll fixture, and the pre-roll probe.
A changed stock handler stops at `stock wake handler drift`.

Command:

```sh
uv run --locked pytest tests/test_probe_device.py tests/test_pre_roll.py -q
```

Result:

```text
70 passed
```

Two isolated configuration mutations stopped at these assertions:

- Timing after the stock sound interval: `wake timestamp must precede the stock sound and delay`.
- An unrelated `delay: 1ms` in the shared handler: `stock wake handler drift`.

The full-config test removes only the specified timing `action` and arm slot after the stock-equality check.
The test compares all other configuration differences.
The transport probe keeps its different protocol and unchanged stock handler.

The acceptance commands are `task check`, the canonical public-data check, the ASD-STE100 check, and `git diff --check`.
The compile checks include the default transports, the pre-roll fixture, and the transport probe.
The pre-roll probe also has an isolated compile check with fake external secrets.
The warning check refuses new compiler warnings.

The GitHub Actions workflow runs `task config compile compile-pre-roll` with the managed CMake checks.
The default and pre-roll fixtures include the shared wake package, so no other compile target is necessary.
CI parity tests check the pre-roll target, its warning check, its generated-source `Gitleaks` command, and the toolchain check order.
The workflow also prints the SHA-256 of the downloaded public-data checker before use.
The isolated command test uses the actual `sha256sum` program and checks that digest.

Command:

```sh
uv run --locked pytest tests/test_ci.py -q
actionlint
```

Result: `35 passed`. The workflow syntax check gives exit code 0.
Without the hosted pre-roll target, the parity test stops at `CI must compile the optional pre-roll configuration`.
A scratch mutation that removes this target gives the same failure.
A second scratch mutation removes the checksum output, and three isolated command tests stop at their digest assertions.

Device trial not run. No device connection or flash is part of these checks.

## Shared microphone history vectors

Record date: `2026-10-30` (UTC).

The shared fixture contains four server vectors. The two added `mic_open` events
use integer `pre_roll_ms` values of `500` and `0`.
The fixture SHA-256 is `c75ff4fee73ce8e2f5528583b6e1ebd2699c31cedf42eb77d470c2dfbbbe0487`.
Earlier digest values in this record identify earlier fixture bytes.

Before the fixture update, the regression command gave three failures:

```sh
uv run --locked pytest tests/test_event_vectors.py -q -k 'shared_vector_digest or pre_roll_vectors'
```

```text
FAILED tests/test_event_vectors.py::test_shared_vector_digest_matches_protocol
AssertionError: missing mic_open vector with pre_roll_ms=500
AssertionError: missing mic_open vector with pre_roll_ms=0
3 failed, 24 deselected
```

After the update, the command gave:

```sh
uv run --locked pytest tests/test_event_vectors.py -q -k 'cpp_and_server or shared_vector_digest or pre_roll_vectors'
cmp tests/fixtures/device-vectors.json "$WORKSPACE/assist-live-server/protocol/device-vectors.json"
```

```text
4 passed, 23 deselected
```

The `cmp` command gave exit code 0.
The native harness calls the actual canonical encoder and signed-event encoder for each vector.
Python independently checks each HMAC-SHA256 digest. The native HMAC callback
checks the key and canonical bytes before it supplies that digest to the encoder.
The harness compares the complete packet bytes and keeps the digest-clear and signing-failure assertions.
It does not run the device's mbedTLS implementation.

One scratch mutation removed `pre_roll_ms` data from the canonical bytes.
It compiled, then stopped at `canonical_event(argv[4], event) == expected_body`.
The unchanged encoder gave satisfactory results for all four vectors.

The acceptance gate commands are:

```sh
ESPHOME_WORK_DIR="$CHECK_TMP" PRIVATE_DENYLIST="$PRIVATE_DENYLIST" task check
python3 "$PUBLIC_TREE_CHECKER" --root . --private-denylist "$PRIVATE_DENYLIST"
python3 "$STE_CHECKER" docs/protocol.md docs/verification.md
git diff --check
```

The full task includes the Python 3.12 suite and the default, WebSocket,
history-enabled, and probe firmware compiles. These are compile-only checks.
No device connection or flash is part of this vector check.

## Logical microphone turn boundaries

Record date: `2026-10-30` (UTC).

The pinned VA can finish a response without stopping its microphone sources.
An enabled source does not forward the next start to the virtual microphone.
Thus, source start/stop alone left history measurements and replay state from a previous turn.
The component uses logical turn boundaries and keeps the stock source count unchanged.
See [logical turn boundaries](pre-roll.md#logical-turn-boundaries) for the sources and signal order.

The paired wake calls select history before and after the synchronous wake request.
Replay waits for the public STT-start signal on all turns.
The detection-to-gate limit is 1000 ms, not the previous 32 ms detection-to-microphone-start interval.
STT end finishes the turn one time and clears remaining queued PCM.
An unarmed turn reports 0 history.

The initial native regression command was:

```sh
uv run --locked pytest tests/test_pre_roll.py::test_native_microphone_adapter_callback_allocations -q
```

It stopped at `logical turn hooks are required for retained sources`.
Other initial checks stopped at `on_start: stock actions unchanged and lifecycle action last` and these native assertions:

- `delayed on_end cannot reassign the next turn timing event`.
- `follow-up timing event reports zero history`.
- `mute preserves history already sent this turn`.
- `running VA cannot accept delayed wake history`.

The native harness uses the actual component, buffer, timing-event queue, and pinned `MicrophoneSource` implementation.
It checks two usual turns without a source stop, stereo sample order, the replay gate, inter-turn audio, and an unusual stop.
The configuration test removes only the paired wake calls, then compares the result with stock.
The default post-start slot is a no-op. The default example has no microphone history.

Six scratch mutations compiled, then stopped at these assertions:

1. Bypass the replay gate: `nothing delivered before STT replay gate`.
2. Keep inter-turn audio queued: `inter-turn live frames have no queue delay`.
3. Remove the summary: `exactly one summary per logical turn`.
4. Remove the delayed-end guard: `delayed on_end cannot reassign the next turn timing event`.
5. Remove the unarmed-start call: `follow-up timing event reports zero history`.
6. Remove the public `IDLE` guard: `running VA cannot accept delayed wake history`.

Command:

```sh
task lint typecheck unit
```

Result:

```text
12 files already formatted
All checks passed!
Success: no issues found in 12 source files
213 passed
```

The ordered acceptance commands are:

```sh
ESPHOME_WORK_DIR="$CHECK_TMP" PRIVATE_DENYLIST="$PRIVATE_DENYLIST" task check
UV_PROJECT_ENVIRONMENT="$CHECK_TMP/venv312" uv run --locked --python 3.12 pytest tests/ -q
python3 "$STE_CHECKER" docs/pre-roll.md docs/verification.md
python3 "$PUBLIC_TREE_CHECKER" --root . --private-denylist "$PRIVATE_DENYLIST" --history
git diff --check
```

Compile checks include the default transports, the pre-roll fixture, and the probes with pinned CMake `3.30.2`.
Device trial not run. No device connection or flash is part of these checks.

## Optional diagnostic entities

Record date: `2026-11-01` (UTC).

The component has optional public sensor and binary-sensor entities.
All entity categories default to `diagnostic`.
The default example has no diagnostic entities from this component.
The opt-in pre-roll example and compile fixture configure the same entities.
See [diagnostic values and limits](diagnostics.md) for units, counter meanings, and publication intervals.

Logical turn finish saves a snapshot before buffer cleanup.
Only the main loop publishes it.
Counters and WebSocket connection state publish at most one time each second.
Per-turn numeric sensors default to `force_update: true` for equal history results.
An unreached timing point gives an unknown value.

The shared PCM push helper keeps the previous `IDLE` and active paths unchanged.
Pacing, lookback length, and the 256 ms backlog rule do not change.

The initial tests gave these results:

```sh
uv run --locked pytest tests/test_diagnostics.py -q
uv run --locked pytest tests/test_event_vectors.py -q -k runtime_keeps
```

```text
5 failed, 1 passed
FAIL missing diagnostic snapshot and publish schedule
1 failed, 26 deselected
sender diagnostics must distinguish writes from confirmations
```

A subsequent initial history check stopped at `identical completed-turn values retain history updates`.
The native, resolved-config, lifecycle, and sender command then gave `29 passed`.
The complete unit suite contains 221 tests.

Seven scratch mutations stopped at these assertions:

1. Replace history with 0: `snapshot counts history sent`.
2. Keep a consumed snapshot pending: `one publication per completed turn`.
3. Decrease the counter interval: `counter publication limited to one second`.
4. Remove the pong increment: `confirmed counts matching pongs only`.
5. Remove the UDP write increment: `sent counts successful event writes only`.
6. Remove the finish snapshot: `one fresh entity snapshot per completed turn`.
7. Accept UDP connection claims: `DID NOT RAISE` at the named transport requirement.

The six native mutations compiled before their behavioral failures.
The configuration mutation used the actual public schema.
The main-loop tests use the actual component, buffer, sender, and pinned `MicrophoneSource` implementation.
Test entities stop if publication occurs without the main-loop call.

The acceptance commands are:

```sh
ESPHOME_WORK_DIR="$CHECK_TMP" PRIVATE_DENYLIST="$PRIVATE_DENYLIST" task check
UV_PROJECT_ENVIRONMENT="$CHECK_TMP/venv312" uv run --locked --python 3.12 pytest tests/ -q
python3 "$STE_CHECKER" docs/diagnostics.md docs/verification.md STRUCTURE.md
python3 "$PUBLIC_TREE_CHECKER" --root . --private-denylist "$PRIVATE_DENYLIST" --history
git diff --check
```

The compile targets include default UDP, default WebSocket, pre-roll, and the transport probe.
An isolated pre-roll probe compile uses WebSocket diagnostics and fake external compile values.
Each compile uses the pinned CMake `3.30.2` check and the `new_warnings=0` requirement.
No device access, flash, or upload is part of these checks.

## Change-only counter publication

Record date: `2026-11-01` (UTC).

The counter publisher samples at most one time each second.
It publishes only changed values, the first values after boot, and entities with no state.
The connection binary sensor follows the same rule.
The publisher compares counter integers before conversion to sensor floats.
Completed-turn measurements continue to publish one time for each finished turn.

The component uses public `EntityBase::has_state()` for missing state.
It does not add an API reconnect callback.
The pinned API sends current entity states to each client after its state subscription.
See [diagnostic publication and reconnect](diagnostics.md#counters-and-transport-state) for the public interfaces and sources.

Initial regression command:

```sh
uv run --locked pytest tests/test_diagnostics.py::test_native_diagnostic_snapshot_and_publish_schedule -q
```

The native program compiled, then stopped at `unchanged counters and connectivity stay silent across many seconds`.
The repaired publisher gave `9 passed` in the diagnostic and microphone tests.
The native tests also check initial 0 and binary off, and a changed sample in less than one second.
They check missing state and counters above float integer precision.
An isolated mutation removed the two change checks.
It compiled, then stopped at the same named assertion.

The `EXPIRED_GATES` argument has a one-line comment that identifies its snapshot source.
The cosmetic `force_update` schema-visibility nit is a follow-up because its formatted repair is not one line.
Pacing, history length, and the 256 ms backlog rule do not change.

The acceptance commands are:

```sh
ESPHOME_WORK_DIR="$CHECK_TMP" PRIVATE_DENYLIST="$PRIVATE_DENYLIST" task check
UV_PROJECT_ENVIRONMENT="$CHECK_TMP/venv312" uv run --locked --python 3.12 pytest tests/ -q
python3 "$STE_CHECKER" docs/diagnostics.md docs/verification.md
python3 "$PUBLIC_TREE_CHECKER" --root . --private-denylist "$PRIVATE_DENYLIST" --history
git diff --check
```

The compile targets are default UDP, default WebSocket, pre-roll, and the two probes.
Each compile uses CMake `3.30.2` and the `new_warnings=0` requirement.
No commit, device access, flash, or upload is part of this repair.

## Replay admission with microphone buffer feedback

Record date: `2026-11-01` (UTC).

The optional `pre_roll.buffer_feedback` setting defaults to `false`.
The default path keeps the elapsed-time credit rule and compiles with stock ESPHome 2026.10.0.
The public `VoiceAssistant::get_microphone_buffer_free()` interface is necessary for the enabled path.
The pinned configuration interface cannot find C++ members. A missing getter stops C++ compilation.
See [microphone history configuration](pre-roll.md#configuration) for the requirement.

The main loop sends each audio unit only with 256 ms of free space plus that unit in each VA buffer.
The maximum replay rate stays 2x. The API readiness check stays unchanged.
The buffer and adapter use one arm-expiry constant.

Initial regression command:

```sh
uv run --locked pytest tests/test_pre_roll.py -k 'adapter or feedback_option' -q --tb=short
```

The initial adapter stopped at `enabled option uses actual buffer feedback`.
The initial configuration checks rejected `buffer_feedback` or had no default value.
The native, fallback, and generated-define checks then gave `8 passed`.

The native model uses the actual adapter, numbered stereo frames, a fake VA, and controlled drain.
With ideal drain, replay gets to pass-through near one history interval after the gate.
A stall stops admission before the reserve. Replay resumes without missing or duplicate samples.
Real-time drain keeps the reserve. The unchanged native buffer tests check the fallback path.

Resolved-config and generated-code tests check the omitted, `false`, and `true` option values.

Four isolated mutations compiled, then stopped at named assertions:

1. Remove the reserve: `feedback preserves 256 ms per-channel reserve`.
2. Remove the rate limit: `feedback replay is limited to twice real time`.
3. Read free space in the audio callback: `feedback is read only from the main loop`.
4. Use fallback credit with the option on: `ideal drain catches up in one history length instead of fallback credit`.

Acceptance commands:

```sh
ESPHOME_WORK_DIR="$CHECK_TMP" PRIVATE_DENYLIST="$PRIVATE_DENYLIST" task check
UV_PROJECT_ENVIRONMENT="$CHECK_TMP/venv312" uv run --locked --python 3.12 pytest tests/ -q
python3 "$STE_CHECKER" docs/pre-roll.md docs/verification.md
python3 "$PUBLIC_TREE_CHECKER" --root . --private-denylist "$PRIVATE_DENYLIST" --history
git diff --check
```

Compile targets include the default transports, pre-roll without feedback, and the two probes on the stock pin.
An isolated configuration enables feedback with a local `voice_assistant` override that supplies the getter.
This override is not a repository or CI dependency.
Each compile must give `new_warnings=0` for the component.
No device access, flash, or upload is part of these checks.

## Measured default history length

The default `pre_roll.length_ms` changes from 250 ms to 200 ms.
The example overlay and `docs/pre-roll.md` use the same value.
A test makes sure that the schema default is 200 ms.

Device test results with one speaker, with beam search for the server `final` transcript:

- With 450 ms of history, 9 of 11 transcripts started with more words from the end of the wake word.
- An offline crop of 22 recorded turns gave clean transcripts with 266 ms of history or less.
  The first command word went missing only with 91 ms of history or less.
- With 200 ms, the device sent 216 to 232 ms of history in each turn.
  All 13 turns gave the clean command.
  Three of these turns had no pause after the wake word.

Other speakers can make a different value necessary.
The checks are the repository unit tests, the configuration and compile targets of `task check`, and STE on the changed documents.

## Reply-window wake sensitivity

Date: 2026-11-20 (UTC).

The shared overlay uses the stock Very sensitive cutoffs during replies and standalone announcements.
After playback ends and VA goes to `IDLE`, the window continues for 1000 ms.
A follow-up listening turn releases the previous reply. A new announcement starts a new window.

The current sensitivity option applies again at the end, also after a select change during the window.
The Stop word model, timer functions, mute, and stock stop-on-wake branch stay unchanged.
Each cutoff change logs the model, integer cutoff, and `reason`.

The media-player state subscriber attaches one time from the initial select value.
The stock media and boot `actions` stay unchanged.
One restartable script supplies the tail. It waits for VA only after playback ends.
The pinned VA `on_idle` fires only in continuous mode, not at each usual `IDLE` change.
If the wait continues for 30 s, the script logs the timeout and uses the selected cutoffs again.

The initial targeted suite gave `12 failed` on the base firmware because the policy and configuration were missing.
The completed targeted suite gave `14 passed`.
The tests compile the actual policy and resolved select, state, cutoff, and timer lambdas.
They check the tail boundary, select changes, Very sensitive, mute preservation, follow-up listening, announcements, `millis()` rollover, and the bounded wait.
They compare the local cutoff table with the resolved stock mapping.

Multiple select changes keep one state subscriber and one log for each model at each cutoff change.
A changed subscriber guard compiles, then stops the callback-count assertion.

Three isolated changes compiled and stopped named tests:

- No cutoff change at the end: `test_native_reply_wake[window_start_end]`.
- No tail: `test_native_reply_wake[tail_1000_ms]`.
- Constant cutoff at the end: `test_native_reply_wake[select_inside_window]`.

Acceptance commands, each with the external `idle-run.sh` wrapper:

```sh
task check
python3 "$PUBLIC_TREE_CHECKER" --root . --history --private-denylist "$PRIVATE_DENYLIST"
python3 "$STE_CHECKER" README.md ARCHITECTURE.md docs/verification.md
git diff --check
```

The mandatory gate includes Python 3.14 and 3.12, all compile targets, and the component warning checks.
The canonical privacy checker also runs directly because a worktree does not necessarily have the adjacent integration checkout.

Result: `task check` exited 0. Python 3.14 and 3.12 each gave `240 passed`.
UDP, WebSocket, pre-roll, and the transport probe each gave `new_warnings=0`.
The canonical privacy check gave `PASS public data matches=0` with history and the private denylist.

The private probe keeps 200 ms of history, buffer feedback, environment-based API encryption, and ESPHome OTA.
The probe image stays external to the repository. No upload, device access, or audio playback is part of this change.
Native tests and compilation do not prove device wake precision or the `false-accept rate`.

Design source: [assist-live `docs/design.md`, Satellite pre-roll, Wake word during a reply](https://github.com/legion-works/assist-live/blob/main/docs/design.md#satellite-pre-roll).

## Reply wake restart and 2000 ms tail

Date: 2026-11-20 (UTC).

`ReplyWakeWindow::REPLY_TAIL_MS` supplies the 2000 ms tail to the policy and the YAML timer.
A named wake during VA reply playback stops the reply and starts a new wake turn after VA goes to `IDLE`.
The stock phase must be replying, VA must run, and the media player must announce.
The other busy states keep the stock stop-only branch.
Stop, timer, mute, and standalone announcement decisions stay unchanged.

The reply-stop wait has a 500 ms limit. A timeout logs the failure and does not start a new turn.
Stop or mute during the wait cancels the pending request and its history.
Error and disconnect also cancel it. A second named wake does not queue one more request.

The timing event comes first. Each restart logs `detection_to_idle_ms` and `detection_to_start_ms`.

The new turn keeps the lookback before detection and the bridge through stop and start.
The requested microphone stop keeps the pending capture while the physical wake detector keeps capture active.
The pre-start arm uses the initial detection time without selecting history again.
The same 1000 ms total limit applies, with counted removal from the oldest end.
`pre_roll_ms` counts only history actually sent to VA.

RED on the previous firmware found the 1000 ms tail, missing restart, and missing stop-to-start history functions.
The targeted GREEN suite gave `31 passed`.
Native tests use a 300 ms stop interval and numbered stereo frames, with short and 900 ms lookbacks.
They prove continuous ordering at detection and start, and the total history limit with counted removal.
Resolved-config tests compare the complete handler with pinned stock after they check only the documented differences.

Three scratch changes compiled, then stopped named tests:

- Tail back to 1000 ms: `test_native_reply_wake[tail_2000_ms]`.
- No `IDLE` wait: `test_reply_stop_then_start[reply]`.
- No pending history: `test_native_microphone_adapter_callback_allocations[False-False]`.

Review found a missing test for applying cutoffs at the 30 s VA wait timeout.
The callbacks harness runs the actual recovery lambda while VA stays busy.
It checks selected cutoffs before the tail interval, one expiry warning, and one cutoff log for each model.
The subsequent tail step must not log the same changes again.
The config test also checks these complete steps.

The reviewer's omitted cutoff update gave `2 passed` with the previous tests.
With the new tests the same change gives `2 failed`: the native timeout assertion and the config assertion.
The reply-window test module gives `15 passed` after this test-only repair.
The firmware source and the private images do not change for this repair.

Acceptance uses `task check`, the canonical public-tree checker with history and the private denylist, STE, and `git diff --check`.
Each command uses the external `idle-run.sh` wrapper.

Result after the review test repair: `task check` exited 0.
Python 3.14 and 3.12 each gave `252 passed`.
UDP, WebSocket, pre-roll, and the transport probe each gave `new_warnings=0`.
The canonical privacy check gave `PASS public data matches=0` with history and the private denylist.

The private probes keep the previous settings and ESPHome OTA. The second private variant changes only the lookback to 800 ms.
No upload, device access, or audio playback is part of these checks.
Native tests do not prove capture continuity or acoustic results on a device.

Design source: [assist-live `docs/design.md`, Satellite pre-roll, Wake word during a reply](https://github.com/legion-works/assist-live/blob/main/docs/design.md#satellite-pre-roll).

## Bounded reply-check loop and default-off options

Date: 2026-11-20 (UTC).

One device window stayed open through the next listening turn.
The previous script made only one timed close check. If that check ran before the deadline, it left the low cutoff active without a retry.
The scheduler used `millis_64()` while the policy used `millis()`.
On the pinned platform these use different clocks. The device log does not show the closing check time.

The playback falling edge starts the 2000 ms tail, regardless of VA state.
An active tail checks and applies cutoffs at 25 ms intervals with the scheduler's `millis_64()` clock.
A new listening turn does not move the deadline. A new announcement replaces it.
The software bound is 2000 ms plus one check interval, with scheduler latency.
The implementation does not wait 30 s for VA.

`assist_live_reply_window` and `assist_live_reply_restart` each default to `'false'` in the shared handler, base example, and pre-roll overlay.
Config-time includes do not load disabled packages. Shared fragments keep one stock handler body.
With the two options off, tests remove the timing and two arm slots, then compare the complete handler with pinned stock.
Tests also check each enabled option independently and the combination.

The post-chime check includes timer and announcement state.
Native cases start a timer or a new announcement during the chime and check that VA does not start.
The cases also check that cancellation clears pending history.
The window tests include a check before the deadline, different clocks, a new turn in the tail, and VA that stays busy.

RED on the previous commit gave `8 failed, 1 passed` for the new checks.
The first targeted GREEN suite gave `36 passed`.
The default-off checks include the base and pre-roll configurations and all repository entry examples.
The pre-roll compile gate explicitly enables the two options, while the base transport gates check the defaults.

Current device checks usually give no detection for a wake word in the middle of a reply.
With 2 s or more of reply left, the detector accepted 0 of 4 cases.
Timer rings and device sounds also open an enabled window because they use announcement playback.
Keep the two options off until device tests give satisfactory results.

Acceptance uses `task check`, the canonical privacy checker with history and the private denylist, STE, and `git diff --check`.
All commands use the external `idle-run.sh` wrapper.
The private 200 ms probe enables the two options explicitly and keeps ESPHome OTA and environment-based API encryption.
No upload script, device access, or audio playback is part of this change.

Result: `task check` exited 0. Python 3.14 and 3.12 each gave `267 passed`.
UDP, WebSocket, opt-in pre-roll, and the transport probe each gave `new_warnings=0`.
The canonical privacy checker gave `PASS public data matches=0` with history and the private denylist.
The private probe compiled with `new_warnings=0`. Resolved length was 200 ms and the two options were `'true'`.

Design source: [assist-live `docs/design.md`, Satellite pre-roll, Wake word during a reply](https://github.com/legion-works/assist-live/blob/main/docs/design.md#satellite-pre-roll).

## Review repairs: missing buffer, late chime check, timer during a restart

A review found four problems in the pre-roll and reply-restart paths.
On the previous code, the adapter tests stopped at the compilation of the new count function. Thus that run did not show the adapter behavior.
The timer case gave a test failure on the previous code. Scratch mutations show the adapter behavior failures.

If the history buffer allocation is not satisfactory, the component does not call `mark_failed()`.
ESPHome does not call `loop()` for a component with that mark, and VA waits in `STARTING_MICROPHONE` for `is_running()` without a time limit.
At this time, the component starts the physical microphone, sends its audio directly, logs one warning, and counts each start without history.
The same rule applies when the PCM format check is not satisfactory.
A native test uses an allocator that gives no memory. VA gets `is_running()` after one loop, and VA gets the live frames in order on the two channels.

With the wake sound on, a reply restart gets no history.
The check after the chime thus does not use the 1000 ms detection-to-start limit.
Without the wake sound, the limit stays.
A native test uses a 480 ms stop wait, the 300 ms chime, and a 250 ms interval without main-loop operation. The check occurs 1030 ms after detection.

During a pending restart, a wake word at this time stops a ringing timer, as in the stock timer branch.
It also cancels the pending restart, because a stock wake word on a ringing timer starts no turn.
The resolved-config test compares the new branch with the pinned stock timer branch.

A ThreadSanitizer test runs the capture callback in a second task while the main task runs the turn hooks.
It checks that the two channels stay aligned and that frames stay in order between turn boundaries.
A reply-restart case sends a VA error during the stop wait. The error cancels the restart and clears its history, as documented.
A device test must show if HA sends an error for the stopped reply pipeline.

RED on the previous code gave a compile failure for the adapter tests and a failure for the timer case.
The error case was satisfactory on the previous code, because it tests documented behavior.
Five scratch mutations each gave a test failure.
The mutations are:

- `mark_failed()` on a missing buffer.
- The age limit with the wake sound on.
- No cancel after the timer stop.
- No lock in the capture callback.
- No cancel on a VA error.

Result: `ruff check`, `ruff format --check`, and `mypy` exited 0.
`pytest tests/` gave `269 passed, 4 deselected`. The 4 tests that did not run use ESPHome code generation. The host did not let it run at test time.
ESPHome compiles did not run. Run `task compile`, `task compile-pre-roll`, and `task compile-probe` before a release.

Without the history buffer, a wake word during a reply did not start a new turn.
The component had no request. Thus the start check refused the turn after the reply stopped, or the 500 ms wait expired.
At this time, the component keeps the request without the buffer, and the new turn starts without history, as with the wake sound on.
A native case with no buffer stops the reply and starts the turn with `pre_roll_ms` 0, also 1030 ms after detection.
On the previous code, this case gave the failure `idle VA can start the reply turn without the buffer`.
The scratch mutation that stops `capture_reply_wake()` early without the buffer gave the same failure.

The adapter and reply-restart tests gave `24 passed`. `ruff check`, `ruff format --check`, and `mypy` exited 0.

## Correction: compiles for the pre-roll repairs (2026-11-21)

The record for the pre-roll repairs says that the compiles did not run.
It also says that 4 code-generation tests did not run.
These checks ran in the complete `task check` before the push.
The `pytest` run gave `273 passed` on Python 3.12 and on Python 3.14.
This count includes the 4 code-generation tests.
The four compile targets and the two configuration targets gave `new_warnings=0`.

## Probe and release tool repairs (2026-11-27)

An audit and a security review found problems in the probe tool and the release checks.
This record gives the safeguards and the test results.

The probe refuses a report path if the report or its `.events.jsonl` file is an input or a trial record.
The inputs are the secrets file and the sample file. The trial records are the packet log and the salt.
The probe compares paths, and it also compares the device and inode numbers of the files.
Thus a second name for one of these files gets the same refusal.

The first check occurs before the probe reads or makes a file.
The names of the trial records contain the run identifier, which is in the secrets file.
Thus the first check refuses each `q1-<32 hex>.jsonl` and `q1-<32 hex>.salt` name in the secrets directory.
The probe opens each report file without truncation and compares it with the inputs and the trial records again.
It truncates and writes the file only after that check.

If the probe cannot parse the secrets file, the error gives only the file and the line number.
This rule applies to each error from the parser and from the value constructors.
The new error does not include the first error, and the probe writes no traceback.
An incorrect `assist_live_server` value gives an error without the value.

The two release workflows run `check_release.py` with `uv run --locked`.
The locked environment supplies PyYAML.

CI downloads the public-tree checker from a pinned commit.
CI compares the SHA-256 digest of the file with a pinned value before it runs the file.

The source-only check copies each archive member to a temporary file in 64 KiB parts.
A member that is larger than 1 GiB gives the refusal `archive member size limit`.
One release file and its nested archives have a total limit of 4 GiB and 10,000 entries.
The refusals are `archive expansion limit` and `archive entry limit`.
The check stops the release file at the first total refusal.

The new tests gave failures on the previous code and are satisfactory on the new code.
Scratch mutations of each safeguard gave test failures.

Result: `ruff format --check`, `ruff check`, `actionlint`, and `mypy` exited 0.
`pytest` gave `309 passed` on Python 3.14 and on Python 3.12.
The event vectors, the bootstrap check, the source-only check, and the two Gitleaks checks were satisfactory.
ESPHome configuration checks and compiles did not run. Run `task config`, `task compile`, `task compile-pre-roll`, and `task compile-probe` before a release.

## Release check: archive headers and files with two archive formats (2026-11-27)

A review of the release checks found problems in the archive check.
This record gives the new behavior and the test results.

The source-only check examines each archive format that it finds in a file.
A finding in one format gives a refusal.

The check counts the archive headers before it reads a member.
For a zip archive, the check reads the central directory one entry at a time.
It counts each entry and the declared size of each member against the limits of the release file.
This occurs before `zipfile` reads the central directory.

The check also examines the `extra` fields of each entry.
An entry with more than 64 `extra` fields gives the refusal `archive header limit`.
An entry with more than one ZIP64 field gives a refusal.
A field that is longer than the `extra` data also gives a refusal.

For a tar archive, the check first reads all headers. Then it reads the headers again with the members.
Each 512-byte header counts as an entry. This includes the pax and GNU extended headers.
The declared size of each member counts against the limit, for all member types.

The check also counts each byte of the uncompressed stream that the tar reader reads or skips.
This count has the limit of the release file. The check examines it before each read and before each skip.
A member with more than 16 headers gives the refusal `archive header limit`.

The ZIP central directory and the TAR headers have a limit of 64 MiB for each release file.
The check examines the size of each header read before the read.
The refusal is `archive metadata limit`.
A zip archive with only headers and 60,000 empty members stops at `archive entry limit`.
The peak memory of that check was less than 4 MiB.

The check examined the `git archive` outputs of this repository in the tar, tar.gz, and zip formats.
The previous code and the new code gave no findings.
The check reads a tar archive two times. Thus the check decompresses a compressed tar archive one more time.

The new tests gave failures on the previous code and are satisfactory on the new code.
A scratch mutation of each safeguard gave test failures.

Result: `ruff format --check`, `ruff check`, `actionlint`, and `mypy` exited 0.
`pytest` gave `324 passed` on Python 3.14 and on Python 3.12.
The event vectors, the bootstrap check, the source-only check, the two Gitleaks checks, and the public-tree check were satisfactory.
ESPHome configuration checks and compiles did not run. Run `task config`, `task compile`, `task compile-pre-roll`, and `task compile-probe` before a release.

## Release check: compressed input and extended tar records (2026-11-27)

The archive check counts each byte that the tar decoder and the zip member reader read from the file, before decompression.
This count includes the format probes, the two reads of a tar archive, the compressed data of each zip member, and the nested archives.
It does not include each read of the zip directory before the member reads.
One release file has a limit of 256 MiB for this count. The refusal is `archive input limit`.
The check of a release archive of this repository reads less than 8 MiB.

Before the tar check opens a compressed file, the check examines the compressed streams.
A file with more than 16 streams gives the refusal `archive compression limit`.
A gzip name, comment, or `extra` field that is longer than 1 KiB gives the same refusal.
More than 4 KiB of padding bytes with the value 0 between or after gzip members also gives this refusal.
The tar check opens LZMA data only if the data starts with the xz magic number.
Thus a file of bytes with the value 0 is not decoded as many empty LZMA streams.

The check examines the size of each pax or GNU name header before `tarfile` reads the payload.
A payload that is larger than 16 KiB gives the refusal `archive metadata limit`.
This check occurs on each open of the archive, also on the format probe.

`tarfile` copies the global pax records into each member that follows them.
It also copies them for each local pax header.
The check counts each of these copies as metadata, with 64 bytes more for each record.
The refusal is `archive metadata limit`.
The global record of a `git archive` tar output is small, and it does not cause a refusal.

A pax or GNU name payload of 512 bytes does not count as a header.
Each header counts as an entry, also an extended header.

The check examined the `git archive` outputs of this repository in the tar, tar.gz, and zip formats.
It also examined the tar output with bz2 and xz compression.
The previous code and the new code gave no findings.

The new tests gave failures on the previous code and are satisfactory on the new code.
A scratch mutation of each safeguard gave test failures.
We measured the stream and extended-header refusals of the tests with the default limits.
Each of these refusals occurred in less than 0.1 seconds.
The peak of the Python memory allocations that `tracemalloc` recorded for each of these refusals was less than 1 MiB.
This value is not the memory of the process.

## Release check record correction: zip reads and test counts (2026-11-27)

This record corrects the record "Release check: compressed input and extended tar records" above.

The input count includes all file reads of `zipfile.ZipFile`, because `ZipFile` reads through the counting reader.
These reads include the end record and the central directory.
They also include the local header and the compressed data of each member that the check opens.

Before `ZipFile` opens the file, two steps read the file directly: the format probe and a walk of the central directory.
The probe `zipfile.is_zipfile` reads the end record.
The walk reads the end record and then the central directory entries one at a time.
These earlier reads do not go through the counting reader, so the input count does not include them.
The central directory size counts against the metadata limit before the entry walk.

The counts for the tests are from two different selections.
On the previous code, the selection of new tests gave `15 failed, 7 passed`.
On the new code, the complete `tests/test_release.py` file gave `118 passed` with CPython 3.14 and with CPython 3.12.

## Stop during a reply restart and turn diagnostics

The resolved wake handler test sends `Stop` during the chime in `IDLE`.
`Stop` cancels the pending restart without a new turn or a second chime.
Other cases check that `Stop` stops the voice assistant, an announcement, or a ringing timer.
The test compares the pending `Stop` branch with the stop steps from the pinned stock handler.
The test identifies a change to the mute condition in the copied branch.

The native microphone test ends an unarmed turn before the listening hook and checks that the replay gate is unknown.
It then calls the hook in an unarmed turn and checks that `replay_gate_delay_ms` is 0.
The native tests empty the replay queue without new audio input.
The tests check that audio must bypass the queue to set `passthrough_reached`.
The component continues to count the muted frames that it sends.

At base `783dae5`, three selected tests gave unsatisfactory results.
The handler started a new turn. The snapshot set `passthrough_reached` when the queue became empty.
The microphone reported a replay gate before the listening hook.

The tests found the two mutations at the same assertions.
One change let `Stop` start a turn in `IDLE`. The other set `passthrough_reached` when the replay queue became empty.
These checks use native C++ and resolved YAML. They do not use a device.

## Stop during a reply restart: record correction (2026-11-28)

This record adds the date and the accurate results to the record "Stop during a reply restart and turn diagnostics".
We made and checked the changes on 2026-11-27 and 2026-11-28 (UTC).
At base `783dae5`, the three selected tests gave `3 failed`.
After the change, the selected handler, diagnostics, and pre-roll tests gave `56 passed`.

The `Stop` mutation gave `1 failed` at the start count assertion. The pass-through mutation gave `1 failed` at the snapshot assertion.
The subsequent test of the copied branch found a changed announcement step: `1 failed`.
The full suites gave `351 passed` with CPython 3.14 and `351 passed` with CPython 3.12.
The four ESPHome compiles gave no new warnings.

## Public-tree check

CI downloads the public-tree checker from `main` in `legion-works/assist-live`.
The test runs the workflow command with a test download. It examines the history and denylist options that the checker gets.
The CI tests gave `37 passed`. `actionlint`, Ruff, and mypy gave exit code 0.

## Microphone reconnect and probe report files

The native tests disconnect the client during a command without an `on_end` event. The next command sends `mic_open` with or without a history buffer.
The probe refuses a report path that points to the research record or to the other report file.
The tests gave `8 passed` for the microphone and `85 passed` for the probe.
At the base revision and with the repair checks removed, the regression tests gave `10 failed, 2 passed`.
These checks did not build firmware for the device or connect to a device.

## Release file check

The check refuses ESP32-S3 factory images based on the bootloader header at `0x0`.
For ESP32 and ESP32-S2 images, the check examines the bootloader header at `0x1000` and the app partition.
The tests use synthetic headers and gave `124 passed`.
Removal of the check at `0x0` caused an ESP32-S3 test failure.

The check refuses Intel HEX files in TAR and ZIP archives.
It names component version mismatches in the build lock file.
The archive limits did not change.

## ESPHome 2026.11.1

The examples and compile fixtures keep the stock Voice PE package at `26.9.0` and use the ESPHome `2026.11.1` voice assistant.
The pre-roll adapter uses `AudioCapture` to send live PCM without a copy. It sends data with a value of zero during microphone mute.
The unit and native tests gave `351 passed` on Python 3.12 and on Python 3.14.
The UDP and WebSocket configurations and all four firmware builds gave no new warnings.
These checks did not use a device.

## Release image and build version checks

The source-only check reads the factory bootloader header at the offset for its microcontroller.
It knows three layouts: ESP32-S3 at offset `0x0`, and ESP32 and ESP32-S2 at `0x1000`, all with the partition table at `0x8000`.
A factory image for a different microcontroller, for example ESP32-C5 or ESP32-P4 with the bootloader at `0x2000`, gives no signature unless its file name identifies it.
It examines the `0xC00` bytes of the partition table at `0x8000` and reads app headers at the offsets in the table.
A candidate app and its bootloader must have the same microcontroller ID.
The check names each file that it refuses.
This check finds candidate firmware signatures. It does not identify which partition boots.

The compile check compares the ESPHome pin with the version in the build tree.
It reports a missing version or names a version that does not agree with the pin.

## Reply wake and microphone history host tests

On ESPHome `2026.11.1`, the host test selection gave `72 passed`.
The five new cases gave satisfactory results with unchanged firmware sources. Each test fault gave one failure in its new case.
The cases check playback start edges, reply cancellation, history handoff, and a second reply wake.
These checks did not build firmware or use a device.

## Example secrets: record correction (2026-11-29)

The statement in [Dependency sources](#dependency-sources) applies to the initial example.
In the current `examples/voice-pe.yaml`, the `assist_live` component reads `assist_live_server` as the timing server address.
It uses `assist_live_hmac_key` to sign timing events. This HMAC key is not the integration-access token.

## 2026-11-29 review follow-up: Stop during a reply restart and factory layouts

A review found that the native tests send `Stop` to the wake handler directly. On the device, the stock Voice PE package keeps the `Stop` model off until 1 s after an announcement starts and turns it off when announcements end, so a spoken `Stop` is usually not detected while a reply restart waits. The README and `docs/pre-roll.md` now state this limit. The reply restart option stays off by default and on the household image. The release image section now names the three factory layouts that the checker knows.

## Release and microphone regression checks

The release tests check a changed ESPHome pin, conflicting version definitions, and a data partition with an app image header.
The microphone test supplies PCM and then supplies an empty buffer in the same fallback turn.
The completed turn keeps `passthrough_reached` and `first_live_queue_ms`.
Each fault caused a test failure in an isolated copy. The production code did not change.
The release and pre-roll test files gave `173 passed` with unchanged production code.

## Wake sound hold and mute

Native tests use synthetic stereo PCM and a simulated clock. They check the mute interval, the 1000 ms and 1500 ms limits, and the media player state changes.
They also check an announcement tail, PCM after the wake sound, and cancellation during the hold.
The selected test files gave `225 passed`. Eighteen isolated code faults caused the expected test failures.
The Voice PE fixture with wake sound mute enabled compiled with ESPHome `2026.11.1`. The tests did not use a device.

## Wake sound microphone delay

Native tests compare PCM before, in, and after the unshifted and 300 ms mute intervals.
They check that replay waits for the end of the mute interval and for the speaker to be quiet.
They also check the 1000 ms and 1500 ms limits. The enabled Voice PE fixture compiled with ESPHome `2026.11.1`.
The selected test files gave `242 passed`. Five isolated code faults caused test failures.

## Continuous wake sound mute

In three Voice PE trials with the prior firmware, STT got no audio. One device log showed a 685 ms hold.
The server stopped input with `input_end_cause=stall` and no PCM bytes. Its no-audio limit is 600 ms.
The native regression uses the measured wake sound timing and opens the replay gate 14 ms after arm.
It checks for live PCM in 16 ms, less than 100 ms between audio outputs, and the correct mute interval.
The largest interval between audio outputs in this test was 16 ms. The enabled fixture compiled with ESPHome `2026.11.2`.

## ESPHome 2026.11.2 (2026-12-03)

The lock file and CI use ESPHome `2026.11.2`. The Voice PE package stays at `26.9.0`.
The clean build records ESP-IDF `5.5.6`, `micro-opus` `0.4.1`, and `esp-tflite-micro` `1.3.3~1`.

The test suite gave `429 passed` on Python `3.14.3` and `3.12.13`. This includes the native C++ tests.
The UDP, WebSocket, reply-wake pre-roll, and transport probe builds gave satisfactory results with no new warnings.
No test used a device.

## Wake sound and voice recognition (2026-12-06)

The offline test replayed 103 recorded commands from one Voice PE in a living room.
The same device recorded the chime. The server used the local `parakeet-tdt-0.6b-v2` recognizer and the `safe` turn rules.
Two tests used spoken commands on the device. These results apply to this test only.

The Voice PE audio processor did not remove the chime from the microphone signal.
Most of the chime energy was at 790–940 Hz, in the voice frequency range.
In the tests with a wait, the user spoke about 0.4 s after the chime ended.

The table gives the percentage of commands for which the transcript was the same as the command text.

| Offline test | Result |
|---|---:|
| No chime | 98.0 % |
| Chime in the audio, with a wait | 75.5 % |
| Chime in the audio, with words during the chime | 48–61 % |
| All chime samples set to `0`, with a wait | 89.2 % |
| All chime samples set to `0`, with words during the chime | 6–11 % |
| Chime 24 dB quieter, with words during the chime | 76.8 % |

With the wake sound on, stock ESPHome waited 300 ms, then started to listen without microphone history.
The chime filled the first part of the recording. Four of six commands did not give a satisfactory result in the stock device test.

The mute removed the first words when the user spoke during the chime. The start detector then missed the command.
The cancellation tests used an adaptive filter, fitted subtraction, notch filters, and a combination of these methods.
Cancellation gave no better results than the chime in the audio. The audio processor changed the chime differently in each turn.

The interval from the playback report to the chime in the microphone stream changed between builds. It was approximately 130–290 ms.
The recommended setup keeps **Wake sound** off and uses the LED ring as the listening signal.
The `wake_sound_mute` and `wake_sound_mute_delay_ms` options stay available, but are not recommended.

## ESPHome 2026.11.3 (2026-12-13 UTC)

The lock file and CI use ESPHome `2026.11.3`. The Voice PE package stays at `26.9.0`.
The [ESPHome changes](https://github.com/esphome/esphome/compare/2026.11.2...2026.11.3) do not change the audio, voice assistant, API, or core files in the review.
The new tag has the same source files and line numbers for microphone history.

The test suite gave `426 passed` on Python `3.14.3` and `3.12.13`. This includes the native C++ tests.
The UDP, WebSocket, reply-wake pre-roll, and transport probe builds gave satisfactory results with no new warnings.
The release check accepted the `2026.11.3` version in the build headers.
No check used a device or Home Assistant.
