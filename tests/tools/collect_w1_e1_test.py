from __future__ import annotations

from copy import deepcopy
from datetime import datetime, timezone
import json
from pathlib import Path
import stat
import sys
import tempfile
import unittest
from unittest import mock


TOOLS = Path(__file__).resolve().parents[2] / "tools"
sys.path.insert(0, str(TOOLS))
import collect_w1_e1 as e1  # noqa: E402


class CollectorTest(unittest.TestCase):
    def setUp(self) -> None:
        self.temporary = tempfile.TemporaryDirectory()
        self.base = Path(self.temporary.name)
        self.root = self.base / "repo"
        self.root.mkdir()
        (self.root / "camcore").write_bytes(b"binary")
        (self.root / "ffmpeg").write_bytes(b"ffmpeg")
        (self.root / "plugin.so").write_bytes(b"plugin")
        plugin_names = ["v4l2src", "jpegparse", "jpegdec", "encoder"]
        self.config = {
            "public": {
                "build": {"type": "Debug", "flags": ["-Wall"]},
                "os": {
                    "id": "ubuntu", "version": "22.04",
                    "image_reference": "orangepi-image.img.xz",
                    "image_sha256": "0123456789abcdef" * 4,
                },
                "kernel": {"config_reference": "/boot/config-current"},
                "cpu": {
                    "arch": "aarch64", "model": "Orange Pi 5 Plus",
                    "governor": "performance", "temperature_context": "idle",
                },
                "camera": {
                    "vid": "2bc5", "pid": "0501", "driver": "uvcvideo",
                    "target": {"width": 1280, "height": 720, "fps": 30, "format": "MJPG"},
                },
                "gstreamer": {
                    "version": "1.20.3", "software_encoder": "x264enc",
                    "required_plugins": plugin_names,
                },
                "ffmpeg": {"version": "4.4.2"},
                "mpp": {
                    "status": "unknown", "reason": "pending_e2_fixture",
                    "recheck_after": "2026-08-05",
                },
                "network": {
                    "interface": "eth0", "driver": "r8169", "link": "up",
                    "mtu": 1500, "offload": "see artifact", "qdisc": "see artifact",
                },
                "storage": {
                    "device": "/dev/mmcblk0p2", "filesystem": "ext4",
                    "mount_options": "rw", "free_bytes": 1000000,
                },
                "clock": {"source": "CLOCK_MONOTONIC", "sync_state": "yes"},
                "limitations": ["MPP sample pending"],
            },
            "private": {
                "project_root": str(self.root), "binary": "camcore",
                "ffmpeg_binary": str(self.root / "ffmpeg"),
                "camera_device": "/dev/video0", "identity": "SECRET-SERIAL",
                "identity_kind": "serial", "storage_target": str(self.root),
                "plugin_files": {name: "plugin.so" for name in plugin_names},
                "fixture": None, "mpp_output": None, "mpp_authority": None,
            },
            "commands": [
                {"name": name, "argv": ["/bin/true"]}
                for name in sorted(e1.REQUIRED_SUCCESS | e1.REQUIRED_EVIDENCE)
            ],
        }
        self.config_path = self.base / "e1.local.json"
        self.now = datetime(2026, 7, 29, 1, 2, 3, tzinfo=timezone.utc)

    def tearDown(self) -> None:
        self.temporary.cleanup()

    def write_config(self, config: dict | None = None) -> None:
        self.config_path.write_text(json.dumps(config or self.config), encoding="utf-8")

    def write_inventory_parent(self) -> str:
        parent_run_id = "20260728T010203Z_deadbeef"
        parent_dir = self.base / "public" / parent_run_id
        parent_dir.mkdir(parents=True)
        parent = {
            "schema_version": 1, "run_id": parent_run_id,
            "phase": "inventory", "fixture": {"status": "pending"},
            "gate": {"status": "in_progress"},
        }
        manifest_path = parent_dir / "manifest.json"
        payload = json.dumps(parent).encode()
        manifest_path.write_bytes(payload)
        (parent_dir / "manifest.sha256").write_text(
            f"{e1.sha256_bytes(payload)}  manifest.json\n", encoding="ascii"
        )
        return parent_run_id

    def closing_config(self) -> dict:
        (self.root / "fixture.json").write_text("{}", encoding="utf-8")
        (self.root / "fixture.nv12").write_bytes(b"nv12")
        parent_run_id = self.write_inventory_parent()
        closing = deepcopy(self.config)
        closing["private"] = {
            **closing["private"],
            "fixture": {"manifest": "fixture.json", "file": "fixture.nv12", "seed": 7},
        }
        closing["public"] = {
            **closing["public"], "parent_run_id": parent_run_id,
            "mpp": {
                "status": "unknown", "reason": "native_sample_not_available",
                "recheck_after": "2026-08-05",
            },
        }
        return closing

    @staticmethod
    def success_runner(name: str, _argv: list[str], _timeout: int) -> e1.Result:
        outputs = {
            "doctor": b'{"schema_version":1}',
            "git_commit": b"abc123\n",
            "git_status": b"",
            "git_diff": b"",
            "camera_udev": (
                b"ID_VENDOR_ID=2bc5\nID_MODEL_ID=0501\n"
                b"ID_USB_DRIVER=uvcvideo\nID_SERIAL_SHORT=SECRET-SERIAL\n"
            ),
        }
        return e1.Result(0, outputs.get(name, b"ok\n"), b"")

    def test_inventory_run_is_private_and_waits_for_fixture(self) -> None:
        self.write_config()
        manifest_path, status = e1.collect(
            self.config_path, self.base / "private", self.base / "public",
            runner=self.success_runner, now=self.now, salt="0123456789abcdef",
        )

        manifest_text = manifest_path.read_text(encoding="utf-8")
        manifest = json.loads(manifest_text)
        self.assertEqual(status, "in_progress")
        self.assertEqual(manifest["gate"]["blockers"], ["pending_e2_fixture"])
        self.assertNotIn("SECRET-SERIAL", manifest_text)
        self.assertNotIn(str(self.root), manifest_text)
        raw = self.base / "private" / manifest_path.parent.name / "commands/doctor/stdout.bin"
        self.assertEqual(raw.read_bytes(), b'{"schema_version":1}')
        self.assertEqual(stat.S_IMODE(raw.stat().st_mode), 0o600)

    def test_closing_run_is_achieved_with_ready_fixture(self) -> None:
        closing = self.closing_config()
        self.write_config(closing)

        manifest_path, status = e1.collect(
            self.config_path, self.base / "private", self.base / "public",
            runner=self.success_runner, now=self.now, salt="0123456789abcdef",
        )

        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        self.assertEqual(status, "achieved")
        self.assertEqual(manifest["fixture"]["fixture_sha256"], e1.sha256_bytes(b"nv12"))

    def test_closing_without_inventory_parent_is_rejected(self) -> None:
        closing = self.closing_config()
        closing["public"] = {**closing["public"], "parent_run_id": None}
        self.write_config(closing)

        _path, status = e1.collect(
            self.config_path, self.base / "private", self.base / "public-closing",
            runner=self.success_runner, now=self.now, salt="0123456789abcdef",
        )
        self.assertEqual(status, "not_achieved")

    def test_failed_mpp_inventory_blocks_closing(self) -> None:
        closing = self.closing_config()
        self.write_config(closing)

        def runner(name: str, argv: list[str], timeout: int) -> e1.Result:
            if name == "mpp_sample_inventory":
                return e1.Result(127, b"", b"missing")
            return self.success_runner(name, argv, timeout)

        _path, status = e1.collect(
            self.config_path, self.base / "private", self.base / "public",
            runner=runner, now=self.now, salt="0123456789abcdef",
        )
        self.assertEqual(status, "not_achieved")

    def test_ffmpeg_commands_use_the_hashed_binary(self) -> None:
        config = deepcopy(self.config)
        config["commands"] = [
            {
                **command,
                "argv": ["{ffmpeg_binary}", "-version"]
                if command["name"] in {"ffmpeg_version", "ffmpeg_smoke"}
                else command["argv"],
            }
            for command in config["commands"]
        ]
        self.write_config(config)
        observed: dict[str, tuple[str, ...]] = {}

        def runner(name: str, argv: list[str], timeout: int) -> e1.Result:
            observed[name] = tuple(argv)
            return self.success_runner(name, argv, timeout)

        e1.collect(
            self.config_path, self.base / "private", self.base / "public",
            runner=runner, now=self.now, salt="0123456789abcdef",
        )
        expected = str(self.root / "ffmpeg")
        self.assertEqual(observed["ffmpeg_version"][0], expected)
        self.assertEqual(observed["ffmpeg_smoke"][0], expected)

    def test_same_second_can_create_distinct_runs(self) -> None:
        self.write_config()
        first, _ = e1.collect(
            self.config_path, self.base / "private", self.base / "public",
            runner=self.success_runner, now=self.now, salt="0123456789abcdef",
            run_token="11111111",
        )
        second, _ = e1.collect(
            self.config_path, self.base / "private", self.base / "public",
            runner=self.success_runner, now=self.now, salt="0123456789abcdef",
            run_token="22222222",
        )
        self.assertNotEqual(first.parent, second.parent)

    def test_mpp_kernel_log_command_is_required(self) -> None:
        invalid = deepcopy(self.config)
        invalid["commands"] = [
            command for command in invalid["commands"]
            if command["name"] != "mpp_kernel_log"
        ]
        with self.assertRaisesRegex(ValueError, "mpp_kernel_log"):
            e1.validate_config(invalid)

    def test_dirty_source_cannot_achieve_gate(self) -> None:
        fixture = {"status": "ready"}
        results = {
            name: e1.Result(0, b"", b"")
            for name in e1.REQUIRED_SUCCESS | e1.REQUIRED_EVIDENCE
        }
        gate = e1.decide_gate(
            results, fixture, {"plugin": "a"}, True, True,
            True, True,
            {"status": "unknown", "reason": "sample_missing", "recheck_after": "2026-08-05"},
        )
        self.assertEqual(gate["status"], "not_achieved")
        self.assertIn("source_tree_dirty", gate["blockers"])

    def test_verified_mpp_needs_sample_and_output_hash(self) -> None:
        results = {
            name: e1.Result(0, b"", b"")
            for name in e1.REQUIRED_SUCCESS | e1.REQUIRED_EVIDENCE
        }
        gate = e1.decide_gate(
            results, {"status": "ready"}, {"plugin": "a"},
            True, False, True, True, {"status": "verified"},
        )
        self.assertIn("mpp_verified_without_successful_sample", gate["blockers"])
        self.assertIn("mpp_verified_without_output_hash", gate["blockers"])

    def test_missing_command_does_not_start_a_shell(self) -> None:
        result = e1.execute("missing", ["command-that-does-not-exist-e1"], 1)
        self.assertEqual(result.returncode, 127)

    def test_execute_success_and_file_hash(self) -> None:
        payload = self.base / "payload.bin"
        payload.write_bytes(b"abc")
        result = e1.execute("printf", ["/usr/bin/printf", "abc"], 1)
        self.assertEqual(result, e1.Result(0, b"abc", b""))
        self.assertEqual(e1.sha256_file(payload), e1.sha256_bytes(b"abc"))

    def test_truncated_output_is_reported(self) -> None:
        with mock.patch.object(e1, "MAX_OUTPUT_BYTES", 2):
            result = e1.execute("printf", ["/usr/bin/printf", "abc"], 1)
        self.assertEqual(result.stdout, b"ab")
        self.assertTrue(result.truncated)

    def test_unresolved_camera_alias_is_rejected(self) -> None:
        invalid = deepcopy(self.config)
        invalid["private"] = {
            **invalid["private"],
            "camera_device": "/dev/v4l/by-id/SECRET-SERIAL",
        }
        self.write_config(invalid)
        with self.assertRaisesRegex(ValueError, "resolve to /dev/videoN"):
            e1.collect(
                self.config_path, self.base / "private", self.base / "public",
                runner=self.success_runner, now=self.now, salt="0123456789abcdef",
            )

    def test_unresolved_placeholder_is_rejected(self) -> None:
        with self.assertRaisesRegex(ValueError, "unresolved placeholder"):
            e1.expand_argv(["{missing}"], {"camera": "/dev/video0"})

    def test_example_placeholder_is_rejected(self) -> None:
        invalid = deepcopy(self.config)
        invalid["private"] = {**invalid["private"], "identity": "REPLACE_SERIAL"}
        with self.assertRaisesRegex(ValueError, "still contains"):
            e1.validate_config(invalid)


if __name__ == "__main__":
    unittest.main()