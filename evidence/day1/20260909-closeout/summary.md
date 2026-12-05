# Day 1 closeout evidence

Date: 2026-09-09 (Asia/Shanghai)  
Source revision: `a4c1a76` with the dirty working tree recorded by
`docs/sprint-progress.md`.

## Code and resource verification

- Normal build and full regression passed 148/148 tests.
- ASan/UBSan build reused local dependencies and passed 148/148 tests with
  `ASAN_OPTIONS=detect_leaks=0`. LeakSanitizer is disabled because it cannot
  run under the sandbox ptrace environment.
- `git diff --check` passed.
- Coverage: all project `src/` 89.3% lines (1206/1350), 94.0% functions
  (126/134); Day 1 resource/V4L2 core 94.4% lines (440/466), 91.8% functions
  (45/49).
- Review follow-up covered maximum `EINTR` retries, unknown kernel enum types,
  partial interval results, size/interval aggregate failures and 32-bit-limit
  rational arithmetic. The target matcher no longer multiplies a potentially
  overflowing denominator. `open_v4l2_device` now forwards a caller-provided
  close-failure sink into `UniqueFd`.
- Final read-only review found no critical, high, or medium correctness issue.
  Day 2 must supply a real diagnostic sink when it wires the complete probe
  report.

Raw outputs: [normal CTest](normal-ctest.txt),
[ASan/UBSan CTest](asan-ubsan-ctest.txt),
[coverage CTest](coverage-ctest.txt),
[coverage summary](coverage-summary.txt), and
[diff check](diff-check.txt).

## Host media verification

The fixed input pipeline generated 30 1280x720 frames at 30 fps through
`x264enc ! h264parse ! mp4mux`. `ffprobe` reported H.264, 1280x720, 30/1 fps,
1 second and 30 decoded frames; a full `ffmpeg -f null -` decode exited 0.
The temporary file SHA-256 was
`3152d907095100ddd4ee6eeaf9588a1cf6a4d5e1302eded6ba67bbad19871eba`.
This proves host software encoding only and is not target-board evidence.

Host RTSP checks reported no `gstreamer-rtsp-server-1.0` pkg-config package and
no `rtspclientsink` element.
The command output is saved in [host-media.txt](host-media.txt).

## Ownership model

The ownership diagram is maintained in
[`docs/archive/w2/W2-core.md`](../../../docs/archive/w2/W2-core.md#43-fdmapping-和-v4l2-node-的层次).
`UniqueFd` owns only the process fd returned by `open`; `MappedRegion` owns an
independent address/length pair and calls `munmap` once. Neither owner owns or
deletes the physical USB camera or `/dev/videoN` node.

## Target-board verification

The board was verified at `ubuntu@10.42.0.2`: Orange Pi 5 Plus, Ubuntu 24.04,
Rockchip 6.1.0 kernel and AArch64. The `ubuntu` account belongs to the `video`
group and can access both `root:video` nodes.

`/dev/video0` is the `uvcvideo` RGB capture node for USB `2bc5:0501`; both its
`by-id` and topology `by-path` links resolve to that node. `/dev/video1` is the
metadata node. `VIDIOC_QUERYCAP` reports Video Capture and Streaming, while
the format enumeration contains the discrete `MJPG 1280x720` interval `1/30`.
The current CamCore V4L2 core was compiled natively on the board and reported:

```text
driver=uvcvideo
effective_caps=0x4200001
target_mjpg_1280x720_interval_1_30=present
cleanup_errno=0
```

A supplementary MMAP capture produced 120 decodable 1280x720 MJPEG frames
and one dropped-buffer report. Although the driver accepted 30 fps, this run
took 9.76 seconds and `v4l2-ctl` settled near 12.9 fps. The mode-support check
passes; sustained 30 fps does not, and the throughput result must be carried
into the Day 3 capture measurement rather than presented as 30 fps runtime
performance.
The interpretation and follow-up procedure are documented in the
[frame-rate mismatch troubleshooting note](../../../docs/learn_log/2026-09-09_day1_frame_rate_mismatch.md).

Board software H.264 is available. FFmpeg `libx264` encoded 90 fixed-input
1280x720@30 frames into a 3-second MP4 in 0.53 seconds; `ffprobe` counted all
90 frames and full decoding exited 0. GStreamer `openh264enc` also produced a
decodable 90-frame file, but emitted `cmInitParaError`, so that warning remains
recorded. The preferred GStreamer `x264enc` element is not installed.

RTSP development prerequisites are not ready: `pkg-config`,
`libgstrtspserver-1.0-dev`, and `rtspclientsink` are absent. Apt has candidates
for the packages, but this verification did not modify the board.

Raw outputs: [target network](target-network.txt) and
[target HIL](target-hil-raw.txt). The HIL log SHA-256 is
`dcab576afbf49188f4ff5156ceb199d8787551815042e3dda0d8713f6408b1b8`.
