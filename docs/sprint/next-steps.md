# CamCore 接下来的开发任务

本文档主要列出三天冲刺的后续任务，从开发板短录像验收排到单客户端推流，并单列同时录像和直播的扩展方案。

Day 1 已在 Orange Pi 5 Plus 上完成单帧采集，Day 2 已在主机上验证 H.264 录像。本地整理分支 `codex/source-layout` 基于 `feat/w2-core` 的 `4afb421`。源码入口见 [README](../README.md#源码阅读入口)。下一步在板上先录 3 帧。

## 三天 MVP 任务（按优先级）

| 优先级 | 待办 | 验收标准 |
| --- | --- | --- |
| 1 | 已完成 · 修复 GCC 13.3 默认测试构建 | 整理分支保留 `UniqueFd` 自移动测试，使用项目默认编译选项通过全部 237 项 CTest。 |
| 2 | Day 2 · 板端多帧录像 | 确认 GStreamer 的 `x264enc` 可用。用 `record-h264` 先录 3 帧，再录 30 帧。用 `ffprobe` 核对两个 MP4 的实际帧数，用 FFmpeg 完整解码。 |
| 3 | Day 2 · 中途停止与资源释放 | 分别在 `capture-one` 等待取帧、`record-h264` 已写入若干帧时测试 SIGINT 和 SIGTERM。录像应返回 `stopped`、退出码 `7`，部分 MP4 可完整解码。用 `fuser -v /dev/video0` 确认退出后设备无残留占用。[板端验收清单](https://github.com/isabelle-ott/Camcorebefore/blob/4afb421/evidence/day2/20260913-host-media-smoke/target-hil.txt) |
| 4 | Day 3 · 单客户端 RTSP 直播 | 在 `h264parse` 后引出已编码帧并接入 RTSP 服务。局域网播放器能看到真实相机画面，断开后会话释放，停止服务后摄像头可再次打开。 |

## 两项质量缺口

- [ ] **持续帧率**。摄像头支持枚举 `1280×720@30`，历史实采 120 帧耗时 9.76 秒，约 12.3 fps。在板端按实际经过时间复测采集帧数和丢帧数，并对比纯采集与录播同时运行时的结果，定位帧率下降环节。[帧率记录](https://github.com/isabelle-ott/Camcorebefore/blob/4afb421/evidence/day1/20260909-closeout/summary.md)
- [ ] **录像异常路径与覆盖率**。补测下游编码阻塞、超时和出错后的线程退出、文件收尾及设备释放。Day 2 五个新增源文件的历史行覆盖率为 55%，该测量早于最终的 237 项回归。补测后按相同范围重算，与 80% 目标对照。[覆盖率记录](https://github.com/isabelle-ott/Camcorebefore/blob/4afb421/evidence/day2/20260913-host-media-smoke/coverage-summary.txt)

## 新增功能 · 同时录像和直播（已选方案 A）

**一条命令立即开始录像，同时开放直播地址。** 采集一次、H.264 编码一次，在 `h264parse` 后用 `tee` 分两路：录像队列写入 MP4，直播队列送入 RTSP。两路共用分辨率和码率，各用独立的有界队列。

- [ ] **联合验收**。先在无人观看时开始录像，再让客户端接入、变慢、断开并重连。录像应覆盖全过程。直播积压时丢弃过时数据，从带解码参数的下一个关键帧恢复。
- [ ] **停止验收**。主动停止后结束采集、排空录像队列，待 MP4 完成封装后发布文件。确认文件可完整解码、RTSP 会话已关闭、摄像头已释放。
