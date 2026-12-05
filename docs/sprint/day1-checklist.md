# 三天 MVP：Day 1 未完成清单

本文档主要列出第一天从打开摄像头、读取单帧到停止采集和释放资源的任务，以及主机测试和开发板验收各自需要的证据。

> 核对日期：2026-09-12；任务分类：`[学习核心，交付模式]` + `[辅助交付]`。用户已明确要求直接完成 Day 1 剩余实现；AI 代写部分记为 `mastery=unverified`。事实来源：[冲刺进度](../sprint-progress.md)、[V4L2 capture 接口](../../src/capture/v4l2_capture.hpp)、[实现](../../src/capture/v4l2_capture.cpp)和[生命周期单测](../../tests/capture/v4l2_capture_lifecycle_test.cpp)。

## Day 1 完成定义

CamCore 在目标板上以固定设备 `/dev/video0` 和已验证的 `MJPG 1280x720@30` 模式，完成：

`打开设备 -> 固定格式 -> 申请/查询/映射缓冲区 -> 缓冲区入队 -> 启动视频流 -> 等待帧或停止通知 -> 取出一帧 -> 输出并归还 -> 停止视频流 -> 解除映射 -> 关闭设备`

其中：

- `fd`（注释：进程访问设备的文件描述符）由采集会话唯一拥有，最后关闭。
- `MMAP`（注释：把驱动缓冲区映射到进程地址空间）区域由映射集合唯一拥有，停止流后释放。
- 驱动出队的缓冲区在读取/复制结束后必须通过 `VIDIOC_QBUF`（注释：把缓冲区放回驱动队列等待采集）归还。
- 任一失败路径都必须执行与已取得资源匹配的逆序清理，并保留原始错误。
- 工程通过与用户掌握分别验收，不能用绿测替代掌握证据。

## 已有基础（不要重复实现）

- [x] `VIDIOC_REQBUFS`（注释：向驱动申请一组视频缓冲区）成功/失败辅助函数。
- [x] `VIDIOC_QUERYBUF`（注释：查询某个视频缓冲区的参数）、单区映射及部分映射失败回滚。
- [x] 单个缓冲区 QBUF、`VIDIOC_STREAMON`（注释：启动视频流）、`VIDIOC_DQBUF`（注释：取回已填充缓冲区）辅助函数。
- [x] DQBUF 的 index 和 `bytesused` 映射边界检查。
- [x] `poll`（注释：等待文件描述符事件）的超时和异常事件分流，生产 syscall 已接线。
- [x] 目标板设备、权限、目标模式及外部工具 MMAP 抓帧已验证；这些证据不等于 CamCore 真实采集链路已完成。

## 剩余工作（按执行顺序）

### 1. 收口当前等待行为

- [x] `[学习核心]` 为纯 `POLLIN`（注释：设备有帧可读）补就绪路径验收，证明返回 `Ready` 且不调用 DQBUF、不释放 fd/映射。
- [x] `[学习核心]` 为 `poll == -1` 补错误传播验收，证明立即保存 `errno`（注释：最近一次系统调用失败的错误编号），并且借用资源的清理次数仍为 0。
- [ ] 用户独立完成上述至少一个相邻变体，并解释 `poll` 返回值与 `revents`（注释：内核回填的实际事件位）的区别；当前相关掌握为 `M1`。

### 2. 固定模式与完整采集初始化

- [x] `[学习核心]` `VIDIOC_S_FMT`（注释：设置并确认视频采集格式）辅助函数已覆盖驱动回填成功值，以及失败时保留原始错误、不返回格式、不关闭借用 fd。
- [x] `[学习核心]` 配置阶段已组合 open 与固定格式精确校验；驱动回填不匹配时在申请缓冲区前失败，并由局部 owner 关闭 fd 一次。
- [x] `[学习核心]` 固定 `MJPG 1280x720` 已接入完整采集初始化；Day 1 只取单帧，未前置增加 `VIDIOC_S_PARM`（注释：设置采集帧率参数），实际帧率留给目标板验收确认。
- [x] `[学习核心]` 已组合打开设备、申请缓冲区、逐个 QUERYBUF/MMAP、逐个 QBUF、最后 STREAMON。
- [x] 已建立 move-only 的 `V4l2CaptureSession`，唯一拥有设备 fd、映射集合和视频流状态；底层辅助函数继续只借用资源。
- [x] 已验证驱动返回 0 个缓冲区、QUERYBUF 中途失败、MMAP 中途失败、QBUF 中途失败和 STREAMON 失败的清理行为。
- [x] 已验证 STREAMON 前失败不调用 STREAMOFF；启动成功后只停止一次，并按 STREAMOFF → 逆序 munmap → close 清理。

### 3. 单帧读取、输出与归还

- [x] `[学习核心]` 已串起 `poll Ready -> DQBUF -> index/bytesused/flags 校验 -> 读取对应映射`。
- [x] 单帧数据在 QBUF 前复制到应用拥有的 `std::vector`，返回后不再借用驱动 MMAP 区域。
- [x] `[学习核心]` 正常帧复制后 QBUF；索引越界或 QBUF 失败时停止 session；空帧、长度异常和 `V4L2_BUF_FLAG_ERROR`（注释：驱动标记该帧可能损坏）帧会先归还并返回可重试错误。
- [x] `[辅助交付]` 已增加 `camcore capture-one --device PATH --output PATH --json`，输出单帧 MJPEG 和 bytes/index/sequence/timestamp/format/wait metadata。
- [x] 已验证空帧、驱动错误帧、输出失败、QBUF 失败，以及损坏帧不写入输出。

### 4. 停止通知与逆序清理

- [x] `[学习核心]` 已增加 `eventfd`（注释：Linux 线程间停止通知用的计数型文件描述符），由 `V4l2CaptureStopSignal` 唯一拥有并发出停止信号。
- [x] `[学习核心]` 等待同时监听相机 fd 与停止 fd；停止事件优先返回 `Stopped`，不会继续 DQBUF。
- [x] `[学习核心]` 单帧命令已建立停止合同：SIGINT/SIGTERM → eventfd → 唤醒 poll → 返回 Stopped → STREAMOFF → 逆序 munmap → 关闭设备 fd → 关闭停止 fd。
- [x] 已实现 `VIDIOC_STREAMOFF`（注释：停止视频流）及失败处理；STREAMOFF、munmap 或 close 失败均不会阻止后续释放，并返回首个清理诊断。
- [x] 已用真实 eventfd 验证“无帧时停止”在 1 秒内唤醒；另有精确调用次数和 `EINTR`（注释：系统调用被信号中断）重试测试。

### 5. 集中回归与目标板验收

- [x] `[辅助交付]` capture 生命周期 17/17；普通 CTest 204/204；ASan/UBSan 204/204；自有 `src/*.cpp` 行覆盖率 84.7%，核心 `v4l2_capture.cpp` 为 81.0%。
- [x] `[学习核心]` 用户已在 Orange Pi 5 Plus 上由当前 CamCore 本身完成 `/dev/video0` 单帧采集；退出码 0，JSON 为 `status=captured`，20992 字节，1280x720 MJPG。
- [x] `[辅助交付]` 用户用 `ffprobe` 确认输出可解析：codec `mjpeg`、1280x720、解码像素格式 `yuvj422p`；JSON 同时记录 sequence、timestamp 和约 80 ms 等待耗时。
- [ ] `[学习核心]` 实机验证等待中停止能够退出，并确认没有遗留占用设备的进程或 fd。
- [x] `[辅助交付]` 主机命令、退出结果、覆盖率和目标板连接状态已保存到 `evidence/day1/20260912-capture-closeout/`，并更新 [冲刺进度](../sprint-progress.md)。
- [x] 保留此前约 12.9 fps 的实际吞吐风险记录；除非它导致单帧超时或阻塞 Day 2，本 Day 1 不扩展为帧率性能专项。

## 学习验收（独立于工程状态）

- [ ] 用户能说明一帧数据从驱动缓冲区到输出文件的路径，以及 DQBUF 后为什么必须在 QBUF 前完成读取或复制。
- [ ] 用户能指出 fd、每个映射区域、停止 fd 的唯一 owner，以及正常/失败/停止三条路径的释放顺序。
- [ ] 用户在至多一级提示下独立完成一个未见过的相邻边界测试或小变体，达到本链路 `M2`。
- [x] AI 接管且未迁移验收的实现已记为 `mastery=unverified`，没有把主机绿测写成用户已经掌握。

## Day 1 明确不做

- 帧池、有界队列和慢消费者策略（Day 2）。
- GStreamer `appsrc`、H.264 文件回放（Day 2）。
- 单客户端 RTSP、断开处理和播放验证（Day 3）。
- continuous/完整帧率树、设备身份扩展、自动恢复、多客户端、MPP/RGA、DMA-BUF 和零拷贝。

## 下一小步

Day 1 代码、主机验证和目标板真实抓帧/解析已收口；`fuser -v /dev/video0` 无输出，正常清理通过。唯一剩余工程验收是实机等待中的停止信号退出检查；学习侧仍需偿还上面的 M2 迁移验收。
