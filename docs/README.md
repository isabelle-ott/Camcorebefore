# CamCore

本文档主要介绍 CamCore 的源码结构、构建测试和 H.264 录像用法，并提供冲刺、接口、学习笔记和历史文档的阅读入口。

CamCore is a C++17 project for building and validating a bounded Linux camera
capture and multimedia runtime.

## 文档导航

| 要查什么 | 从这里开始 |
| --- | --- |
| 在这台电脑上运行 CamCore | [本机运行手册](guides/local-runbook.md) · [无摄像头生成样片](guides/local-runbook.md#无摄像头也能生成一个视频) |
| 当前做到哪一步、还缺什么证据 | [冲刺进度](sprint-progress.md) · [后续任务](sprint/next-steps.md) |
| 三天冲刺的执行与排障 | [Day 1 单帧采集清单](sprint/day1-checklist.md) · [Day 2 录像清单](sprint/day2-checklist.md) · [Day 2 问题与修复](sprint/day2-issues.md) |
| 协作与验收规则 | [仓库协作指南](guides/repository-guidelines.md) |
| 接口约定 | [Doctor 诊断报告](reference/doctor_contract.md) · [UniqueFd 所有权](reference/unique-fd.md) |
| 学习与排障笔记 | [学习日志](learn_log/README.md) |
| 历史计划与交接 | [早期 16 周路线](archive/final_misson.md) · [W1 计划与复盘](archive/w1/) · [W2 合同](archive/w2/) · [早期交接快照](archive/agent_snapshots/) |

## 源码阅读入口

| 目录 | 职责 |
| --- | --- |
| [src/cli](../src/cli/) | 从 `main.cpp` 找到命令入口。`h264_record_command.cpp` 串起一次录像的采集、编码和停止。 |
| [src/capture](../src/capture/) | 探测摄像头、管理 V4L2 缓冲区。采集生产者把有效帧复制到帧池，归还驱动缓冲区，再将帧交给队列。 |
| [src/frame](../src/frame/) | 固定大小的帧池和有界队列。这里定义一帧的存储如何借出、在线程间移交和归还。 |
| [src/media](../src/media/) | 消费队列里的 JPEG 帧，通过 GStreamer 编码 H.264 并完成 MP4 封装。 |
| [src/platform](../src/platform/) | Linux 文件描述符、内存映射和子进程等基础资源。 |
| [src/doctor](../src/doctor/) | 汇总系统、摄像头和媒体环境的探测结果，生成 `doctor --json` 报告。 |

读录像链路可从 [录像命令](../src/cli/h264_record_command.cpp) 进入，沿 [采集生产者](../src/capture/capture_producer.cpp) → [帧队列](../src/frame/bounded_frame_queue.hpp) → [H.264 写入器](../src/media/gstreamer_h264_writer.cpp) 跟踪一帧。[tests/](../tests/) 按相同模块放置测试，对外接口集中在 [include/camcore/](../include/camcore/)。

## Build And Test

The first configuration downloads GoogleTest through CMake `FetchContent`.
Run the following commands from the repository root:

```bash
cmake -S . -B build-ninja -G Ninja -DBUILD_TESTING=ON
cmake --build build-ninja
ctest --test-dir build-ninja --output-on-failure
```

The root `Makefile` provides shortcuts for the same workflow:

- `make` configures and builds the project.
- `make test` configures, builds, and runs the tests.
- `make clean` removes compiled targets from `build-ninja`.
- `make help` lists the available shortcuts.

## Doctor Contract

The versioned JSON fields and probe status semantics are documented in
[`docs/reference/doctor_contract.md`](reference/doctor_contract.md). Tests enforce the required
field names, field types, and allowed probe status values.

## Day 2 H.264 Recording (MVP)

The Day 2 path is a fixed-format, single-consumer recording command:

```text
camcore record-h264 --device /dev/video0 --output out.mp4 --frames 90 --json
```

It captures `MJPG 1280x720@30` through the fixed frame pool and bounded queue,
then sends JPEG payloads to a programmatic GStreamer pipeline ending in
`x264enc ! h264parse ! mp4mux ! filesink`. `--frames` counts successful
`appsrc` pushes. The output is written to a same-directory temporary file and
published without overwriting an existing destination only after EOS/muxer
finalization succeeds.

The build requires GStreamer Core/App development headers and metadata, plus
the runtime elements `appsrc`, `jpegparse`, `jpegdec`, `videoconvert`,
`x264enc`, `h264parse`, `mp4mux`, and `filesink`. If they are installed under a
non-system prefix, pass that prefix explicitly:

```text
cmake -S . -B build-ninja -G Ninja -DBUILD_TESTING=ON \
  -DCAMCORE_GSTREAMER_ROOT=/path/to/prefix
```

The Day 2 host evidence uses a temporary prefix outside the repository; it is
not a substitute for installing and verifying native dependencies on the
Orange Pi target. RTSP server support is intentionally deferred to Day 3.
