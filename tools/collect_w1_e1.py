#!/usr/bin/env python3
"""Collect one W1/E1 run and publish a redacted manifest."""

from __future__ import annotations

import argparse
from dataclasses import dataclass
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import re
import secrets
import subprocess
import sys
from typing import Callable, Sequence


MAX_CONFIG_BYTES = 64 * 1024
MAX_OUTPUT_BYTES = 1024 * 1024
REQUIRED_SUCCESS = {
    "doctor", "git_commit", "git_status", "git_diff", "compiler",
    "os_release", "uname", "lscpu", "camera_udev", "v4l2_all",
    "v4l2_formats", "uvc_smoke", "ffmpeg_version", "ffmpeg_smoke",
    "gst_version", "gst_plugins", "gst_capture_smoke", "gst_h264_smoke",
    "mpp_libraries", "mpp_sample_inventory",
    "ip_link", "ip_address", "ip_route", "ethtool_driver", "ethtool_link",
    "ethtool_offload", "qdisc", "findmnt", "lsblk", "df", "clock",
}
REQUIRED_EVIDENCE = {
    "cpu_governor", "temperature",
    "mpp_device", "mpp_kernel_log",
}


@dataclass(frozen=True)
class Result:
    returncode: int
    stdout: bytes
    stderr: bytes
    timed_out: bool = False
    truncated: bool = False


Runner = Callable[[str, Sequence[str], int], Result]


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for chunk in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def private_id(salt: str, value: str) -> str:
    return sha256_bytes(f"{salt}\0{value}".encode())


def read_config(path: Path) -> dict:
    raw = path.read_bytes()
    if len(raw) > MAX_CONFIG_BYTES:
        raise ValueError("config is larger than 64 KiB")
    config = json.loads(raw)
    if not isinstance(config, dict):
        raise ValueError("config root must be an object")
    return config


def validate_config(config: dict) -> None:
    public, private, commands = (
        config.get("public"), config.get("private"), config.get("commands")
    )
    if not isinstance(public, dict) or not isinstance(private, dict):
        raise ValueError("public and private must be objects")
    if not isinstance(commands, list):
        raise ValueError("commands must be an array")

    names: set[str] = set()
    ordered_names: list[str] = []
    for command in commands:
        if not isinstance(command, dict):
            raise ValueError("each command must be an object")
        name, argv = command.get("name"), command.get("argv")
        if not isinstance(name, str) or not re.fullmatch(r"[a-z0-9_]{1,64}", name):
            raise ValueError("invalid command name")
        if name in names:
            raise ValueError(f"duplicate command: {name}")
        if not isinstance(argv, list) or not argv or not all(isinstance(x, str) and x for x in argv):
            raise ValueError(f"{name}.argv must be a non-empty string array")
        timeout = command.get("timeout", 10)
        if not isinstance(timeout, int) or not 1 <= timeout <= 120:
            raise ValueError(f"{name}.timeout must be between 1 and 120")
        names.add(name)
        ordered_names.append(name)

    missing = (REQUIRED_SUCCESS | REQUIRED_EVIDENCE) - names
    if missing:
        raise ValueError(f"required commands missing: {sorted(missing)}")

    for key in (
        "project_root", "binary", "ffmpeg_binary", "camera_device", "identity",
        "identity_kind", "storage_target",
    ):
        if not isinstance(private.get(key), str) or not private[key]:
            raise ValueError(f"private.{key} must be a non-empty string")
    if private["identity_kind"] not in {"serial", "usb_path"}:
        raise ValueError("private.identity_kind must be serial or usb_path")
    plugin_files = private.get("plugin_files")
    required_plugins = public.get("gstreamer", {}).get("required_plugins")
    if not isinstance(plugin_files, dict) or not plugin_files:
        raise ValueError("private.plugin_files must be a non-empty object")
    if not isinstance(required_plugins, list) or set(plugin_files) != set(required_plugins):
        raise ValueError("plugin_files must match public.gstreamer.required_plugins")

    image = public.get("os", {})
    if not re.fullmatch(r"[0-9a-f]{64}", str(image.get("image_sha256", ""))):
        raise ValueError("public.os.image_sha256 must be 64 lowercase hex characters")
    if len(set(image["image_sha256"])) == 1:
        raise ValueError("public.os.image_sha256 is still a placeholder")
    mpp = public.get("mpp", {})
    if mpp.get("status") not in {"verified", "unsupported", "unknown"}:
        raise ValueError("public.mpp.status is invalid")
    if mpp.get("status") == "unknown" and not (mpp.get("reason") and mpp.get("recheck_after")):
        raise ValueError("unknown MPP status needs reason and recheck_after")
    if mpp.get("status") == "verified" and not private.get("mpp_output"):
        raise ValueError("verified MPP status needs private.mpp_output")
    if mpp.get("status") == "unsupported" and not private.get("mpp_authority"):
        raise ValueError("unsupported MPP status needs private.mpp_authority")
    if "mpp_sample" in names and (
        ordered_names.index("mpp_kernel_log") < ordered_names.index("mpp_sample")
    ):
        raise ValueError("mpp_kernel_log must run after mpp_sample")

    def contains_placeholder(value: object) -> bool:
        if isinstance(value, str):
            return "REPLACE_" in value
        if isinstance(value, dict):
            return any(contains_placeholder(item) for item in value.values())
        if isinstance(value, list):
            return any(contains_placeholder(item) for item in value)
        return False

    if contains_placeholder(config):
        raise ValueError("config still contains REPLACE_ placeholders")

    sensitive_keys = {"serial", "identity", "usb_path", "hostname", "username", "mac", "ip_address"}
    if any(str(key).lower() in sensitive_keys for key in public):
        raise ValueError("sensitive field found at public boundary")
    for section in public.values():
        if isinstance(section, dict) and any(str(key).lower() in sensitive_keys for key in section):
            raise ValueError("sensitive field found at public boundary")


def expand_argv(argv: Sequence[str], variables: dict[str, str]) -> tuple[str, ...]:
    expanded: list[str] = []
    for argument in argv:
        for key, value in variables.items():
            argument = argument.replace("{" + key + "}", value)
        if re.search(r"\{[a-z_]+\}", argument):
            raise ValueError(f"unresolved placeholder in {argument}")
        expanded.append(argument)
    return tuple(expanded)


def execute(_name: str, argv: Sequence[str], timeout: int) -> Result:
    environment = dict(os.environ)
    environment.pop("CAMCORE_E1_SALT", None)
    environment["LC_ALL"] = "C"
    try:
        completed = subprocess.run(
            list(argv), stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
            stderr=subprocess.PIPE, check=False, shell=False,
            timeout=timeout, env=environment,
        )
        truncated = (
            len(completed.stdout) > MAX_OUTPUT_BYTES
            or len(completed.stderr) > MAX_OUTPUT_BYTES
        )
        return Result(
            completed.returncode,
            completed.stdout[:MAX_OUTPUT_BYTES],
            completed.stderr[:MAX_OUTPUT_BYTES],
            truncated=truncated,
        )
    except FileNotFoundError as error:
        return Result(127, b"", str(error).encode())
    except subprocess.TimeoutExpired as error:
        stdout = error.stdout if isinstance(error.stdout, bytes) else b""
        stderr = error.stderr if isinstance(error.stderr, bytes) else b""
        truncated = len(stdout) > MAX_OUTPUT_BYTES or len(stderr) > MAX_OUTPUT_BYTES
        return Result(
            124, stdout[:MAX_OUTPUT_BYTES], stderr[:MAX_OUTPUT_BYTES],
            timed_out=True, truncated=truncated,
        )


def save_private(run_dir: Path, name: str, argv: Sequence[str], result: Result) -> None:
    command_dir = run_dir / "commands" / name
    command_dir.mkdir(parents=True, mode=0o700)
    metadata = {
        "argv": list(argv), "returncode": result.returncode,
        "timed_out": result.timed_out, "truncated": result.truncated,
    }
    files = {
        "stdout.bin": result.stdout,
        "stderr.bin": result.stderr,
        "result.json": (json.dumps(metadata, indent=2) + "\n").encode(),
    }
    for filename, content in files.items():
        path = command_dir / filename
        path.write_bytes(content)
        path.chmod(0o600)


def command_summary(name: str, result: Result) -> dict:
    return {
        "name": name, "returncode": result.returncode,
        "timed_out": result.timed_out, "truncated": result.truncated,
        "stdout_sha256": sha256_bytes(result.stdout),
        "stderr_sha256": sha256_bytes(result.stderr),
    }


def fixture_record(private: dict, root: Path) -> dict:
    fixture = private.get("fixture")
    if fixture is None:
        return {"status": "pending", "reason": "pending_e2_fixture"}
    manifest = root / fixture["manifest"]
    payload = root / fixture["file"]
    if not manifest.is_file() or not payload.is_file():
        return {"status": "invalid", "reason": "fixture_file_missing"}
    return {
        "status": "ready", "manifest_sha256": sha256_file(manifest),
        "fixture_sha256": sha256_file(payload), "seed": fixture["seed"],
    }


def parse_properties(data: bytes) -> dict[str, str]:
    properties: dict[str, str] = {}
    for line in data.decode(errors="replace").splitlines():
        key, separator, value = line.partition("=")
        if separator:
            properties[key] = value
    return properties


def valid_inventory_parent(public: dict, public_root: Path, fixture: dict) -> bool:
    parent_run_id = public.get("parent_run_id")
    if fixture["status"] == "pending":
        return parent_run_id is None
    if not isinstance(parent_run_id, str) or not re.fullmatch(
        r"[0-9]{8}T[0-9]{6}Z_[0-9a-f]{8}", parent_run_id
    ):
        return False
    manifest_path = public_root / parent_run_id / "manifest.json"
    checksum_path = public_root / parent_run_id / "manifest.sha256"
    try:
        payload = manifest_path.read_bytes()
        checksum = checksum_path.read_text(encoding="ascii").strip()
        parent = json.loads(payload)
    except (OSError, UnicodeError, json.JSONDecodeError):
        return False
    return (
        checksum == f"{sha256_bytes(payload)}  manifest.json"
        and isinstance(parent, dict)
        and parent.get("schema_version") == 1
        and parent.get("run_id") == parent_run_id
        and parent.get("phase") == "inventory"
        and parent.get("fixture", {}).get("status") == "pending"
        and parent.get("gate", {}).get("status") == "in_progress"
    )


def decide_gate(
    results: dict[str, Result], fixture: dict,
    plugin_hashes: dict[str, str | None], doctor_valid: bool,
    source_dirty: bool | None, camera_identity_valid: bool,
    parent_valid: bool, mpp: dict,
) -> dict:
    blockers = [name for name in REQUIRED_SUCCESS if results[name].returncode != 0]
    blockers.extend(name for name, result in results.items() if result.truncated)
    if not doctor_valid:
        blockers.append("doctor_json_invalid")
    if source_dirty is True:
        blockers.append("source_tree_dirty")
    if not camera_identity_valid:
        blockers.append("camera_identity_mismatch")
    if not parent_valid:
        blockers.append("inventory_parent_invalid")
    blockers.extend(
        f"plugin_hash:{name}" for name, digest in plugin_hashes.items()
        if digest is None
    )
    if fixture["status"] == "invalid":
        blockers.append(fixture["reason"])
    if fixture["status"] == "ready" and mpp.get("reason") == "pending_e2_fixture":
        blockers.append("mpp_reason_not_updated_after_e2")
    if mpp["status"] == "verified" and (
        "mpp_sample" not in results or results["mpp_sample"].returncode != 0
    ):
        blockers.append("mpp_verified_without_successful_sample")
    if mpp["status"] == "verified" and not mpp.get("output_sha256"):
        blockers.append("mpp_verified_without_output_hash")
    if mpp["status"] == "unsupported" and not mpp.get("authority_sha256"):
        blockers.append("mpp_unsupported_without_authority_hash")
    if "mpp_sample" in results and results["mpp_kernel_log"].returncode != 0:
        blockers.append("mpp_kernel_log_failed")
    if blockers:
        return {"status": "not_achieved", "blockers": sorted(set(blockers))}
    if fixture["status"] == "pending":
        return {"status": "in_progress", "blockers": ["pending_e2_fixture"]}
    return {"status": "achieved", "blockers": []}


def collect(
    config_path: Path, private_root: Path, public_root: Path,
    runner: Runner = execute, now: datetime | None = None,
    salt: str | None = None,
    run_token: str | None = None,
) -> tuple[Path, str]:
    config = read_config(config_path)
    validate_config(config)
    identity_salt = salt if salt is not None else os.environ.get("CAMCORE_E1_SALT", "")
    if len(identity_salt) < 16:
        raise ValueError("CAMCORE_E1_SALT must contain at least 16 characters")

    public, private = config["public"], config["private"]
    root = Path(private["project_root"]).resolve()
    binary = root / private["binary"]
    if not binary.is_file():
        raise ValueError("private.binary does not exist")
    ffmpeg_binary = Path(private["ffmpeg_binary"])
    if not ffmpeg_binary.is_file():
        raise ValueError("private.ffmpeg_binary does not exist")
    camera_node = os.path.realpath(private["camera_device"])
    if not re.fullmatch(r"/dev/video[0-9]+", camera_node):
        raise ValueError("private.camera_device must resolve to /dev/videoN")
    fixture = fixture_record(private, root)
    variables = {
        "root": str(root), "binary": str(binary),
        "camera": private["camera_device"],
        "interface": public["network"]["interface"],
        "storage": private["storage_target"],
        "ffmpeg_binary": str(ffmpeg_binary),
        "encoder": public["gstreamer"]["software_encoder"],
        "width": str(public["camera"]["target"]["width"]),
        "height": str(public["camera"]["target"]["height"]),
        "fps": str(public["camera"]["target"]["fps"]),
    }
    if fixture["status"] == "ready":
        variables["fixture"] = str(root / private["fixture"]["file"])
    if isinstance(private.get("mpp_output"), str):
        variables["mpp_output"] = str(root / private["mpp_output"])

    captured = now if now is not None else datetime.now(timezone.utc)
    token = run_token if run_token is not None else secrets.token_hex(4)
    if not re.fullmatch(r"[0-9a-f]{8}", token):
        raise ValueError("run token must be 8 lowercase hex characters")
    run_id = f"{captured.strftime('%Y%m%dT%H%M%SZ')}_{token}"
    private_run, public_run = private_root / run_id, public_root / run_id
    private_run.mkdir(parents=True, mode=0o700)
    results: dict[str, Result] = {}
    for spec in config["commands"]:
        argv = expand_argv(spec["argv"], variables)
        result = runner(spec["name"], argv, spec.get("timeout", 10))
        save_private(private_run, spec["name"], argv, result)
        results[spec["name"]] = result

    try:
        doctor = json.loads(results["doctor"].stdout)
        doctor_valid = isinstance(doctor, dict) and doctor.get("schema_version") == 1
    except (UnicodeDecodeError, json.JSONDecodeError):
        doctor_valid = False

    git_status = results["git_status"]
    source_dirty = (
        bool(git_status.stdout.strip()) if git_status.returncode == 0 else None
    )
    plugin_hashes = {
        name: sha256_file(root / path) if (root / path).is_file() else None
        for name, path in private["plugin_files"].items()
    }
    mpp = dict(public["mpp"])
    if mpp["status"] == "verified":
        output_path = root / private["mpp_output"]
        mpp["output_sha256"] = sha256_file(output_path) if output_path.is_file() else None
    if mpp["status"] == "unsupported":
        authority_path = root / private["mpp_authority"]
        mpp["authority_sha256"] = (
            sha256_file(authority_path) if authority_path.is_file() else None
        )
    properties = parse_properties(results["camera_udev"].stdout)
    expected_camera = public["camera"]
    observed_identity = properties.get(
        "ID_SERIAL_SHORT" if private["identity_kind"] == "serial" else "ID_PATH",
        "",
    )
    camera_identity_valid = (
        properties.get("ID_VENDOR_ID") == expected_camera["vid"]
        and properties.get("ID_MODEL_ID") == expected_camera["pid"]
        and properties.get("ID_USB_DRIVER") == expected_camera["driver"]
        and observed_identity == private["identity"]
    )
    parent_valid = (
        valid_inventory_parent(public, public_root, fixture)
        and public.get("parent_run_id") != run_id
    )
    gate = decide_gate(
        results, fixture, plugin_hashes, doctor_valid,
        source_dirty, camera_identity_valid, parent_valid, mpp,
    )
    camera_public = dict(public["camera"])
    camera_public.update({
        "node": camera_node,
        "stable_id": private_id(
            identity_salt,
            ":".join((
                expected_camera["vid"], expected_camera["pid"],
                private["identity_kind"], private["identity"],
            )),
        ),
        "serial_hash": private_id(identity_salt, private["identity"])
        if private["identity_kind"] == "serial" else None,
        "controls_snapshot_sha256": sha256_bytes(results["v4l2_all"].stdout)
        if results["v4l2_all"].returncode == 0 else None,
    })
    source = {
        "git_commit": results["git_commit"].stdout.decode(errors="replace").strip()
        if results["git_commit"].returncode == 0 else None,
        "dirty": source_dirty,
        "dirty_patch_sha256": sha256_bytes(
            results["git_status"].stdout + results["git_diff"].stdout
        ) if source_dirty else None,
    }
    build = dict(public["build"])
    compiler_lines = results["compiler"].stdout.decode(errors="replace").splitlines()
    build.update({
        "binary_sha256": sha256_file(binary),
        "config_sha256": sha256_file(config_path),
        "compiler": compiler_lines[0]
        if results["compiler"].returncode == 0 and compiler_lines else None,
        "compiler_artifact_sha256": sha256_bytes(results["compiler"].stdout)
        if results["compiler"].returncode == 0 else None,
    })
    doctor_sha256 = sha256_bytes(results["doctor"].stdout) if doctor_valid else None
    kernel = dict(public["kernel"])
    kernel["hardware_snapshot_sha256"] = doctor_sha256
    gstreamer = dict(public["gstreamer"])
    gstreamer["plugin_sha256"] = plugin_hashes
    gstreamer["version_artifact_sha256"] = sha256_bytes(results["gst_version"].stdout)
    if results["gst_version"].returncode != 0:
        gstreamer["version_artifact_sha256"] = None
    ffmpeg = dict(public["ffmpeg"])
    ffmpeg.update({
        "binary_sha256": sha256_file(ffmpeg_binary),
        "build_artifact_sha256": sha256_bytes(results["ffmpeg_version"].stdout)
        if results["ffmpeg_version"].returncode == 0 else None,
    })

    manifest = {
        "schema_version": 1, "run_id": run_id,
        "phase": "inventory" if fixture["status"] == "pending" else "closing",
        "parent_run_id": public.get("parent_run_id"),
        "captured_at": captured.isoformat(), "timezone": "UTC",
        "source": source, "build": build,
        "os": dict(public["os"]), "kernel": kernel,
        "cpu": dict(public["cpu"]), "camera": camera_public,
        "gstreamer": gstreamer, "ffmpeg": ffmpeg,
        "mpp": mpp, "network": dict(public["network"]),
        "storage": dict(public["storage"]), "clock": dict(public["clock"]),
        "fixture": fixture,
        "doctor": {
            "artifact_sha256": doctor_sha256,
        },
        "commands": [command_summary(name, results[name]) for name in sorted(results)],
        "limitations": list(public.get("limitations", [])), "gate": gate,
    }
    public_run.mkdir(parents=True)
    manifest_path = public_run / "manifest.json"
    payload = (json.dumps(manifest, indent=2, sort_keys=True) + "\n").encode()
    manifest_path.write_bytes(payload)
    (public_run / "manifest.sha256").write_text(
        f"{sha256_bytes(payload)}  manifest.json\n", encoding="ascii"
    )
    return manifest_path, gate["status"]


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--config", required=True, type=Path)
    parser.add_argument("--private-root", type=Path, default=Path("artifacts/w1/e1"))
    parser.add_argument("--public-root", type=Path, default=Path("evidence/w1/manifests"))
    args = parser.parse_args()
    try:
        path, status = collect(args.config, args.private_root, args.public_root)
    except (OSError, ValueError, json.JSONDecodeError, KeyError) as error:
        print(f"collect_w1_e1: {error}", file=sys.stderr)
        return 2
    print(f"manifest: {path}\nE1 gate: {status}")
    return {"achieved": 0, "not_achieved": 1, "in_progress": 3}[status]


if __name__ == "__main__":
    raise SystemExit(main())