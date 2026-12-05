---
title: CamCore 16 周执行与简历掌握路线
aliases:
  - CamCore 最终执行路线
  - CamCore 实习投递路线
date: 2026-07-24
updated: 2026-07-24
status: active
tags:
  - project/camcore
  - roadmap
  - internship
  - linux-multimedia
target_application: 2026-10
planned_finish: 2026-11-11
buffer_until: 2026-11-23
---

# CamCore 16 周执行与简历掌握路线

本文档主要记录早期为实习投递制定的 16 周路线，包括采集与媒体管线的阶段目标、每周时间分配，以及简历和面试所需的掌握证据。

> [!abstract] 路线结论
> CamCore 采用 T 型路线：约 80% 精力用于真实 UVC、V4L2 用户态采集、C++ 有界运行时、GStreamer、录像/RTSP、背压与恢复；约 20% 用于受限的 V4L2/VB2 虚拟驱动。每周 40 小时中，28-30 小时投入 CamCore。9 月底形成第一版可投递成果，10 月开始投实习，项目继续迭代到 W16 收口。
>
> 日历只是目标，Gate 才代表完成。AI 可以提高检索、审查和重复工作的效率，但不能替代独立设计、首次排错、代码解释和验收证据。

## 1. 已确认的约束与取舍

1. 每周总投入约 40 小时，其中 CamCore 28-30 小时，其余用于算法、操作系统、网络、简历和面试。
2. 求职方向不平均铺开，而是以 Linux 多媒体和嵌入式 Linux 应用为主线，以 V4L2/VB2 驱动作为可验证的加分项。
3. 2026 年 10 月是投递起点，不是等待项目全部结束的日期。届时只写已经通过验收的能力。
4. 9 月的承诺线是 E6，W10 冲刺 E7；E7 不是开始投递的前置条件。如果进度偏慢，优先保证 E3-E6 的真实纵向链路可以运行、演示和答辩。
5. 驱动目标为 D2 最低线、D3 目标线。若与 9 月主线冲突，冻结在已经通过的最高 Gate，不能占用后续主线时间。
6. E8/E9 是冲刺项；E10、真实 sensor/CSI/ISP、自研 3A 和真实 IRQ/DMA 驱动不属于本轮完成范围。

### 1.1 当前真实起点

截至 2026-07-24，项目处于 **W1 工程起步阶段**：

- [x] C++17、CMake、Ninja、GoogleTest 和 CTest 骨架已经建立。
- [x] `version()`、`camcore doctor --json` 骨架和两个单元测试已经实现。
- [x] ASan/UBSan 构建链已经做过一次主动检出验证。
- [ ] Doctor 六项真实探测尚未实现，目前仍全部为 `unknown`。
- [ ] 真实 V4L2 capture、GStreamer、RTSP、驱动、背压、恢复和集成测试均未开始。
- [ ] 当前证据只足以证明工程骨架，不足以形成 CamCore 简历成果。

## 2. 什么叫“项目完成”

| 层级 | 完成标准 | 对求职的意义 |
| --- | --- | --- |
| 9 月最低可投递线 | E3 真实 UVC 采集稳定，最好再完成可解码录像；代码、测试和原始记录可展示 | 可以把 CamCore 写为进行中的 V4L2/Linux 项目 |
| 9 月承诺可投递线 | E6：真实采集、一次编码、录像与共享 RTSP 通过 | 可以作为简历主项目，恢复能力只写已经验证的部分 |
| 9 月冲刺线 | E7：有界资源、慢消费者隔离、拔插和故障恢复通过 | 可以增加背压、恢复和量化结果 |
| 驱动加分线 | D2 最低、D3 目标；明确称为虚拟 V4L2/VB2 capture 驱动 | 增加内核、驱动模型和 buffer 生命周期证据 |
| 本轮最终完成线 | E7 全部通过、D gate 如实冻结、公开交付物和面试材料完成 | W16 发布一个可复现、可量化、边界诚实的版本 |
| 冲刺线 | 条件性 E8/E9：MPP A/B、延迟测量和 24 小时长稳 | 只在主线无欠账时增加，不阻塞本轮完成 |

> [!warning] 简历规则
> “代码写完”不等于完成。每项简历声明必须同时具备代码、测试、复现命令、原始数据、环境信息和限制说明。没有通过 Gate 的内容只能写“进行中”，不能写成结果。

## 3. 每周时间预算

### 3.1 CamCore 的 28-30 小时

| 用途 | 常规周预算 | 输出 |
| --- | ---: | --- |
| 实现与测试 | 18 小时 | 可运行代码、RED/GREEN、回归测试 |
| 独立学习与无 AI 实作 | 5 小时 | 调用链、最小实验、从空文件实现 |
| 证据与文档 | 4 小时 | 原始日志、manifest、图、限制说明 |
| 周验收与复盘 | 2 小时 | Gate 结果、问题清单、下周调整 |

以每周 28 小时保证投入、0-2 小时机动计算，16 周累计保持约 80/20；机动时间优先归用户态主线：

- W1-W3：用户态主线 26 小时；驱动前置学习和构建材料盘点最多 2 小时。
- W4-W6：驱动最多 23 小时；至少保留 5 小时回归用户态 capture。
- W7-W10：用户态主线至少 26 小时；驱动最多 2 小时触发式回归。
- W11-W16：用户态量化、交付和主线回归 26-27 小时；驱动仅保留 1-2 小时回归、trace 和文档，不扩功能。

### 3.2 剩余 10-12 小时的建议分配

| 方向 | 每周建议 |
| --- | ---: |
| 算法与 C/C++ 独立编码 | 3-4 小时 |
| 操作系统与网络基础 | 3 小时 |
| 简历、模拟面试和投递 | 2-3 小时 |
| 机动与复盘 | 1-2 小时 |

## 4. 16 周执行路线

### Phase 1：工程基础与真实采集，W1-W3

| 周次 | 日期 | 本周核心目标 | 必须留下的交付物 | 周末过关条件 |
| --- | --- | --- | --- | --- |
| W1 | 07-23 至 07-29 | 冻结范围、环境和输入；完成工程骨架 | 真实 Doctor 探测、环境 manifest、固定 MJPEG/NV12 fixture、哈希和基础测试 | E0-E2 基础合同明确；干净构建与测试通过；未知能力明确为 `unknown` |
| W2 | 07-30 至 08-05 | 建立 C++ 资源安全层和 V4L2 probe | `UniqueFd`、`MappedRegion`、稳定设备身份、格式/帧率枚举及失败路径测试 | 50 次 probe 无 fd/mmap 泄漏；错误注入后资源正确释放 |
| W3 | 08-06 至 08-12 | 完成真实 UVC 的 V4L2 MMAP Capture Core | 格式协商、buffer queue、`poll/DQBUF/QBUF`、取消机制和逐帧元数据 | 720p30 连续 30 分钟；lease 守恒；FPS、sequence、timestamp 有原始数据 |

### Phase 2：驱动加分项限时开发，W4-W6

进入 W4 的前置条件是 W3 的真实 UVC Capture Gate 已通过。若 E3 provisional 未通过，W4 先补 E3，驱动 timebox 自动缩短并下调 D gate 目标，不能把用户态主线整体顺延。

| 周次 | 日期 | 本周核心目标 | 必须留下的交付物 | 周末过关条件 |
| --- | --- | --- | --- | --- |
| W4 | 08-13 至 08-19 | 完成外部模块环境和 V4L2 节点骨架 | 冻结 kernel/build tree、最小模块、probe/remove、`video_device`、format ioctl | D0 通过；模块可安全加载卸载；节点可枚举；无新增 WARN/OOPS |
| W5 | 08-20 至 08-26 | 实现 VB2 MMAP streaming 和确定性 NV12 producer | VB2 ops、kthread、帧 marker、buffer 计数、compliance 报告 | D1 通过、D2 streaming 部分通过；30 分钟 720p30；完整 `v4l2-compliance` 0 FAIL |
| W6 | 08-27 至 09-02 | 先闭合 D2，再收口 D3 并冻结功能 | 20 次 one-shot fail-start、module-ref、stop/close、load/unload、锁顺序和回滚说明 | D2 必须包含 fail-start；再争取 D3 的 100 次 stream/load-unload；未通过则冻结在最高 Gate |

> [!important] W6 止损规则
> D3 未通过时，不把问题顺延到 W7。D2 已过则按 D2 表述；D2 未过则停用驱动并保留失败证据。后续真实 UVC 和 Fake backend 不依赖该驱动继续推进。

W4-W6 每周还必须留下 Capture Core 回归报告，并新增或修复至少一个 Fake backend、metadata 或错误路径测试；驱动返工不能吞掉这部分连续性。

### Phase 3：用户态闭环与 9 月投递版本，W7-W10

| 周次 | 日期 | 本周核心目标 | 必须留下的交付物 | 周末过关条件 |
| --- | --- | --- | --- | --- |
| W7 | 09-03 至 09-09 | 建立有界运行时和恢复状态机 | `FramePool`、有界队列、Fake backend、generation、取消、资源账本和真实拔插 pilot | E4-E5 初步通过；100 次 start/stop；至少 5 次拔插；模拟故障不破坏资源守恒 |
| W8 | 09-10 至 09-16 | 打通 GStreamer 软件编码和分片录像 | MJPEG decode、H.264 encode、逐帧关联、可解码分片，以及慢盘、ENOSPC、SIGTERM 场景骨架 | 真实 UVC 录像 30 分钟；分片全部验证；存储错误、SIGTERM 和 Ctrl-C 有确定结果 |
| W9 | 09-17 至 09-23 | 完成共享 RTSP、一次编码分流和分支隔离 | 非阻塞 fanout、record/RTSP 独立预算、慢网/慢客户端测试、简历和 3 分钟演示草稿 | E6 通过；record+RTSP 同时运行；慢客户端不拖垮录像；投递材料可开始审阅 |
| W10 | 09-24 至 09-30 | 汇总故障矩阵、冲刺 E7 并冻结投递材料 | 重放 W7-W9 已建立的拔插、慢网、慢盘、ENOSPC、SIGTERM 场景；简历 v1；3 分钟演示 | 冲刺 E7；4 小时预验收；累计 20 次真实拔插；只把已通过数据写入简历 |

W10 不首次开发新的故障功能，只做场景汇总、完整回归和材料冻结。若 E7 未通过，保留 E6 可投递版本，并把未通过项转入 W11 第一优先级。

9 月底的投递口径按实际 Gate 决定：

- 只到 E3：强调 V4L2 MMAP capture、RAII 和真实设备验证，标记项目进行中。
- 到 E6：增加一次编码、录像/RTSP 和多分支设计。
- 到 E7：增加有界背压、故障恢复和量化结果。
- D2/D3 通过：单独增加“虚拟 V4L2/VB2 驱动”加分项，不冒充真实 sensor 驱动。

### Phase 4：投递中迭代、量化与公开交付，W11-W16

| 周次 | 日期 | 本周核心目标 | 必须留下的交付物 | 周末过关条件 |
| --- | --- | --- | --- | --- |
| W11 | 10-01 至 10-07 | 开始投递；先补 E7，主线全绿后才关闭 MPP 未知项 | E7 缺口回归；有余力再做 MPP 原生 sample、软件/MPP 固定输入对比 | E7 优先；MPP 不能稳定运行就记录负面结论并保留软件基线，不拖延投递 |
| W12 | 10-08 至 10-14 | 建立可重算 benchmark 和中期简历 | JSONL/CSV 到报告的脚本、固定环境、配对实验、简历 v2 | E7 全绿后才开始 E8/MPP 正式对比；数字可从原始数据一条命令重算 |
| W13 | 10-15 至 10-21 | 回归 E3-E7 并冻结 claims | 架构、buffer lifecycle、recovery、network/backpressure 文档及 claim 映射 | 功能冻结；每条 claim 都有证据或明确 `not-achieved` |
| W14 | 10-22 至 10-28 | 完成板内阶段时序；条件性冲刺 E9 | timestamp 关联、p50/p95/p99；主线无欠账时才做光学测量或启动 24 小时 run | 板内与光学延迟分开报告；未做光学就不宣称 glass-to-glass |
| W15 | 10-29 至 11-04 | 收口长稳、故障结果和证据校验 | 资源趋势、分片校验、失败修复回归、`evidence verify` | E7 必须保持通过；24 小时仅在选择 E9 时要求，失败 run 不删除 |
| W16 | 11-05 至 11-11 | 发布可复现版本并完成面试封装 | README、架构图、runbook、known limitations、3/9 分钟演示和量化简历描述 | 干净主机可复现；随机抽问能解释设计、错误路径、测试和数据 |

11 月 12-23 日只作为可选缓冲：补 E3-E7 门禁或重跑已经选择的 E8/E9，不追赶 D4/D5，不增加新功能。W16 已通过最终完成线时不使用缓冲。

## 5. 必须充分掌握的内容

### 5.1 10 月前必须达到可答辩水平

| 主题 | 必须掌握什么 | 达标表现 |
| --- | --- | --- |
| C++ 资源与生命周期 | RAII、move-only handle、fd/mmap 清理、不可变数据、错误路径 | 能从空文件写 `UniqueFd`/`MappedRegion`，并解释每条退出路径的 owner |
| Linux 系统编程 | `open/ioctl/mmap/poll/close`、阻塞/非阻塞、EINTR、`eventfd`、线程和 signal | 能结合真实 trace 解释一次 capture wait、取消和关闭过程 |
| UVC 与内核边界 | USB UVC 设备、`uvcvideo`、V4L2 node 和用户态 consumer 的关系 | 能解释项目证明了什么，以及为何不能声称实现 sensor/CSI/ISP/3A 或 USB camera 驱动 |
| V4L2 用户态 | capability、格式协商、MMAP streaming、QBUF/DQBUF、timestamp、设备身份 | 能画出完整 ioctl 顺序，并说明每一时刻 buffer 属于谁 |
| 有界并发运行时 | pool/queue、容量与字节上限、backpressure、generation、状态机和 deadline | 能证明资源守恒，并解释慢消费者出现时丢什么、为何不拖垮 capture |
| GStreamer 与编码 | element/pad/caps、appsrc/appsink、bus、clock、PTS/DTS、IDR/SPS/PPS | 能解释一次编码如何同时服务录像和 RTSP，以及错误如何退出或恢复 |
| 网络与存储 | RTP/RTSP/TCP 基础、socket backpressure、分片、fsync/rename、ENOSPC | 能说明慢网与慢盘为什么要隔离，并用实验展示实际行为 |
| 测试与诊断 | TDD、GoogleTest、ASan/UBSan、GDB、strace、dmesg、ss/tcpdump、最小复现 | 面对一次失败能给出“现象 -> 假设 -> trace -> 根因 -> 回归”链路 |
| 输入与安全边界 | CLI/config/control/path 校验、RTSP 监听范围、凭据和日志边界 | 非法输入 fail fast；路径不可注入；凭据不进入代码、日志和证据包 |
| 测量与证据 | clock、frame identity、p50/p95/p99、环境冻结、原始数据和 SHA-256 | 简历上的每个数字都能指出测量边界、复现命令和限制 |

### 5.2 驱动加分项达到 D2/D3 时必须掌握

- 外部模块构建：Kbuild、`Module.symvers`、vermagic、config、signing/taint 和安全回滚。
- Linux driver model：device/driver、synthetic platform device、probe/remove、sysfs 和 module reference。
- V4L2/VB2：`v4l2_device`、`video_device`、ioctl/fops、queue ops、MMAP/poll 和 `vb2_buffer_done()`。
- 内核并发与销毁：mutex、spinlock、waitqueue、kthread、error unwind、STREAMOFF/close 和 unload 竞态。
- 能清楚说明虚拟驱动与真实 sensor/USB/CSI 驱动的共同点和差异，不能把前者包装成硬件 bring-up。

### 5.3 只要求理解边界，不要求本轮实现

- 真实 MIPI sensor、CSI、ISP、3A、设备树适配和硬件 bring-up。
- 真实 IRQ/DMA、cache coherency、CMA/IOMMU 和端到端 DMA-BUF 零拷贝。
- Android Camera HAL、4K、多摄像头、Web UI、AI 推理和生产级公网服务。

### 5.4 “真正掌握”的统一判断

一个主题只有同时满足以下条件，才算可以写进简历并接受追问：

1. 不看 AI 输出，能用自己的话画出调用链、线程关系和资源 owner。
2. 能独立实现或重写最小版本，并主动覆盖边界和失败路径。
3. 能解释至少一个备选方案，以及当前选择的代价。
4. 能展示对应代码、测试、真实 run 和原始证据，而不只展示成功截图。
5. 72 小时后仍能复述和重现关键部分。

## 6. 简历与面试证据标准

每条项目声明使用同一条追溯链：

```text
claim -> code -> test -> run -> raw artifact/hash -> result -> limitation
```

至少准备以下材料：

- 一张系统架构图和一张 buffer ownership/lifecycle 图。
- 一条从干净环境构建、测试和运行核心场景的命令或短 runbook。
- 真实 UVC 采集、录像/RTSP、背压和恢复的原始日志与汇总报告。
- 纯逻辑核心行覆盖率至少 80%，并分别保留 unit、integration、板端 HIL 和关键 E2E 结果。
- 100 次 start/stop、20 次拔插和 4 小时运行等已经实际执行的结果。
- 一份完整根因报告，能够讲清现象、假设、工具、根因、修复和回归。
- 3 分钟演示用于简历沟通，9 分钟演示用于技术面深挖。
- `known limitations`，明确哪些能力没有实现、没有测量或不能证明。

禁止使用以下未经证明的表述：

- “实现真实摄像头/sensor 驱动”或“完成 BSP bring-up”。
- “全链路零拷贝”，仅仅使用 V4L2 MMAP 不能证明这一点。
- “低延迟”，但没有路径定义、clock、分位数和环境条件。
- “硬件加速”，但 MPP 只做过枚举或 smoke test。
- “资源有界”或“自动恢复”，但没有容量、守恒式和故障重复数据。

## 7. 每周执行与延期规则

每周只维护一个主 Gate，顺序固定：

1. 先写本周验收测试或可执行场景，确认失败原因正确。
2. 实现最小闭环，不提前增加下一周功能。
3. 运行主机测试、Sanitizer、板端实验和失败路径。
4. 保存原始证据与限制，再判断 Gate 是否通过。
5. 周末只记录三种状态：`achieved`、`not-achieved`、`blocked-with-evidence`。

进度出现偏差时按以下顺序处理：

1. 先删除当周可选功能，不降低测试和安全门槛。
2. 驱动出现 WARN/OOPS/hung task、double completion、疑似 UAF 或不能安全卸载时，立即停止加功能；限时修复，否则停用。
3. W9 未通过 E6 时，删除 D4/D5、MPP 深化、RGA/DMA-BUF、光学和 24 小时冲刺项，资源全部转回 E6/E7。
4. 保护真实 UVC capture、录像/RTSP、有界资源、恢复和证据链。
5. 9 月底完成材料冻结，10 月 1 日起按时投递；简历只陈述已经通过的内容。
6. W16 之后的新方向作为独立 Phase 5 重新立项，不让当前项目无限延期。

> [!success] 最终判断
> 这条路线既不把 CamCore 做成单纯的 Linux 应用 Demo，也不把时间耗尽在一个无法交付的驱动上。最终核心竞争力应是：能够独立解释并验证一条从真实设备、Linux UAPI、C++ 并发运行时到多媒体输出和故障恢复的完整链路，同时拥有一段边界清楚的 V4L2/VB2 内核实践。
