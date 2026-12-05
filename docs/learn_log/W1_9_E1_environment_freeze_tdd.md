# W1 第 9 点：E1 环境冻结实操教程

本文档主要讲解原 W1 计划如何编写和测试 E1 环境信息采集工具，并在板端用本地配置记录可供复查的环境基线。

这份教程只完成 `docs/archive/w1/W1.md` 的第 9 点，不把第 10 点 fixture
生成和第 11 点通用 validator 提前塞进来。

做完后，你会得到：

```text
configs/w1/e1.example.json          # 可提交的配置模板
configs/w1/e1.local.json            # 板端真实配置，不提交
tools/collect_w1_e1.py              # 单文件采集工具
tests/tools/collect_w1_e1_test.py   # 工具测试

artifacts/w1/e1/<run-id>/            # 私有原始输出，不提交
evidence/w1/manifests/<run-id>/      # 脱敏 manifest，可以提交
```

本节不修改 CMake，也不新增 C++ manifest validator。原因很直接：

- E1 采集是低频证据工具，不是 CamCore 实时数据路径，用 Python 标准库更短。
- 第 11 点才要求通用 schema/validator；现在做会重复和越界。
- 现有 `camcore doctor --json` 已经负责能力探测，本节只把它作为一次 run 的证据。

## 1. 先理解这一步在做什么

Doctor 与 manifest 不是同一个东西：

| 内容 | 回答的问题 |
| --- | --- |
| `camcore doctor --json` | 当前 OS、kernel、CPU、camera、GStreamer、MPP 能否被探测 |
| `manifest.json` | 这次实验用哪个 commit、二进制、配置、设备、插件、输入和命令 |

摄像头路径也要分层理解：

```text
USB 摄像头 -> USB interface -> uvcvideo -> /dev/videoN
           -> open() -> 当前进程 fd -> ioctl/mmap/read
```

fd 只是某个进程里的整数索引，不是摄像头本身。`/dev/video0` 也可能在重插后变化，
所以本地配置使用已确认的 `/dev/v4l/by-id/...`，公开 manifest 只保存当前
`/dev/videoN`、VID/PID 和加盐哈希。

第 9 点实际要跑两次：

```text
inventory run
  fixture = pending
  gate = in_progress
          |
          | 完成第 10.4 点的固定 fixture
          v
closing run
  fixture = ready
  gate = achieved
```

第一次返回 `3` 是诚实地表示“等待 E2”，不是程序坏了。第二次必须创建新的 run，
不能修改旧 manifest。

## 2. 开始前确认

在 Orange Pi 的仓库根目录执行：

```bash
pwd
git status --short
cmake --build build-ninja
ctest --test-dir build-ninja --output-on-failure
build-ninja/camcore doctor --json
```

要求：

- `pwd` 是板端 CamCore 仓库。
- 当前第 8 点已经完成，Doctor 能输出合法 JSON。
- 摄像头接在 Orange Pi 上。
- `v4l2-ctl`、FFmpeg、GStreamer、`ip`、`ethtool` 和 `tc` 已安装。
- 正式 run 前工作区必须干净。

若某个工具没有安装，先记录这个事实并补齐依赖；不要把
`command not found` 写成“硬件不支持”。

## 3. 建立目录和忽略规则

执行：

```bash
mkdir -p configs/w1 tests/tools tools
```

在 `.gitignore` 末尾增加：

```gitignore
# W1/E1 本地配置和可能含身份信息的原始输出
configs/w1/*.local.json
artifacts/
```

为什么这样分：

- `e1.local.json` 含设备别名、serial/USB path 和本机绝对路径，只能留本地。
- `artifacts/` 保存完整 argv、stdout、stderr，可能含 IP、用户名或 serial。
- `evidence/w1/manifests/` 只保存哈希和经过筛选的公开字段，可以进入 Git。

## 4. TDD 第一步：先写测试

新建 `tests/tools/collect_w1_e1_test.py`，写入：

```python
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
```

先运行：

```bash
python3 -m unittest -v tests/tools/collect_w1_e1_test.py
```

此时 `tools/collect_w1_e1.py` 还不存在，预期 RED 是导入失败。这个 RED 有意义，
因为测试要求的工具确实尚未实现；不要故意写错断言制造假 RED。

这 15 个测试冻结了最重要的行为：

- inventory 只能是 `in_progress`；
- fixture 就绪后才可能 `achieved`；
- dirty tree 不能通过正式 Gate；
- 原始 identity 和本机路径不能进入公开 manifest；
- 外部命令不经过 shell；
- 占位符和未解析变量会被拒绝；
- 私有原始文件权限是 `0600`；
- 截断输出会显式标记，失效的 by-id 不会进入公开 manifest；
- closing 必须引用可校验的 inventory，MPP inventory 和 sample 证据不能伪造；
- FFmpeg 执行路径与被哈希路径一致，同一秒运行也会得到不同 run ID。

## 5. TDD 第二步：实现最小 collector

新建 `tools/collect_w1_e1.py`，写入：

```python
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
```

这份代码看起来比普通脚本多一些检查，但每部分只有一个职责：

| 代码 | 为什么存在 |
| --- | --- |
| `validate_config()` | 阻止占位符、重复命令和敏感 public 字段混入正式 run |
| `expand_argv()` | 只替换参数，不拼 shell 字符串 |
| `execute()` | `shell=False`、超时、最多保留 1 MiB，并把截断标成 Gate blocker |
| `save_private()` | argv 和有界 stdout/stderr 留在 `artifacts/`，文件权限 `0600` |
| `private_id()` | 同一 salt 能关联同一设备，但公开文件无法看到原 identity |
| `decide_gate()` | 校验 parent、MPP 和 smoke，再区分失败、pending 与 achieved |
| `collect()` | 时间戳加随机后缀生成新 run，绝不覆盖旧 run |

这里没有尝试做一个通用 JSON schema 引擎。那是第 11 点的职责。

## 6. 跑 GREEN 和覆盖率

再次执行：

```bash
python3 -m unittest -v tests/tools/collect_w1_e1_test.py
python3 -m coverage erase
python3 -m coverage run \
  --include='*/tools/collect_w1_e1.py' \
  -m unittest tests/tools/collect_w1_e1_test.py
python3 -m coverage report --show-missing --fail-under=80
```

预期：

```text
Ran 15 tests
OK
TOTAL ... 80%
```

如果没有 `coverage` 模块，先确认当前 Python 环境；不要因此跳过项目要求的 80%。
工具只使用 Python 标准库，`coverage` 仅用于测量测试覆盖率。

## 7. 新建配置模板

新建 `configs/w1/e1.example.json`，写入：

```json
{
  "public": {
    "parent_run_id": null,
    "build": {
      "type": "Debug",
      "flags": ["-Wall", "-Wextra", "-Werror", "-Wpedantic"]
    },
    "os": {
      "id": "ubuntu",
      "version": "REPLACE_OS_VERSION",
      "image_reference": "REPLACE_IMAGE_FILENAME",
      "image_sha256": "REPLACE_IMAGE_SHA256"
    },
    "kernel": {
      "release": "REPLACE_UNAME_RELEASE",
      "machine": "aarch64",
      "config_reference": "/boot/config-REPLACE_UNAME_RELEASE"
    },
    "cpu": {
      "arch": "aarch64",
      "model": "Orange Pi 5 Plus",
      "governor": "REPLACE_GOVERNOR_OR_UNKNOWN",
      "temperature_context": "idle before smoke; see temperature artifact"
    },
    "camera": {
      "vid": "2bc5",
      "pid": "0501",
      "driver": "uvcvideo",
      "target": {"width": 1280, "height": 720, "fps": 30, "format": "MJPG"}
    },
    "gstreamer": {
      "version": "REPLACE_GSTREAMER_VERSION",
      "software_encoder": "REPLACE_ENCODER",
      "required_plugins": [
        "v4l2src", "jpegparse", "jpegdec", "videoconvert",
        "appsrc", "appsink", "h264parse", "REPLACE_ENCODER"
      ]
    },
    "ffmpeg": {"version": "REPLACE_FFMPEG_VERSION"},
    "mpp": {
      "status": "unknown",
      "reason": "pending_e2_fixture",
      "recheck_after": "2026-08-05"
    },
    "network": {
      "interface": "REPLACE_INTERFACE",
      "driver": "REPLACE_DRIVER",
      "link": "REPLACE_LINK_STATE",
      "mtu": 1500,
      "offload": "see command artifact",
      "qdisc": "see command artifact"
    },
    "storage": {
      "device": "REPLACE_BLOCK_DEVICE",
      "filesystem": "REPLACE_FILESYSTEM",
      "mount_options": "REPLACE_MOUNT_OPTIONS",
      "free_bytes": 0
    },
    "clock": {
      "source": "CLOCK_MONOTONIC",
      "sync_state": "REPLACE_NTP_SYNC_STATE"
    },
    "limitations": ["MPP native sample waits for the E2 fixture"]
  },
  "private": {
    "project_root": "/home/ubuntu/camcore",
    "binary": "build-ninja/camcore",
    "ffmpeg_binary": "/usr/bin/ffmpeg",
    "camera_device": "/dev/v4l/by-id/REPLACE_CONFIRMED_CAMERA",
    "identity": "REPLACE_SERIAL_OR_ID_PATH",
    "identity_kind": "serial",
    "storage_target": "/home/ubuntu/camcore",
    "plugin_files": {
      "v4l2src": "REPLACE_PLUGIN_FILE",
      "jpegparse": "REPLACE_PLUGIN_FILE",
      "jpegdec": "REPLACE_PLUGIN_FILE",
      "videoconvert": "REPLACE_PLUGIN_FILE",
      "appsrc": "REPLACE_PLUGIN_FILE",
      "appsink": "REPLACE_PLUGIN_FILE",
      "h264parse": "REPLACE_PLUGIN_FILE",
      "REPLACE_ENCODER": "REPLACE_PLUGIN_FILE"
    },
    "fixture": null,
    "mpp_output": null,
    "mpp_authority": null
  },
  "commands": [
    {"name": "doctor", "argv": ["{binary}", "doctor", "--json"]},
    {"name": "git_commit", "argv": ["git", "-C", "{root}", "rev-parse", "HEAD"]},
    {"name": "git_status", "argv": ["git", "-C", "{root}", "status", "--porcelain=v1"]},
    {"name": "git_diff", "argv": ["git", "-C", "{root}", "diff", "--binary", "HEAD"]},
    {"name": "compiler", "argv": ["c++", "--version"]},
    {"name": "os_release", "argv": ["cat", "/etc/os-release"]},
    {"name": "uname", "argv": ["uname", "-srmo"]},
    {"name": "lscpu", "argv": ["lscpu"]},
    {"name": "cpu_governor", "argv": ["cat", "/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor"]},
    {"name": "temperature", "argv": ["cat", "/sys/class/thermal/thermal_zone0/temp"]},
    {"name": "camera_udev", "argv": ["udevadm", "info", "--query=property", "--name", "{camera}"]},
    {"name": "v4l2_all", "argv": ["v4l2-ctl", "--device", "{camera}", "--all"]},
    {"name": "v4l2_formats", "argv": ["v4l2-ctl", "--device", "{camera}", "--list-formats-ext"]},
    {"name": "uvc_smoke", "timeout": 20, "argv": ["v4l2-ctl", "--device", "{camera}", "--set-fmt-video=width={width},height={height},pixelformat=MJPG", "--set-parm={fps}", "--stream-mmap=4", "--stream-count=150", "--stream-to=/dev/null"]},
    {"name": "ffmpeg_version", "argv": ["{ffmpeg_binary}", "-hide_banner", "-version"]},
    {"name": "ffmpeg_smoke", "timeout": 25, "argv": ["{ffmpeg_binary}", "-hide_banner", "-loglevel", "info", "-f", "v4l2", "-input_format", "mjpeg", "-video_size", "{width}x{height}", "-framerate", "{fps}", "-i", "{camera}", "-t", "5", "-map", "0:v:0", "-c:v", "copy", "-f", "null", "-"]},
    {"name": "gst_version", "argv": ["gst-inspect-1.0", "--version"]},
    {"name": "gst_plugins", "argv": ["gst-inspect-1.0"]},
    {"name": "gst_capture_smoke", "timeout": 25, "argv": ["gst-launch-1.0", "-e", "v4l2src", "device={camera}", "num-buffers=150", "!", "image/jpeg,width={width},height={height},framerate={fps}/1", "!", "jpegparse", "!", "fakesink", "sync=false"]},
    {"name": "gst_h264_smoke", "timeout": 30, "argv": ["gst-launch-1.0", "-e", "v4l2src", "device={camera}", "num-buffers=150", "!", "image/jpeg,width={width},height={height},framerate={fps}/1", "!", "jpegparse", "!", "jpegdec", "!", "videoconvert", "!", "{encoder}", "!", "h264parse", "!", "fakesink", "sync=false"]},
    {"name": "mpp_device", "argv": ["stat", "/dev/mpp_service"]},
    {"name": "mpp_libraries", "argv": ["ldconfig", "-p"]},
    {"name": "mpp_sample_inventory", "timeout": 20, "argv": ["find", "/usr", "/opt", "-maxdepth", "5", "-type", "f", "-iname", "*mpp*"]},
    {"name": "mpp_kernel_log", "argv": ["journalctl", "-k", "--since=-2 min", "--no-pager"]},
    {"name": "ip_link", "argv": ["ip", "-details", "-json", "link", "show", "dev", "{interface}"]},
    {"name": "ip_address", "argv": ["ip", "-json", "address", "show", "dev", "{interface}"]},
    {"name": "ip_route", "argv": ["ip", "-json", "route", "show"]},
    {"name": "ethtool_driver", "argv": ["ethtool", "-i", "{interface}"]},
    {"name": "ethtool_link", "argv": ["ethtool", "{interface}"]},
    {"name": "ethtool_offload", "argv": ["ethtool", "-k", "{interface}"]},
    {"name": "qdisc", "argv": ["tc", "-s", "-j", "qdisc", "show", "dev", "{interface}"]},
    {"name": "findmnt", "argv": ["findmnt", "--json", "-T", "{storage}"]},
    {"name": "lsblk", "argv": ["lsblk", "--json", "-o", "NAME,TYPE,SIZE,FSTYPE,MOUNTPOINTS,MODEL"]},
    {"name": "df", "argv": ["df", "-B1", "{storage}"]},
    {"name": "clock", "argv": ["timedatectl", "show", "-p", "NTPSynchronized", "-p", "Timezone"]}
  ]
}
```

提交的是这个 example。然后在 Orange Pi 上复制本地版本：

```bash
cp configs/w1/e1.example.json configs/w1/e1.local.json
```

不要立刻运行 collector。先把所有 `REPLACE_*` 换成板端真实值：

```bash
rg -n 'REPLACE_' configs/w1/e1.local.json
python3 -m json.tool configs/w1/e1.local.json >/dev/null
```

第一条最终必须没有输出，第二条必须返回 `0`。

### 7.1 确认摄像头

```bash
ls -l /dev/v4l/by-id/
readlink -f /dev/v4l/by-id/你的摄像头链接
udevadm info --query=property --name /dev/v4l/by-id/你的摄像头链接
```

填写：

- `private.camera_device`：确认过的 by-id 路径。
- `private.identity`：优先 `ID_SERIAL_SHORT`；没有 serial 才用 `ID_PATH`。
- `private.identity_kind`：对应填写 `serial` 或 `usb_path`。
- `public.camera.vid/pid/driver`：来自同一次 udev 输出。

不要把 `ID_SERIAL_SHORT` 或 `ID_PATH` 放进 `public`。

### 7.2 确认软件版本和插件文件

```bash
gst-inspect-1.0 --version
gst-inspect-1.0 v4l2src
gst-inspect-1.0 jpegparse
gst-inspect-1.0 jpegdec
gst-inspect-1.0 videoconvert
gst-inspect-1.0 appsrc
gst-inspect-1.0 appsink
gst-inspect-1.0 h264parse
gst-inspect-1.0 x264enc
gst-inspect-1.0 openh264enc
ffmpeg -hide_banner -version
```

选择一个真实存在的软件 H.264 encoder，写入
`public.gstreamer.software_encoder`。同时把它替换到
`required_plugins` 和 `private.plugin_files` 的 key。

每次 `gst-inspect-1.0 ELEMENT` 输出里都有 `Filename`。把实际 `.so` 路径写到
`private.plugin_files`；同一个 `.so` 服务多个 element 时可以重复填写。

### 7.3 确认网络、存储、系统镜像

```bash
ip -br link
ip -json route show
findmnt --json -T .
df -B1 .
uname -r
cat /etc/os-release
```

把实际接口、driver、MTU、文件系统、挂载选项和剩余字节填入 public 字段。
`storage.free_bytes` 不能继续是 `0`。再用 `command -v ffmpeg` 确认并填写
`private.ffmpeg_binary`。

`image_reference` 和 `image_sha256` 指安装 Orange Pi 系统时使用的镜像文件及其
SHA-256：

```bash
sha256sum /实际保存位置/OrangePi镜像.img.xz
```

如果镜像文件已经找不到，不要填一串假哈希。此时 E1 仍不能关闭，应先找回同一镜像
或把环境重新建立在一个可校验的镜像上。

## 8. 先提交工具，再做 inventory run

先确认本地私密文件不会被提交：

```bash
git status --short --ignored
git check-ignore -v configs/w1/e1.local.json artifacts/
```

然后提交 collector、测试、example 和教程。正式 run 必须基于这个干净 commit；
否则 Gate 会返回 `source_tree_dirty`。

在板端以隐藏输入设置 salt：

```bash
read -rsp "CAMCORE_E1_SALT: " CAMCORE_E1_SALT
echo
export CAMCORE_E1_SALT
```

salt 至少 16 个字符。后续 closing run 必须使用同一个 salt，否则同一摄像头会得到
不同的稳定 ID。不要把 salt 写进配置、命令行、Git 或聊天记录。

执行 inventory：

```bash
python3 tools/collect_w1_e1.py --config configs/w1/e1.local.json
echo "exit=$?"
```

理想输出：

```text
manifest: evidence/w1/manifests/<run-id>/manifest.json
E1 gate: in_progress
exit=3
```

此时应有：

```text
artifacts/w1/e1/<run-id>/commands/...       私有完整证据
evidence/w1/manifests/<run-id>/manifest.json
evidence/w1/manifests/<run-id>/manifest.sha256
```

检查 manifest 和哈希：

```bash
python3 -m json.tool evidence/w1/manifests/<run-id>/manifest.json
cd evidence/w1/manifests/<run-id>
sha256sum -c manifest.sha256
```

再回到仓库根目录做泄露检查：

```bash
rg -n '/home/|/dev/v4l/by-id/|ID_SERIAL_SHORT=|ID_PATH=' \
  evidence/w1/manifests/<run-id>
```

这条命令应无输出。`serial_hash` 这个字段名可以存在，原始 serial 值不能存在。

如果退出码是 `1`，查看 `gate.blockers`。它表示 UVC/FFmpeg/GStreamer、
网络/存储命令、Doctor JSON、plugin hash 或 clean tree 仍有问题，不是正常 pending。

## 9. 完成第 10.4 后回来关闭 E1

第 10.4 点生成固定 fixture 后，不要编辑 inventory manifest。修改本地配置：

```json
"parent_run_id": "上一次 inventory 的 run-id"
```

把 `private.fixture` 从 `null` 改成：

```json
"fixture": {
  "manifest": "fixtures/w1/w1-fixture-manifest.json",
  "file": "fixtures/w1/canonical-1280x720-nv12.yuv",
  "seed": 20260729
}
```

collector 会验证 `parent_run_id` 指向同一 public root 下一个带正确 sidecar 哈希的
inventory manifest；随便填写字符串不能通过。

MPP 的 `ldconfig -p` 和 sample inventory 必须真实执行成功。若当前镜像确实找不到可运行 native sample，
保持 `unknown`，但必须换掉旧原因并保留复查日期：

```json
"mpp": {
  "status": "unknown",
  "reason": "native_sample_not_available_after_inventory",
  "recheck_after": "2026-08-05"
}
```

“命令没找到”不能写成 `unsupported`。只有权威证据证明不支持时才可以使用
`unsupported`，并把权威材料路径填入 `private.mpp_authority`，由 collector 计算哈希。

如果找到 sample，把实际 argv 作为名为 `mpp_sample` 的命令插在
`mpp_kernel_log` 前面，同时设置 `private.mpp_output`；argv 可使用 `{fixture}` 和
`{mpp_output}` 占位符。不要猜 sample 参数。只有 sample 返回 0、输出文件存在且
随后 `journalctl` 成功保存内核日志时，才写 `verified`。

确认工作区再次干净，重新输入同一个 salt，再运行：

```bash
python3 tools/collect_w1_e1.py --config configs/w1/e1.local.json
echo "exit=$?"
```

这次会用“UTC 秒级时间戳 + 8 位随机十六进制后缀”创建新的 closing run；即使同一秒重试也不会复用目录。理想结果是：

```text
E1 gate: achieved
exit=0
```

如果仍返回 `1`，不要改 manifest 掩盖失败；修复 `gate.blockers` 后创建另一个新 run。

## 10. 为什么这个版本够用

这个实现覆盖了第 9 点要求的边界：

- manifest 由工具生成，并有 schema version、run ID 和 SHA-256。
- Doctor JSON 被保存为私有 artifact，公开 manifest 只引用其哈希。
- UVC、FFmpeg、GStreamer、MPP inventory、网络、存储和 clock 都保存 argv、
  stdout、stderr、exit code 与哈希；截断会阻止 Gate 通过。
- 二进制、配置、插件和 fixture 都有 SHA-256。
- camera identity 经过 salt 哈希；原始身份和本机路径不进入公开证据。
- `unknown` MPP 必须有原因与复查日期，不能伪装成 unsupported。
- inventory 与 closing 使用唯一 run ID，closing 会验证父 manifest 和 sidecar。
- 工具单元/集成测试覆盖率达到 80%。

它没有做第 11 点的通用 validator、C++ schema 类型、ASan 覆盖或跨语言 CLI，
因为那些不是第 9 点的工作。

## 11. 最终完成清单

只有全部满足，才把第 9 点标为完成：

- [ ] 15 个 Python 测试通过，collector 行覆盖率至少 80%。
- [ ] example 可提交，local config 和 `artifacts/` 被 Git 忽略。
- [ ] 正式 run 的 `source.dirty` 是 `false`。
- [ ] Astra Pro 的 VID/PID、`uvcvideo` 和目标 node 已确认。
- [ ] UVC、FFmpeg、GStreamer capture、software H.264 smoke 返回 `0`。
- [ ] MPP 有 verified、权威 unsupported，或带 reason/deadline 的 unknown。
- [ ] 网络、存储和 clock 原始输出存在。
- [ ] plugin、binary、config、fixture 和 manifest 哈希可复核。
- [ ] inventory run 被保留，状态是 `in_progress`。
- [ ] closing run 使用新 run ID，并通过 parent manifest/sidecar 校验。
- [ ] MPP sample inventory 成功；若尝试 native sample，内核日志也成功保存。
- [ ] closing manifest 的 `gate.status` 是 `achieved`，collector 返回 `0`。
- [ ] 公开目录没有 serial、USB path、用户名、本机绝对路径或原始网络地址。

你现在的第一步就是创建测试文件并跑出 RED；不是先写 500 行 validator。
