#!/usr/bin/env python3
"""Run one game scenario without a human or a focused window."""

from __future__ import annotations

import argparse
import copy
import json
import os
import shutil
import signal
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import Any

SCHEMA_VERSION = 1
DEFAULT_TIMEOUT_SECONDS = 90.0
DEFAULT_MAX_VIS = 3600
EXPECTED_KEYS = {"log_contains", "replay_complete", "max_state_at_least", "min_swaps"}


class ScenarioError(ValueError):
    pass


def _dict(value: Any, name: str) -> dict[str, Any]:
    if not isinstance(value, dict):
        raise ScenarioError(f"{name} must be an object")
    return value


def _path(value: Any, name: str, base: Path) -> Path:
    if not isinstance(value, str) or not value.strip():
        raise ScenarioError(f"{name} must be a path string")
    path = Path(value).expanduser()
    if not path.is_absolute():
        path = base / path
    return path.resolve()


def _warp(value: Any) -> str:
    if isinstance(value, bool) or not isinstance(value, (str, int)):
        raise ScenarioError("scenario.warp must be track[:craft]")
    text = str(value).strip()
    parts = text.split(":")
    if not 1 <= len(parts) <= 2 or any(not part.isdigit() for part in parts):
        raise ScenarioError("scenario.warp must be track[:craft]")
    track = int(parts[0])
    craft = int(parts[1]) if len(parts) == 2 else 0
    if not 1 <= track <= 6 or not 0 <= craft <= 10:
        raise ScenarioError("scenario.warp track must be 1-6 and craft must be 1-10 when supplied")
    return text


def load_scenario(path: Path) -> dict[str, Any]:
    try:
        scenario = _dict(json.loads(path.read_text(encoding="utf-8")), "scenario")
    except OSError as error:
        raise ScenarioError(f"cannot read scenario: {error}") from error
    except json.JSONDecodeError as error:
        raise ScenarioError(f"invalid scenario JSON: {error}") from error

    if scenario.get("schema") != SCHEMA_VERSION:
        raise ScenarioError(f"scenario.schema must be {SCHEMA_VERSION}")
    name = scenario.get("name", path.stem)
    if not isinstance(name, str) or not name.strip():
        raise ScenarioError("scenario.name must be a non-empty string")
    scenario["name"] = name.strip()
    if set(scenario) - {"schema", "name", "warp", "max_vis", "timeout_seconds", "headless",
                        "input", "expect", "developer_env"}:
        raise ScenarioError("unsupported scenario key")
    if "warp" in scenario:
        scenario["warp"] = _warp(scenario["warp"])
    if "max_vis" in scenario and (type(scenario["max_vis"]) is not int or scenario["max_vis"] <= 0):
        raise ScenarioError("scenario.max_vis must be a positive integer")
    if "timeout_seconds" in scenario and type(scenario["timeout_seconds"]) not in (int, float):
        raise ScenarioError("scenario.timeout_seconds must be numeric")
    if "headless" in scenario and type(scenario["headless"]) is not bool:
        raise ScenarioError("scenario.headless must be boolean")

    inputs = _dict(scenario.setdefault("input", {}), "scenario.input")
    if set(inputs) - {"replay", "start_delay", "exit_on_end"}:
        raise ScenarioError("unsupported scenario.input key")
    if "replay" in inputs:
        inputs["replay"] = _path(inputs["replay"], "scenario.input.replay", path.parent)
        if not inputs["replay"].is_file():
            raise ScenarioError(f"replay file does not exist: {inputs['replay']}")
    if any(key in inputs for key in ("start_delay", "exit_on_end")) and "replay" not in inputs:
        raise ScenarioError("scenario.input start/exit fields require scenario.input.replay")
    if "start_delay" in inputs and (type(inputs["start_delay"]) is not int or inputs["start_delay"] < 0):
        raise ScenarioError("scenario.input.start_delay must be a nonnegative integer")
    if "exit_on_end" in inputs and type(inputs["exit_on_end"]) is not bool:
        raise ScenarioError("scenario.input.exit_on_end must be boolean")

    scenario["expect"] = _dict(scenario.get("expect", {}), "scenario.expect")
    if set(scenario["expect"]) - EXPECTED_KEYS:
        raise ScenarioError("unsupported scenario expectation")
    logs = scenario["expect"].get("log_contains", [])
    if not isinstance(logs, list) or any(not isinstance(value, str) or not value for value in logs):
        raise ScenarioError("scenario.expect.log_contains must be a list of nonempty strings")
    for key in ("max_state_at_least", "min_swaps"):
        if key in scenario["expect"] and (type(scenario["expect"][key]) is not int or scenario["expect"][key] < 0):
            raise ScenarioError(f"scenario.expect.{key} must be a nonnegative integer")
    if "replay_complete" in scenario["expect"] and type(scenario["expect"]["replay_complete"]) is not bool:
        raise ScenarioError("scenario.expect.replay_complete must be boolean")

    developer = _dict(scenario.get("developer_env", {}), "scenario.developer_env")
    if any(not key.startswith("AERO_") or type(value) is not str for key, value in developer.items()):
        raise ScenarioError("scenario.developer_env keys must be AERO_* and values must be strings")
    scenario["developer_env"] = developer
    return scenario


def find_executable(override: str | None, repository: Path) -> Path:
    if override:
        candidate = Path(override).expanduser()
        if not candidate.is_absolute():
            candidate = Path.cwd() / candidate
        candidate = candidate.resolve()
        if candidate.is_file():
            return candidate
        raise ScenarioError(f"executable does not exist: {candidate}")
    names = ("aerogauge_modern.exe", "aerogauge_modern") if os.name == "nt" else (
        "aerogauge_modern", "aerogauge_modern.exe"
    )
    for root in (repository / "build", *sorted(repository.glob("build-*"))):
        if root.name == "build-host":
            continue
        for name in names:
            candidate = root / name
            if candidate.is_file():
                return candidate.resolve()
    for name in names:
        found = shutil.which(name)
        if found:
            return Path(found).resolve()
    raise ScenarioError("could not find aerogauge_modern; pass --exe PATH")


def create_artifacts(root: Path, name: str) -> Path:
    root.mkdir(parents=True, exist_ok=True)
    slug = "".join(ch if ch.isalnum() or ch in "._-" else "-" for ch in name).strip("-.")
    return Path(tempfile.mkdtemp(prefix=(slug or "scenario") + "-", dir=root)).resolve()


def stage_fixtures(scenario: dict[str, Any], artifact: Path) -> dict[str, Any]:
    runtime = copy.deepcopy(scenario)
    fixture_root = artifact / "fixtures"
    fixture_root.mkdir()
    fixtures: list[dict[str, Any]] = []
    if "replay" in runtime["input"]:
        source = runtime["input"]["replay"]
        destination = fixture_root / "input-replay.jsonl"
        shutil.copy2(source, destination)
        fixtures.append({"role": "input-replay", "file": destination.name,
                         "bytes": destination.stat().st_size})
        runtime["input"]["replay"] = str(destination.resolve())
    (artifact / "fixtures.json").write_text(
        json.dumps({"schema": SCHEMA_VERSION, "fixtures": fixtures}, indent=2) + "\n",
        encoding="utf-8",
    )
    return runtime


def build_environment(scenario: dict[str, Any], runtime: dict[str, Any], artifact: Path) -> dict[str, str]:
    environment = {key: value for key, value in os.environ.items() if not key.startswith("AERO_")}
    environment.update({
        "AERO_HEADLESS": "1" if scenario.get("headless", True) else "0",
        "AERO_HARNESS_RESULT": str(artifact / "harness-result.json"),
        "AERO_MODERN_MAX_VIS": str(scenario.get("max_vis", DEFAULT_MAX_VIS)),
        "AERO_PAK_PATH": str(artifact / "controller.mpk"),
        "LOCALAPPDATA": str(artifact / "user-config"),
        "XDG_CONFIG_HOME": str(artifact / "user-config"),
    })
    environment.update(scenario.get("developer_env", {}))
    if "warp" in runtime:
        environment["AERO_WARP"] = runtime["warp"]
    inputs = runtime["input"]
    if "replay" in inputs:
        environment["AERO_INPUT_REPLAY"] = inputs["replay"]
        environment["AERO_INPUT_EXIT_ON_END"] = "1" if inputs.get("exit_on_end", True) else "0"
        if "start_delay" in inputs:
            environment["AERO_INPUT_START_DELAY"] = str(inputs["start_delay"])
    return environment


def command_for(executable: Path) -> list[str]:
    command = [sys.executable, str(executable)] if executable.suffix.lower() in {".py", ".pyw"} else [str(executable)]
    return command + ["--no-update-check"]


def run_process(command: list[str], environment: dict[str, str], cwd: Path,
                timeout: float) -> tuple[int | None, str, str, bool]:
    process = subprocess.Popen(
        command, cwd=cwd, env=environment, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
        text=True, encoding="utf-8", errors="replace", start_new_session=os.name != "nt"
    )
    try:
        stdout, stderr = process.communicate(timeout=timeout)
        return process.returncode, stdout, stderr, False
    except subprocess.TimeoutExpired:
        if os.name == "nt":
            subprocess.run(["taskkill", "/PID", str(process.pid), "/T", "/F"],
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
        else:
            try:
                os.killpg(process.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
        stdout, stderr = process.communicate()
        return process.returncode, stdout, stderr, True


def load_native_result(path: Path) -> dict[str, Any]:
    try:
        result = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        raise ScenarioError(f"native result is missing or invalid: {error}") from error
    result = _dict(result, "native result")
    if result.get("schema") != SCHEMA_VERSION:
        raise ScenarioError(f"native result.schema must be {SCHEMA_VERSION}")
    return result


def evaluate(scenario: dict[str, Any], result: dict[str, Any], returncode: int | None,
             stderr: str = "") -> list[str]:
    failures: list[str] = []
    for expected in scenario["expect"].get("log_contains", []):
        if expected not in stderr:
            failures.append(f"missing log evidence: {expected}")
    if returncode != 0:
        failures.append(f"process exited {returncode}")
    if result.get("exit_code") != returncode:
        failures.append(f"native exit_code {result.get('exit_code')} != process exit {returncode}")
    if result.get("outcome") != "passed":
        failures.append(f"native outcome {result.get('outcome')!r}: {result.get('reason')}")

    replay = _dict(result.get("replay", {}), "native result.replay")
    replay_requested = "replay" in scenario["input"]
    if bool(replay.get("configured")) != replay_requested:
        failures.append("native replay configuration does not match scenario")
    if replay_requested:
        if replay.get("failed"):
            failures.append("native replay reported failure")
        if not replay.get("active"):
            failures.append("native replay never became active")
        if replay.get("frames_consumed", 0) == 0:
            failures.append("native replay did not consume any frames")
        expected_complete = scenario["expect"].get("replay_complete", True)
        if bool(replay.get("complete")) != expected_complete:
            failures.append(f"replay_complete was {replay.get('complete')}, expected {expected_complete}")
        if expected_complete and replay.get("frames_consumed") != replay.get("total_frames"):
            failures.append("replay completed before consuming the full trace")

    warp = _dict(result.get("warp", {}), "native result.warp")
    if bool(warp.get("requested")) != ("warp" in scenario):
        failures.append("native warp configuration does not match scenario")
    if "warp" in scenario:
        parts = [int(part) for part in scenario["warp"].split(":")]
        track = parts[0]
        craft = parts[1] if len(parts) == 2 else 0
        if warp.get("track") != track or warp.get("craft") != craft:
            failures.append("native warp target does not match scenario")
        if not warp.get("applied") or warp.get("failed"):
            failures.append("native warp was not applied cleanly")
        if result.get("loaded_track") != track:
            failures.append(f"loaded_track {result.get('loaded_track')} != requested {track}")

    expected = scenario["expect"]
    if "max_state_at_least" in expected and result.get("max_state", 0) < expected["max_state_at_least"]:
        failures.append(f"max_state {result.get('max_state')} < {expected['max_state_at_least']}")
    if "min_swaps" in expected and result.get("swaps", 0) < expected["min_swaps"]:
        failures.append(f"swaps {result.get('swaps')} < {expected['min_swaps']}")
    return failures


def write_artifacts(artifact: Path, original: Path, runtime: dict[str, Any],
                    environment: dict[str, str], stdout: str, stderr: str) -> None:
    (artifact / "stdout.log").write_text(stdout, encoding="utf-8")
    (artifact / "stderr.log").write_text(stderr, encoding="utf-8")
    shutil.copy2(original, artifact / "scenario.json")
    (artifact / "scenario-resolved.json").write_text(
        json.dumps(runtime, indent=2, default=str) + "\n", encoding="utf-8"
    )
    selected = {key: environment[key] for key in sorted(environment) if key.startswith("AERO_")}
    (artifact / "harness-environment.json").write_text(
        json.dumps(selected, indent=2) + "\n", encoding="utf-8"
    )


def write_runner_result(artifact: Path, scenario: str, executable: Path,
                        returncode: int | None, timed_out: bool,
                        failures: list[str], native: dict[str, Any] | None) -> None:
    (artifact / "runner-result.json").write_text(json.dumps({
        "schema": SCHEMA_VERSION, "outcome": "failed" if failures else "passed",
        "scenario": scenario, "executable": str(executable),
        "process_exit_code": returncode, "timed_out": timed_out,
        "failures": failures, "native_result": native,
    }, indent=2) + "\n", encoding="utf-8")


def parse_arguments(argv: list[str] | None = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("scenario", type=Path)
    parser.add_argument("--exe", help="path to aerogauge_modern (or a .py test double)")
    parser.add_argument("--artifacts-dir", type=Path)
    parser.add_argument("--timeout", type=float)
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = parse_arguments(argv)
    repository = Path(__file__).resolve().parents[1]
    scenario_path = args.scenario.expanduser().resolve()
    try:
        scenario = load_scenario(scenario_path)
        executable = find_executable(args.exe, repository)
        root = (args.artifacts_dir.expanduser().resolve()
                if args.artifacts_dir else repository / "artifacts" / "game-scenarios")
        artifact = create_artifacts(root, scenario["name"])
        runtime = stage_fixtures(scenario, artifact)
        environment = build_environment(scenario, runtime, artifact)
    except (OSError, ScenarioError) as error:
        print(f"ERROR: {error}", file=sys.stderr)
        return 2

    timeout = args.timeout or float(scenario.get("timeout_seconds", DEFAULT_TIMEOUT_SECONDS))
    try:
        returncode, stdout, stderr, timed_out = run_process(
            command_for(executable), environment, repository, timeout
        )
    except OSError as error:
        returncode, stdout, stderr, timed_out = None, "", str(error), False
    try:
        write_artifacts(artifact, scenario_path, runtime, environment, stdout, stderr)
    except OSError as error:
        print(f"FAIL {scenario['name']}: could not preserve artifacts: {error}")
        return 1

    failures = [f"timed out after {timeout:g}s"] if timed_out else []
    native: dict[str, Any] | None = None
    try:
        native = load_native_result(artifact / "harness-result.json")
    except ScenarioError as error:
        failures.append(str(error))
    if native is not None:
        failures.extend(evaluate(runtime, native, returncode, stderr))
    try:
        write_runner_result(artifact, scenario["name"], executable, returncode,
                            timed_out, failures, native)
    except OSError as error:
        print(f"FAIL {scenario['name']}: could not write runner result: {error}")
        return 1

    if failures:
        print(f"FAIL {scenario['name']}: {'; '.join(failures)} (artifacts={artifact})")
        return 1
    replay = native["replay"]
    print(f"PASS {scenario['name']}: vis={native['vis']} swaps={native['swaps']} "
          f"max_state={native['max_state']} "
          f"replay={replay['frames_consumed']}/{replay['total_frames']} "
          f"(artifacts={artifact})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
