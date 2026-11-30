import os
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[1]


def component_config():
    return {
        "id": "telemetry",
        "device": "satellite-compile-test",
        "hmac_key": "00" * 32,
        "server": "192.0.2.1",
        "transport": "udp",
        "media_player_id": "external_media_player",
        "pre_roll": {
            "id": "history_mic",
            "microphone": "i2s_mics",
            "wake_sound": "wake_sound",
        },
    }


def validate(config):
    from esphome.const import KEY_CORE, KEY_TARGET_FRAMEWORK, KEY_TARGET_PLATFORM
    from esphome.core import CORE

    from components.assist_live import CONFIG_SCHEMA

    CORE.data[KEY_CORE] = {
        KEY_TARGET_PLATFORM: "esp32",
        KEY_TARGET_FRAMEWORK: "esp-idf",
    }
    try:
        return CONFIG_SCHEMA(config)
    finally:
        CORE.reset()


def test_optional_pre_roll_accepts_physical_stereo_source_and_measured_default_length():
    result = validate(component_config())
    assert result["pre_roll"]["length_ms"] == 200
    assert result["pre_roll"]["wake_sound_mute"] is False


@pytest.mark.parametrize("length", [0, -1, 1001])
def test_pre_roll_refuses_length_outside_device_limit(length):
    from esphome import config_validation as cv

    config = component_config()
    config["pre_roll"]["length_ms"] = length
    with pytest.raises(cv.Invalid, match="length_ms"):
        validate(config)


@pytest.mark.parametrize("length", [1, 1000])
def test_pre_roll_accepts_length_boundaries(length):
    config = component_config()
    config["pre_roll"]["length_ms"] = length
    assert validate(config)["pre_roll"]["length_ms"] == length


def test_pre_roll_requires_wake_sound_reference():
    from esphome import config_validation as cv

    config = component_config()
    del config["pre_roll"]["wake_sound"]
    with pytest.raises(cv.Invalid, match="wake_sound"):
        validate(config)


def test_wake_chime_hold_refuses_a_lookback_outside_ring_capacity():
    from esphome import config_validation as cv

    config = component_config()
    config["pre_roll"].update(
        wake_sound_mute=True,
        announcement_speaker="announcement_resampling_speaker",
        announcement_player="external_media_player",
        length_ms=1001,
    )
    config["pre_roll"]["buffer_feedback"] = True
    with pytest.raises(cv.Invalid, match="length_ms"):
        validate(config)


@pytest.mark.parametrize("value", [None, 0, 125, 1000, -1, 1001, 1.5])
def test_wake_sound_mute_delay_range(value):
    from esphome import config_validation as cv

    config = component_config()
    pre_roll = config["pre_roll"]
    if value is not None:
        pre_roll["wake_sound_mute_delay_ms"] = value
    if value in (-1, 1001, 1.5):
        with pytest.raises(cv.Invalid, match="wake_sound_mute_delay_ms"):
            validate(config)
    else:
        expected = 300 if value is None else value
        assert validate(config)["pre_roll"]["wake_sound_mute_delay_ms"] == expected


@pytest.mark.parametrize("change", ["third", "channel", "id", "gain"])
def test_final_validation_refuses_stock_source_drift_without_partial_rewrite(change):
    import copy

    from esphome import config_validation as cv
    from esphome import final_validate as fv
    from esphome.config import Config

    from components.assist_live import validate_pre_roll

    config = component_config()
    sources = [
        {
            "microphone": "i2s_mics",
            "channels": [channel],
            "gain_factor": 1,
            "bits_per_sample": 16,
        }
        for channel in (0, 1)
    ]
    if change == "third":
        sources.append(copy.deepcopy(sources[0]))
    elif change == "channel":
        sources[1]["channels"] = [0]
    elif change == "id":
        sources[1]["microphone"] = "other_mic"
    else:
        sources[1]["gain_factor"] = 4
    before = copy.deepcopy(sources)
    full = Config()
    full["voice_assistant"] = {"microphone": sources}
    token = fv.full_config.set(full)
    try:
        with pytest.raises(cv.Invalid, match="unchanged stock two-channel VA sources"):
            validate_pre_roll(config)
        assert sources == before, "failure must not partially rewire either source"
    finally:
        fv.full_config.reset(token)


def test_native_pre_roll_history_and_pacing(tmp_path):
    from tests.event_vectors import COMPONENT, compiler, run

    executable = str(tmp_path / "pre_roll")
    run(
        [
            compiler(),
            "-std=c++17",
            "-Wall",
            "-Wextra",
            "-Werror",
            "-I",
            str(COMPONENT),
            str(ROOT / "tests/native/pre_roll.cpp"),
            "-o",
            executable,
        ]
    )
    assert run([executable]) == "PASS pre-roll\n"


@pytest.fixture(scope="module")
def native_audio_libs(tmp_path_factory):
    import hashlib
    import io
    import tarfile
    import urllib.request

    tmp_path = tmp_path_factory.mktemp("native-audio-libs")
    audio_ref = "e06373fa41529064cb852e2312a32a8148ddaaac"
    audio_root = tmp_path / f"esp-audio-libs-{audio_ref}"
    with urllib.request.urlopen(
        f"https://codeload.github.com/esphome-libs/esp-audio-libs/tar.gz/{audio_ref}",
        timeout=60,
    ) as response:
        archive = response.read(2_000_001)
    assert len(archive) <= 2_000_000
    assert hashlib.sha256(archive).hexdigest() == (
        "39ae71dd160e1f941c3881f707e97eff9998fc5a636ff2eb22f4e6be3ee03ea9"
    )
    with tarfile.open(fileobj=io.BytesIO(archive)) as source:
        source.extractall(tmp_path, filter="data")
    return audio_root


def build_microphone_adapter(tmp_path, flags, audio_root):
    from importlib import resources

    from tests.event_vectors import COMPONENT, compiler, native_json_include, run

    include = tmp_path / "include"
    for header in (
        "core/defines.h",
        "core/component.h",
        "core/helpers.h",
        "components/audio/audio.h",
        "components/switch/switch.h",
        "components/speaker/speaker.h",
        "components/voice_assistant/voice_assistant.h",
        "components/api/api_connection.h",
    ):
        path = include / "esphome" / header
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text('#include "pre_roll_host.h"\n')
    path = include / "esphome/components/microphone/microphone.h"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(
        resources.files("esphome")
        .joinpath("components/microphone/microphone.h")
        .read_text()
    )
    path.with_name("microphone_source.h").write_text(
        resources.files("esphome")
        .joinpath("components/microphone/microphone_source.h")
        .read_text()
    )
    log = include / "esphome/core/log.h"
    log.write_text(
        (ROOT / "tests/native/include/esphome/core/log.h").read_text()
        + "\n#define ESP_LOGD ESP_LOGCONFIG\n#define ESP_LOGE ESP_LOGCONFIG\n"
    )
    executable = str(tmp_path / "microphone_adapter")
    command = [
        compiler(),
        *flags,
        "-std=c++20",
        "-Wall",
        "-Wextra",
        "-Werror",
        "-pthread",
        "-DUSE_ASSIST_LIVE_PRE_ROLL",
        "-I",
        str(include),
        "-I",
        str(ROOT / "tests/native"),
        "-I",
        str(ROOT / "tests/native/include"),
        "-I",
        native_json_include().name,
        "-I",
        str(audio_root / "include"),
        "-I",
        str(COMPONENT),
        str(ROOT / "tests/native/microphone_adapter.cpp"),
        str(COMPONENT / "event_codec.cpp"),
        str(COMPONENT / "assist_live.cpp"),
        str(audio_root / "src/pcm_convert.cpp"),
        str(
            resources.files("esphome").joinpath(
                "components/microphone/microphone_source.cpp"
            )
        ),
        "-o",
        executable,
    ]
    run(command)
    return executable


@pytest.fixture(scope="module")
def plain_microphone_adapter(tmp_path_factory, native_audio_libs):
    return build_microphone_adapter(
        tmp_path_factory.mktemp("plain-microphone-adapter"), [], native_audio_libs
    )


@pytest.mark.parametrize("mode", ["disconnect-buffered", "disconnect-fallback"])
def test_native_reconnect_emits_mic_open(plain_microphone_adapter, mode, tmp_path):
    result = subprocess.run(
        [plain_microphone_adapter, mode],
        cwd=tmp_path,
        capture_output=True,
        text=True,
        check=False,
        timeout=10,
    )
    assert result.returncode == 0, result.stdout + result.stderr
    assert "PASS disconnect and reconnect" in result.stdout


@pytest.mark.parametrize(
    "mode", ["wake-after-reply-cancel", "history-before-live-catch-up"]
)
def test_native_ordinary_wake_replays_history(plain_microphone_adapter, mode, tmp_path):
    result = subprocess.run(
        [plain_microphone_adapter, mode],
        cwd=tmp_path,
        capture_output=True,
        text=True,
        check=False,
        timeout=10,
    )
    assert result.returncode == 0, result.stdout + result.stderr
    assert f"PASS {mode}\n" in result.stdout


@pytest.fixture(scope="module")
def chime_microphone_adapter(tmp_path_factory, native_audio_libs):
    return build_microphone_adapter(
        tmp_path_factory.mktemp("chime-microphone-adapter"),
        ["-DUSE_ASSIST_LIVE_WAKE_SOUND_MUTE", "-DUSE_ASSIST_LIVE_DIAGNOSTICS"],
        native_audio_libs,
    )


@pytest.mark.parametrize(
    "mode",
    [
        "window",
        "shifted",
        "stalled",
        "idle-late",
        "tail",
        "timeout",
        "no-announcement",
        "limit",
        "privacy",
        "stop",
        "cancel",
        "error",
        "disabled",
        "switch-off",
    ],
)
def test_native_wake_chime_hold(chime_microphone_adapter, mode, tmp_path):
    result = subprocess.run(
        [chime_microphone_adapter, f"chime-{mode}"],
        cwd=tmp_path,
        capture_output=True,
        text=True,
        check=False,
        timeout=10,
    )
    assert result.returncode == 0, result.stdout + result.stderr
    assert f"PASS chime-{mode}\n" in result.stdout
    if mode in (
        "window",
        "idle-late",
        "tail",
        "limit",
        "timeout",
        "no-announcement",
        "shifted",
    ):
        assert (
            f"chime_not_heard={int(mode in ('timeout', 'no-announcement'))}"
            in result.stdout
        )
    if mode in ("window", "shifted"):
        assert (
            f"wake_sound_mute_delay_ms={300 if mode == 'shifted' else 0}"
            in result.stdout
        )


@pytest.fixture(scope="module")
def chime_feedback_adapter(tmp_path_factory, native_audio_libs):
    return build_microphone_adapter(
        tmp_path_factory.mktemp("chime-feedback-adapter"),
        [
            "-DUSE_ASSIST_LIVE_WAKE_SOUND_MUTE",
            "-DUSE_ASSIST_LIVE_DIAGNOSTICS",
            "-DUSE_ASSIST_LIVE_PRE_ROLL_BUFFER_FEEDBACK",
        ],
        native_audio_libs,
    )


@pytest.mark.parametrize(
    "mode",
    [
        "gate-before-release",
        "gate-after-release",
        "late-gate",
        "mute-pre-gate",
        "splice",
        "overflow",
        "allocation",
    ],
)
def test_native_wake_chime_device_order(chime_feedback_adapter, mode, tmp_path):
    result = subprocess.run(
        [chime_feedback_adapter, f"chime-device-{mode}"],
        cwd=tmp_path,
        capture_output=True,
        check=False,
        text=True,
        timeout=10,
    )
    assert result.returncode == 0, result.stdout + result.stderr


def test_native_wake_chime_resets_time_credit(chime_microphone_adapter, tmp_path):
    result = subprocess.run(
        [chime_microphone_adapter, "chime-device-credit"],
        cwd=tmp_path,
        capture_output=True,
        check=False,
        text=True,
        timeout=10,
    )
    assert result.returncode == 0, result.stdout + result.stderr


@pytest.mark.parametrize("diagnostics", [False, True])
@pytest.mark.parametrize("feedback", [False, True])
def test_native_microphone_adapter_callback_allocations(
    tmp_path, diagnostics, feedback, native_audio_libs
):
    from tests.event_vectors import run

    flags = []
    if diagnostics:
        flags.append("-DUSE_ASSIST_LIVE_DIAGNOSTICS")
    if feedback:
        flags += [
            "-DUSE_ASSIST_LIVE_PRE_ROLL_BUFFER_FEEDBACK",
            "-DUSE_VOICE_ASSISTANT_MICROPHONE_BUFFER_STATE",
        ]
    executable = build_microphone_adapter(tmp_path, flags, native_audio_libs)
    if diagnostics:
        assert "PASS unarmed turn diagnostics with and without buffer" in run(
            [executable, "unarmed-diagnostics"]
        )
    output = run([executable])
    assert "PASS microphone adapter" in output
    for line in (
        "PASS allocation failure pass-through",
        "PASS wrong format pass-through",
        "PASS reply restart without buffer",
        "PASS reply wake chime limit sound=1",
        "PASS reply wake chime limit sound=0",
        "PASS concurrent receive cycles=",
    ):
        assert line in output
    for warning, setups in (
        ("Pre-roll PCM allocation failed; pass-through without history", 2),
        (
            "Pre-roll requires 16 kHz, 32-bit stereo PCM; pass-through without history",
            1,
        ),
    ):
        assert output.count(warning) == setups, "one warning per setup without buffer"
    if feedback:
        assert "PASS feedback drain models" in output
    lifecycle = output.split("BEGIN retained-source lifecycle\n", 1)[1].split(
        "PASS retained-source lifecycle", 1
    )[0]
    assert lifecycle.count("Turn wake_ms=") == 4 + diagnostics, (
        "exactly one summary per logical turn"
    )
    assert "Turn wake_ms=0 replay_gate_ms=13011 " in lifecycle
    if diagnostics:
        assert "Turn wake_ms=0 replay_gate_ms=unknown " in lifecycle
    assert "replay_gate_ms=10020 history_samples=512 live_samples=512 " in lifecycle, (
        "turn log counts both queued live frames and direct muted frames"
    )
    assert "arm_to_start_ms=1000 arm_expired=0" in output
    assert "arm_to_start_ms=1001 arm_expired=1" in output


def test_native_microphone_adapter_concurrent_receive_has_no_data_race(
    tmp_path, native_audio_libs
):
    executable = build_microphone_adapter(
        tmp_path,
        ["-fsanitize=thread", "-O1", "-g", "-DUSE_ASSIST_LIVE_DIAGNOSTICS"],
        native_audio_libs,
    )
    result = subprocess.run(
        [executable, "concurrent"],
        capture_output=True,
        text=True,
        timeout=120,
        env={**os.environ, "TSAN_OPTIONS": "halt_on_error=1 exitcode=66"},
    )
    assert result.returncode == 0, result.stdout + result.stderr
    assert "ThreadSanitizer" not in result.stderr
    assert "PASS concurrent receive cycles=" in result.stdout


def resolved_config(path, tmp_path, *, verbose=False):
    import yaml

    result = subprocess.run(
        [
            sys.executable,
            "-m",
            "esphome",
            *(["-v"] if verbose else []),
            "config",
            str(path),
        ],
        capture_output=True,
        text=True,
        timeout=120,
        env={
            **os.environ,
            "ESPHOME_BUILD_PATH": str(tmp_path / "build"),
        },
    )
    assert result.returncode == 0, result.stdout + result.stderr

    class ConfigLoader(yaml.SafeLoader):
        pass

    def lambda_text(loader: ConfigLoader, node: yaml.Node):
        assert isinstance(node, yaml.ScalarNode)
        return loader.construct_scalar(node)

    ConfigLoader.add_constructor("!lambda", lambda_text)
    return yaml.load(result.stdout, Loader=ConfigLoader)


@pytest.mark.parametrize(
    ("speaker", "player", "feedback", "invalid"),
    [
        (
            None,
            "external_media_player",
            True,
            "wake_sound_mute requires announcement_speaker",
        ),
        (
            "i2s_mics",
            "external_media_player",
            True,
            "doesn't inherit from speaker::Speaker",
        ),
        (
            "announcement_resampling_speaker",
            None,
            True,
            "wake_sound_mute requires announcement_player",
        ),
        (
            "announcement_resampling_speaker",
            "i2s_mics",
            True,
            "doesn't inherit from media_player::MediaPlayer",
        ),
        (
            "announcement_resampling_speaker",
            "external_media_player",
            False,
            "wake_sound_mute requires buffer_feedback",
        ),
        ("announcement_resampling_speaker", "external_media_player", True, None),
    ],
)
def test_resolved_wake_chime_mute_option(tmp_path, speaker, player, feedback, invalid):
    fixture = ROOT / "tests/fixtures/voice-pe-reply-wake.yaml"
    path = tmp_path / "chime.yaml"
    source = (
        f"packages:\n  history: !include {fixture}\n"
        "assist_live:\n  pre_roll:\n    wake_sound_mute: true\n"
        "    length_ms: 1000\n"
        f"    buffer_feedback: {str(feedback).lower()}\n"
    )
    if speaker is not None:
        source += f"    announcement_speaker: {speaker}\n"
    if player is not None:
        source += f"    announcement_player: {player}\n"
    path.write_text(source)
    if invalid is not None:
        with pytest.raises(AssertionError, match=invalid):
            resolved_config(path, tmp_path)
        return
    baseline = resolved_config(fixture, tmp_path)
    enabled = resolved_config(path, tmp_path)
    pre_roll = enabled["assist_live"]["pre_roll"]
    assert pre_roll["wake_sound_mute"] is True
    assert pre_roll["announcement_speaker"] == speaker
    assert pre_roll["announcement_player"] == player

    def chime_branch(config):
        wake = config["micro_wake_word"]["on_wake_word_detected"]["then"]
        timer = wake[1]["if"]["else"][0]["if"]["else"][0]["if"]["then"][0]["if"]
        busy = timer["else"][0]["if"]
        return wake[0], busy["else"][0]["if"]["else"]

    event, start = chime_branch(baseline)
    new_event, new_start = chime_branch(enabled)
    assert event == new_event
    assert start[0]["if"]["then"][1] == {"delay": "300ms"}
    start[0]["if"]["then"][1] = {
        "if": {
            "condition": {
                "lambda": "return !id(pre_roll_mic).wake_sound_hold_available();"
            },
            "then": [{"delay": "300ms"}],
        }
    }
    start[0], start[1] = start[1], start[0]
    assert start == new_start, (
        "arm before the sound request and keep the stock wait only without the buffer"
    )
    assert baseline["script"] == enabled["script"], (
        "reply restart and button scripts are unchanged"
    )


def stock_wake_config(tmp_path):
    source = (ROOT / "tests/fixtures/voice-pe.yaml").read_text()
    source = source.split("\nassist_live:\n", 1)[0]
    source = "\n".join(line for line in source.splitlines() if "!include" not in line)
    source = source.replace("../../components", str(ROOT / "components"))
    path = tmp_path / "stock.yaml"
    path.write_text(source)
    (tmp_path / "secrets.yaml").write_bytes(
        (ROOT / "tests/fixtures/secrets.yaml").read_bytes()
    )
    return resolved_config(path, tmp_path)


@pytest.mark.parametrize("feedback", [None, False, True])
def test_resolved_feedback_option_controls_generated_defines(tmp_path, feedback):
    source = (
        "packages:\n  history: !include "
        f"{ROOT / 'tests/fixtures/voice-pe-pre-roll.yaml'}\n"
    )
    if feedback is not None:
        source += (
            f"assist_live:\n  pre_roll:\n    buffer_feedback: {str(feedback).lower()}\n"
        )
    path = tmp_path / "feedback.yaml"
    path.write_text(source)
    config = resolved_config(path, tmp_path)
    assert config["assist_live"]["pre_roll"]["buffer_feedback"] is (feedback is True)
    result = subprocess.run(
        [sys.executable, "-m", "esphome", "compile", "--only-generate", str(path)],
        capture_output=True,
        text=True,
        timeout=120,
        env={**os.environ, "ESPHOME_BUILD_PATH": str(tmp_path / "build")},
    )
    assert result.returncode == 0, result.stdout + result.stderr
    defines = (
        tmp_path / "build/assist-live-compile-test/src/esphome/core/defines.h"
    ).read_text()
    for name in (
        "USE_VOICE_ASSISTANT_MICROPHONE_BUFFER_STATE",
        "USE_ASSIST_LIVE_PRE_ROLL_BUFFER_FEEDBACK",
    ):
        assert (f"#define {name}" in defines) is (feedback is True), (
            "only the enabled option adds buffer-feedback defines"
        )


def assert_stock_wake_handler(handler, stock_handler, arm):
    import copy

    assert handler[0] == {
        "assist_live.emit_event": {
            "id": "assist_live_component",
            "stage": "wake_detected",
            "data": "{}",
        }
    }, "wake timestamp must precede the stock sound and delay"
    removed = {"arm": 0, "started": 0}
    started = arm.replace("wake_detected", "wake_started")

    def without_arm(value):
        if isinstance(value, list):
            result = []
            for index, item in enumerate(value):
                if (
                    item == {"lambda": arm}
                    and index + 1 < len(value)
                    and "voice_assistant.start" in value[index + 1]
                ):
                    removed["arm"] += 1
                elif (
                    item == {"lambda": started}
                    and index > 0
                    and "voice_assistant.start" in value[index - 1]
                ):
                    removed["started"] += 1
                else:
                    result.append(without_arm(item))
            return result
        if isinstance(value, dict):
            return {key: without_arm(item) for key, item in value.items()}
        return value

    if "else" not in handler[1]["if"]:
        normalized = without_arm(copy.deepcopy(handler[1:]))
        assert normalized == stock_handler, (
            "stock wake handler drift: default-off handler"
        )
        assert removed == {"arm": 1, "started": 1}
        return normalized
    pending_stop = handler[1]["if"]
    assert len(handler) == 2
    assert pending_stop["condition"] == {
        "lambda": 'return id(reply_wake_pending) && wake_word == "Stop";'
    }, "only a pending Stop uses the cancel-and-stop branch"
    timer = pending_stop["else"][0]["if"]
    assert timer["condition"] == {
        "and": [
            {"lambda": "return id(reply_wake_pending);"},
            {"switch.is_off": {"id": "master_mute_switch"}},
            {"switch.is_on": {"id": "timer_ringing"}},
        ]
    }, "the stock timer stop runs before the pending check"
    assert timer["then"] == [
        {"switch.turn_off": {"id": "timer_ringing"}},
        {"script.execute": {"id": "assist_live_cancel_reply_wake"}},
    ], "a timer stop during a pending restart cancels the restart"
    normalized = without_arm(copy.deepcopy(timer["else"]))
    outer = normalized[0]["if"]
    assert outer["condition"] == {
        "and": [
            {"lambda": "return !id(reply_wake_pending);"},
            {"switch.is_off": {"id": "master_mute_switch"}},
        ]
    }, "pending named wake must not restart again"
    outer["condition"] = {"switch.is_off": {"id": "master_mute_switch"}}
    busy = outer["then"][0]["if"]["else"][0]["if"]
    assert busy["condition"] == {"voice_assistant.is_running": {}}
    assert busy["then"] == [
        {
            "if": {
                "condition": {
                    "lambda": 'return wake_word != "Stop"\n'
                    "    && id(voice_assistant_phase) == 5\n"
                    "    && id(external_media_player).state == "
                    "media_player::MEDIA_PLAYER_STATE_ANNOUNCING;"
                },
                "then": [
                    {
                        "script.execute": {
                            "id": "assist_live_restart_reply_wake",
                            "wake_word": "return wake_word;",
                        }
                    }
                ],
                "else": [{"voice_assistant.stop": {}}],
            }
        }
    ], "only the reply-playing busy branch can start a new turn"
    busy["then"] = [{"voice_assistant.stop": {}}]
    assert normalized == stock_handler, (
        "stock wake handler drift: update the shared handler for the package pin"
    )
    assert removed == {"arm": 1, "started": 1}, (
        "exactly paired pre/post wake start slots"
    )
    stock_timer = stock_handler[0]["if"]["then"][0]["if"]
    assert stock_handler[0]["if"]["condition"] == timer["condition"]["and"][1]
    assert stock_timer["condition"] == timer["condition"]["and"][2]
    assert stock_timer["then"] == timer["then"][:1], (
        "stock wake handler drift: pending timer branch copies the stock branch"
    )
    stock_stop = copy.deepcopy(stock_handler[0])
    stock_stop_timer = stock_stop["if"]["then"][0]["if"]
    stock_stop_busy = stock_stop_timer["else"][0]["if"]
    stock_stop_announcement = stock_stop_busy["else"][0]["if"]
    del stock_stop_announcement["else"]
    assert pending_stop["then"] == [
        {"script.execute": {"id": "assist_live_cancel_reply_wake"}},
        stock_stop,
    ], "stock wake handler drift: pending Stop branch copies the stock stop actions"
    return normalized


def test_pre_roll_trigger_actions_append_without_stock_drift(tmp_path):
    baseline = resolved_config(ROOT / "tests/fixtures/voice-pe.yaml", tmp_path)
    enabled = resolved_config(ROOT / "tests/fixtures/voice-pe-pre-roll.yaml", tmp_path)
    for trigger, action in {
        "on_start": "id(pre_roll_mic).begin_turn();",
        "on_listening": "id(pre_roll_mic).listening();",
        "on_stt_end": "id(pre_roll_mic).finish_turn();",
        "on_end": "id(pre_roll_mic).finish_turn_if_idle();",
        "on_error": "id(pre_roll_mic).clear();",
        "on_client_disconnected": "id(pre_roll_mic).clear();",
    }.items():
        before = baseline["voice_assistant"].get(trigger, {"then": []})["then"]
        after = enabled["voice_assistant"][trigger]["then"]
        assert after == before + [{"lambda": action}], (
            f"{trigger}: stock actions unchanged and lifecycle action last"
        )


@pytest.mark.parametrize("name", ["default", "pre-roll", "example"])
def test_wake_timestamp_precedes_sound_and_matches_pinned_stock(tmp_path, name):
    stock = stock_wake_config(tmp_path)
    path = (
        ROOT
        / {
            "default": "tests/fixtures/voice-pe.yaml",
            "pre-roll": "tests/fixtures/voice-pe-pre-roll.yaml",
            "example": "examples/voice-pe.yaml",
        }[name]
    )
    source = path.read_text()
    for relative in ("../components", "../../components"):
        source = source.replace(f"path: {relative}", f"path: {ROOT / 'components'}")
    for relative in ("wake-word.yaml", "../../examples/wake-word.yaml"):
        source = source.replace(
            f"!include {relative}", f"!include {ROOT / 'examples/wake-word.yaml'}"
        )
    source = source.replace(
        "!include voice-pe.yaml", f"!include {ROOT / 'tests/fixtures/voice-pe.yaml'}"
    ).replace(
        "!include ../../examples/pre-roll.yaml",
        f"!include {ROOT / 'examples/pre-roll.yaml'}",
    )
    source += "\nswitch:\n  - id: !extend wake_sound\n    restore_mode: ALWAYS_ON\n"
    path = tmp_path / "sound-on.yaml"
    path.write_text(source)
    config = resolved_config(path, tmp_path)
    assert (
        next(item for item in config["switch"] if item["id"] == "wake_sound")[
            "restore_mode"
        ]
        == "ALWAYS_ON"
    )
    assert "assist_live" not in stock
    stock_handler = stock["micro_wake_word"]["on_wake_word_detected"]["then"]
    assert "wake_sound" in str(stock_handler)
    assert "300" in str(stock_handler)
    assert_stock_wake_handler(
        config["micro_wake_word"]["on_wake_word_detected"]["then"],
        stock_handler,
        "id(pre_roll_mic).wake_detected();" if name == "pre-roll" else "return;",
    )
    for key, value in stock["micro_wake_word"].items():
        if key != "on_wake_word_detected":
            assert config["micro_wake_word"][key] == value


def test_stock_wake_handler_upgrade_drift_has_named_failure(tmp_path):
    stock = stock_wake_config(tmp_path)
    config = resolved_config(ROOT / "tests/fixtures/voice-pe.yaml", tmp_path)
    changed_stock = stock["micro_wake_word"]["on_wake_word_detected"]["then"]
    changed_stock.append({"lambda": "new_stock_action();"})
    with pytest.raises(AssertionError, match="stock wake handler drift"):
        assert_stock_wake_handler(
            config["micro_wake_word"]["on_wake_word_detected"]["then"],
            changed_stock,
            "return;",
        )


def test_pending_stop_matches_stock_and_rejects_copy_drift(tmp_path):
    from tests.test_reply_options import reply_config

    stock = stock_wake_config(tmp_path)
    config = reply_config(ROOT / "tests/fixtures/voice-pe-pre-roll.yaml", tmp_path)
    stock_handler = stock["micro_wake_word"]["on_wake_word_detected"]["then"]
    handler = config["micro_wake_word"]["on_wake_word_detected"]["then"]
    arm = "id(pre_roll_mic).wake_detected();"
    assert_stock_wake_handler(handler, stock_handler, arm)

    stop_actions = handler[1]["if"]["then"][1]["if"]
    stop_actions["condition"] = {"switch.is_on": {"id": "master_mute_switch"}}
    with pytest.raises(AssertionError, match="pending Stop branch copies"):
        assert_stock_wake_handler(handler, stock_handler, arm)


def test_resolved_pre_roll_rewires_only_va_and_preserves_stock_actions(tmp_path):
    from tests.test_reply_options import reply_config

    baseline = reply_config(ROOT / "tests/fixtures/voice-pe.yaml", tmp_path)
    enabled = reply_config(ROOT / "tests/fixtures/voice-pe-pre-roll.yaml", tmp_path)
    assert "pre_roll" not in baseline["assist_live"]
    assert [
        source["microphone"] for source in baseline["voice_assistant"]["microphone"]
    ] == ["i2s_mics", "i2s_mics"]
    assert (
        enabled["micro_wake_word"]["microphone"]
        == baseline["micro_wake_word"]["microphone"]
    )
    assert [
        source["microphone"] for source in enabled["voice_assistant"]["microphone"]
    ] == ["pre_roll_mic", "pre_roll_mic"]
    assert [
        source["channels"] for source in enabled["voice_assistant"]["microphone"]
    ] == [[0], [1]]
    for key in ("speaker", "media_player", "select", "light"):
        assert enabled[key] == baseline[key], key
    replacements = {
        "id(pre_roll_mic).capture_reply_wake();": ("return;", 1),
        "return id(pre_roll_mic).reply_wake_ready();": ("return true;", 2),
        "id(pre_roll_mic).clear();": ("return;", 1),
        "id(pre_roll_mic).wake_detected();": ("return;", 1),
        "id(pre_roll_mic).wake_started();": ("return;", 1),
    }
    counts = dict.fromkeys(replacements, 0)

    def without_reply_history(value):
        if isinstance(value, list):
            return [without_reply_history(item) for item in value]
        if isinstance(value, dict):
            return {key: without_reply_history(item) for key, item in value.items()}
        if isinstance(value, str):
            for before, (after, _) in replacements.items():
                counts[before] += value.count(before)
                value = value.replace(before, after)
        return value

    assert without_reply_history(enabled["script"]) == baseline["script"]
    assert counts == {before: count for before, (_, count) in replacements.items()}
    assert enabled["micro_wake_word"]["models"] == baseline["micro_wake_word"]["models"]
    expected = baseline["voice_assistant"]["microphone"]
    for source in expected:
        source["microphone"] = "pre_roll_mic"
    assert enabled["voice_assistant"]["microphone"] == expected

    removed = 0

    def without_arm(value):
        nonlocal removed
        if isinstance(value, list):
            result = []
            for item in value:
                if item == {"lambda": "id(pre_roll_mic).wake_detected();"}:
                    removed += 1
                    result.append({"lambda": "return;"})
                elif item == {"lambda": "id(pre_roll_mic).wake_started();"}:
                    result.append({"lambda": "return;"})
                else:
                    result.append(without_arm(item))
            return result
        if isinstance(value, dict):
            return {key: without_arm(item) for key, item in value.items()}
        return value

    handler = enabled["micro_wake_word"]["on_wake_word_detected"]["then"]
    stock_handler = baseline["micro_wake_word"]["on_wake_word_detected"]["then"]
    assert handler[0] == stock_handler[0], "timing event precedes the wake-sound delay"
    normalized = without_arm(handler)
    assert normalized == stock_handler
    assert removed == 1

    def check_arm_position(value):
        if isinstance(value, list):
            for index, item in enumerate(value):
                if item == {"lambda": "id(pre_roll_mic).wake_detected();"}:
                    assert "voice_assistant.start" in value[index + 1], (
                        "arm is adjacent to the specific wake start"
                    )
                check_arm_position(item)
        elif isinstance(value, dict):
            for item in value.values():
                check_arm_position(item)

    check_arm_position(handler)

    physical_users = []

    def collect_users(value, path=()):
        if isinstance(value, dict):
            for key, item in value.items():
                if key in {"microphone.mute", "microphone.unmute"}:
                    assert item["id"] == "i2s_mics", path
                    physical_users.append(key)
                if key == "microphone" and isinstance(item, str):
                    expected = (
                        "pre_roll_mic" if path[0] == "voice_assistant" else "i2s_mics"
                    )
                    assert item == expected, path
                collect_users(item, (*path, key))
        elif isinstance(value, list):
            for index, item in enumerate(value):
                collect_users(item, (*path, index))

    collect_users(
        resolved_config(
            ROOT / "tests/fixtures/voice-pe-pre-roll.yaml", tmp_path, verbose=True
        )
    )
    assert physical_users.count("microphone.mute") == 1
    assert physical_users.count("microphone.unmute") == 2
    assert enabled["micro_wake_word"]["microphone"]["microphone"] == "i2s_mics"


def test_pre_roll_probe_resolves_with_external_compile_only_secrets(tmp_path):
    base = (
        (ROOT / "tests/fixtures/voice-pe.yaml")
        .read_text()
        .replace("../../components", str(ROOT / "components"))
        .replace("../../examples/wake-word.yaml", str(ROOT / "examples/wake-word.yaml"))
    )
    probe = (
        (ROOT / "tests/probes/pre-roll.yaml")
        .read_text()
        .replace("../fixtures/voice-pe.yaml", "base.yaml")
        .replace("../../examples/pre-roll.yaml", "history.yaml")
    )
    (tmp_path / "base.yaml").write_text(base)
    (tmp_path / "history.yaml").write_text(
        (ROOT / "examples/pre-roll.yaml").read_text()
    )
    (tmp_path / "secrets.yaml").write_bytes(
        (ROOT / "tests/fixtures/secrets.yaml").read_bytes()
    )
    path = tmp_path / "pre-roll.yaml"
    path.write_text(probe)
    config = resolved_config(path, tmp_path)
    assert config["esphome"]["name"] == "assist-live-history"
    assert [
        source["microphone"] for source in config["voice_assistant"]["microphone"]
    ] == ["pre_roll_mic", "pre_roll_mic"]
    stock = stock_wake_config(tmp_path)
    assert_stock_wake_handler(
        config["micro_wake_word"]["on_wake_word_detected"]["then"],
        stock["micro_wake_word"]["on_wake_word_detected"]["then"],
        "id(pre_roll_mic).wake_detected();",
    )
