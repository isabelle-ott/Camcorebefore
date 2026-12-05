# CamCore 三天 MVP：Day 2 执行清单

本文档主要列出第二天从采集帧入池、入队到写出 H.264 文件的任务，并给出停止处理、故障测试和板端录像的验收条件。

> 本文件只维护 Day 2 的执行与验收清单；实际工程状态、命令结果、证据和学习等级统一记录在 [冲刺进度](../sprint-progress.md)。当前范围以 [协作指南](../guides/repository-guidelines.md#当前执行标准三天可推流-mvp) 为准，不恢复旧 W2/十天计划。

## Day 2 目标

完成以下固定链路：

`V4L2 MMAP（把驱动缓冲区映射到用户态） → 固定帧池 → 有界队列 → 单消费者 → GStreamer appsrc（应用程序向媒体管线送帧） → H.264 文件`

输入继续固定为 `MJPG 1280x720@30`。Day 2 不做 RTSP。

## Day 2 交付切线（3 天期限）

- [x] **P0（主机链路）**：帧池、队列、连续采集生产者、GStreamer `appsrc` 消费者、可由 `ffprobe` 检查并完整解码的 H.264 文件已完成；目标板实机链路待验收。
- [ ] **P0（停止收口）**：主机/单测已有停止、线程退出、排队清理和 EOS 证据；目标板 SIGINT/SIGTERM 仍待验收。
- [x] **P1**：编码器、输入 caps、时间戳和 H.264 文件输出已集中在可复用 writer 接口；Day 3 仍需在模块内拆出 encoded-AU/sink 边界，再替换为 RTP/RTSP sink。
- [ ] **P2**：90 帧 smoke、慢消费者压测和新增自有代码 80% 覆盖率尚未完成；ASan/UBSan 已完成。
- [x] 依赖生死门已按主机范围关闭；目标板编码器仍单独记录为阻塞，不用外部命令退出 0 冒充 `appsrc` 完成。
- [x] 所有已写“通过”均附命令、退出码、关键输出和证据路径；未做实机验证的项目保持“待验收”。

## 0. Day 1 遗留门禁

- [ ] 在目标板等待取帧时发送 SIGINT/SIGTERM。
- [ ] 确认 JSON 返回 `status=stopped`、退出码 7。
- [ ] 用 `fuser -v /dev/video0` 确认设备没有残留占用。
- [ ] 该项不阻塞帧池/队列的主机开发，但应在 Day 2 实机集成前关闭。

## 1. Day 2 合同冻结

- [x] `[学习核心]` 确认数据所有权流转（工程已实现；用户掌握待验收）：

  `驱动缓冲区 → DQBUF 后 CamCore 临时拥有 → 复制进帧池槽位 → QBUF 归还驱动 → 队列拥有 lease → 消费者拥有 lease → 送入 GStreamer → lease 归还帧池`

- [x] `[学习核心]` 确定固定帧池槽位数为 4，与当前请求的 4 个 V4L2 缓冲区一致（用户掌握待验收）。
- [x] `[学习核心]` 固定 MVP 参数：帧池 4 个槽位、有界队列容量 3；槽位容量取 session 最大映射长度（用户掌握待验收）。
- [x] `[学习核心]` 固定背压策略：帧池耗尽丢弃最新帧并立即 `VIDIOC_QBUF`（注释：把缓冲区放回驱动队列等待采集）（用户掌握待验收）。
- [x] `[学习核心]` 固定 lease 状态：`Available → ProducerOwned → Queued → ConsumerOwned → Released`，实现为 move-only owner（用户掌握待验收）。
- [x] `[学习核心]` 明确 `--frames` 表示成功送入 `appsrc` 的帧数；丢帧时生产者继续运行（用户掌握待验收）。
- [x] `[学习核心]` 固定时间基准：30 fps caps，PTS/duration 按成功 push 序号计算，V4L2 timestamp 仅用于 metadata/诊断（用户掌握待验收）。
- [x] `[辅助交付]` 确定最小 CLI：

  `camcore record-h264 --device /dev/video0 --output out.mp4 --frames 90 --json`

- [x] `[辅助交付]` 使用 MP4 容器中的 H.264，便于 EOS 后封装、`ffprobe` 检查和直接回放。
- [x] `[辅助交付]` 输出先用 `O_EXCL` 在同目录独占保留临时文件，EOS/muxer 成功后用 Linux `renameat2(RENAME_NOREPLACE)` 原子提交且不覆盖已有目标；失败删除临时文件，`ffprobe`/完整解码作为外部验收门。

## 2. GStreamer 依赖预检

- [x] `[辅助交付]` 主机所需运行元素已逐项检查；目标板同一组依赖仍待 HIL 复核。
- [ ] `[辅助交付]` `rtph264pay` 主机存在，但 Day 3 `gst-rtsp-server-1.0` 开发包尚未安装；目标板待检查。
- [x] `[辅助交付]` 已保存依赖命令、退出码和版本（见 `evidence/day2/20260913-host-media-smoke/dependency-precheck.txt`）：

  ```text
  pkg-config --modversion gstreamer-1.0 gstreamer-app-1.0
  pkg-config --modversion gstreamer-rtsp-server-1.0
  gst-inspect-1.0 appsrc jpegparse jpegdec videoconvert h264parse mp4mux filesink
  gst-inspect-1.0 x264enc
  gst-inspect-1.0 openh264enc
  gst-inspect-1.0 rtph264pay
  ```

- [x] `[辅助交付]` C/C++ 开发包已在仓库外临时前缀提供，`pkg-config` 可在显式路径下发现 GStreamer；未修改系统安装。
- [x] `[辅助交付]` CMake 已接入 GStreamer Core/App、`PkgConfig` 和 `Threads::Threads`，缺包在配置阶段失败。
- [x] `[辅助交付]` 依赖缺失会在配置阶段给出明确错误，不等到运行时崩溃。
- [x] 临时 `.deb` 解压和显式 CMake 前缀方案已用于主机验证；临时包/路径未写入仓库，目标板仍待确认。
- [ ] `[学习核心]` 目标板软件编码器尚未重新验证；当前没有自动回退。
- [x] 当前主机预检观察已记录：运行时元素存在，但默认系统 `pkg-config` 无开发元数据；临时前缀验证结果见证据文件。
- [x] 目标板历史事实已记录：没有 `x264enc`，`openh264enc` 有 `cmInitParaError`，不能直接选用。
- [ ] 目标板版本、插件路径、编码器和实际 caps 尚未重新记录；主机信息已保存。
- [x] 未把编码器缺失伪装成成功；当前固定 `x264enc`，目标板缺失时报告阻塞。
- [x] 已记录主机运行库/插件存在、开发头文件默认路径缺失及 RTSP Server 开发包缺失，未标成“目标依赖已通过”。

## 3. 固定帧池——学习门禁 A

建议文件：`src/frame_pool.hpp/.cpp`、`tests/frame_pool_test.cpp`。

- [x] `[学习核心]` 定义帧元数据：有效字节数、sequence、采集时间戳、宽高和像素格式（用户掌握待验收）。
- [x] `[学习核心]` 定义 move-only 的 `FrameLease`，表示某个槽位当前的唯一使用权（用户掌握待验收）。
- [x] `[学习核心]` 约束 `FrameLease::data()`、`metadata()` 和 `size()` 返回的视图只在 lease 仍处于活动状态时有效；move/release 后不得继续访问（用户掌握待验收）。
- [x] `[学习核心]` `FramePool` 启动时一次性分配固定数量、固定容量的槽位。
- [x] `[学习核心]` `try_acquire()` 不产生新的帧缓冲区；耗尽时返回空 optional。
- [x] `[学习核心]` lease 移动后旧对象失效，析构/显式释放时槽位只归还一次。
- [x] `[学习核心]` 写入前校验 `frame_size <= slot_capacity`。
- [x] `[学习核心]` 明确 pool 生命周期：线程、队列和 lease 先结束，最后销毁 pool；shared control state 防止意外悬空。
- [x] `[学习核心]` 槽位地址在 pool 生命周期内稳定（`unique_ptr` 槽位存储）。
- [x] 测试：取得全部槽位后下一次获取失败。
- [x] 测试：释放 lease 后对应容量可再次取得。
- [x] 测试：移动 lease 不造成重复归还。
- [x] 测试：超长帧拒绝且槽位最终归还。
- [x] 验收不变量：单元测试和 writer/producer 测试均验证 pool 可用数守恒。
- [ ] 用户完成一个未见过的“池耗尽后归还再获取”变体并说明 owner（学习证据待补）。

## 4. 有界队列——学习门禁 B

建议文件：`src/bounded_frame_queue.hpp/.cpp`、`tests/bounded_frame_queue_test.cpp`。

- [x] `[学习核心]` 队列只接收 move-only `FrameLease`，不复制帧所有权（用户掌握待验收）。
- [x] `[学习核心]` 队列容量固定为 3，且不超过 4 个帧池槽位。
- [x] `[学习核心]` `try_push` 表达满即丢帧，`wait_pop` 可被 `close()` 唤醒，并区分 Accepted/Full/Closed 与 Item/Empty/Closed。
- [x] `[学习核心]` 保证单生产者、单消费者 FIFO 顺序。
- [x] `[学习核心]` `close()` 后拒绝新帧，但允许消费者排空已有帧。
- [x] `[学习核心]` 阻塞消费者在 `close()` 后被唤醒，不永久等待。
- [x] `[学习核心]` `close()` 幂等；析构清空剩余 lease，避免 owner 泄漏。
- [x] `[学习核心]` 条件变量使用谓词循环覆盖空队列/关闭/新帧。
- [x] 测试：FIFO 顺序及 metadata 不变。
- [x] 测试：达到容量后不继续增长。
- [x] 测试：关闭后 push 失败，已有帧仍可取出。
- [x] 测试：空队列等待者在关闭后退出。
- [x] 测试：push 失败或队列析构时 lease 全部归还帧池。
- [ ] 用户完成一个相邻的“关闭后排空”变体并解释停止路径（学习证据待补）。

## 5. 连续采集生产者

建议文件：`src/capture_producer.hpp/.cpp`、`tests/capture_producer_test.cpp`。

- [x] `[学习核心]` 新增“采集到调用方提供的帧池槽位”接口，保留现有 `capture-one` 行为（用户掌握待验收）。
- [x] `[学习核心]` 每帧顺序固定为：

  `poll（等待 I/O 事件） → VIDIOC_DQBUF（从驱动取出已完成缓冲区） → 校验 → 复制到槽位 → VIDIOC_QBUF → 发布到队列`

- [x] `[学习核心]` 必须先成功 QBUF，再把帧发布给消费者。
- [x] `[学习核心]` 帧池无槽位时仍取出并归还驱动缓冲区，同时增加 `dropped_pool`。
- [x] `[学习核心]` 队列已满时释放/丢弃 lease 并增加 `dropped_queue`，不把驱动 buffer owner 带出 QBUF。
- [x] Timeout：继续等待，不结束录制。
- [x] Stopped：停止生产并关闭队列。
- [x] 采集错误或 QBUF 失败：保存首个错误、停止 session、关闭队列。
- [x] 记录 dequeued、enqueued、dropped 和 sequence gaps 计数。
- [x] 计数定义固定：`dequeued`、`enqueued`、`dropped_pool`、`dropped_queue`、`dropped_invalid`、`pushed_to_appsrc`；`target_frames` 由 writer 成功 push 计数决定。
- [x] 生产者不直接调用 GStreamer，只通过 bounded queue、停止状态和结构化错误通信。
- [x] 测试：成功帧只复制一次并归还驱动。
- [ ] 测试：专门的“槽位容量不足”producer 用例尚未补；`FrameLease::copy_from` 超长边界已有单测。
- [x] 测试：队列关闭、停止通知和错误路径不泄漏 lease。
- [x] 测试：生产函数返回后不再访问 session、`fd`（注释：文件描述符）或映射；真实线程 HIL 待目标板。

## 6. GStreamer H.264 消费者——学习门禁 C

建议文件：`src/gstreamer_h264_writer.hpp/.cpp`、`tests/gstreamer_h264_writer_test.cpp`。

- [x] `[辅助交付]` 为 pipeline/GstObject 生命周期提供 RAII 清理；GstBuffer/GstMessage/GError 在每条分支显式释放。
- [x] `[学习核心]` 程序化创建管线，未把用户输出路径拼进 `gst_parse_launch` 字符串。
- [x] 管线已实现：

  `appsrc → jpegparse → jpegdec → videoconvert → I420 → 软件 H.264 编码器 → h264parse → mp4mux → filesink`

- [x] 设置输入 caps：

  `image/jpeg,width=1280,height=720,framerate=30/1`

- [x] `[学习核心]` 明确 `GstBuffer`/`FrameLease` 所有权：槽位复制进新 buffer，lease 保持到 `push-buffer` 返回；不做零拷贝（用户掌握待验收）。
- [x] `[学习核心]` `gst_app_src_push_buffer` 接管 GstBuffer；返回后不复用/重复 unref，lease 随即归还（用户掌握待验收）。
- [x] `[学习核心]` appsrc 使用 `format=time`、`max-buffers=3`、`max-bytes=16 MiB`、`block=false`；writer 在 push 前主动等待容量，周期检查 bus/`queue.close()`，并设 5 秒超时，既限制二次积压也避免同步 push 永久卡住（用户掌握待验收）。
- [x] 使用显式 PTS/duration（每帧 1/30 秒）而非 `do-timestamp`；保留 V4L2 timestamp metadata。
- [x] 检查每次 `push-buffer` 的 `GstFlowReturn`，失败时反向请求采集停止。
- [x] 等待队列时以 100 ms 周期监听 GStreamer bus 的 ERROR，并等待 EOS。
- [x] 正常完成或停止时向 appsrc 发送 EOS（注释：流结束事件）。
- [x] pipeline、状态切换、bus 和 EOS 等待均在消费者线程；生产者不访问 GStreamer 对象。
- [x] muxer EOS 后切 NULL 并释放；状态和 EOS 等待均有超时。
- [ ] caps 协商失败、push flow、bus ERROR、EOS 超时和磁盘异常均有处理分支，但除缺编码器外尚未逐类注入测试。
- [x] 编码配置/caps/H.264 输出与 MP4 sink 集中在 writer 模块；Day 3 需在该模块内拆出 encoded-AU/sink 边界后替换为 RTP/RTSP，不做 fan-out。
- [x] 测试：固定 JPEG fixture 经 appsrc 生成 H.264 文件，并增加提前停止的部分文件收尾测试。
- [ ] 测试：超出 appsrc 字节上限已有测试；实际 push flow、bus ERROR、容量/EOS 超时的专门故障注入尚未补，当前缺编码器和正常 EOS 有证据。
- [ ] 用户说明“什么时候 GStreamer 接管 GstBuffer、什么时候帧池槽位可以归还”（学习证据待补）。

## 7. 线程编排与 CLI

建议文件：`src/h264_record_command.hpp/.cpp`。

- [x] `[学习核心]` 一个采集生产线程、一个 GStreamer 消费线程，无多消费者（用户掌握待验收）。
- [x] `[学习核心]` 复用 `eventfd`（注释：通过文件描述符发送停止通知）唤醒采集等待（用户掌握待验收）。
- [x] `[学习核心]` GStreamer 初始化只执行一次；消费者独占 pipeline、appsrc、bus 和 encoder（用户掌握待验收）。
- [x] 消费者错误能够请求生产者停止；即使 `eventfd` 写入失败，生产者也会在下一次 poll 前观察 `queue.close()` 作为第二取消源。
- [x] 生产者结束能够关闭队列并唤醒消费者。
- [x] 多个错误同时发生时按固定优先级保留一个主错误，其余清理错误进入 cleanup error；真实发生时序追踪留作后续增强。
- [x] 固定清理顺序已在编排代码中实现：

  `请求停止（eventfd；queue.close() 作为第二取消源）→ 生产者观察停止并退出；writer 可并发关闭/排空队列 → appsrc EOS → pipeline NULL → join 两线程 → STREAMOFF → munmap → close fd → 销毁帧池`

  队列和 lease 只有在生产者、消费者都 join 后才能销毁；并发关闭是取消机制，不表示可以提前释放 pool 或 session。
  生产者致命采集/QBUF 错误时会在自身失败路径提前执行一次 session shutdown；主线程 join 后仍执行幂等收口并保留 cleanup error。

- [x] 录制入口校验设备/帧数边界，writer 校验输出目录与目标冲突；标准异常统一转换为结构化 JSON（输出校验发生在 writer 启动前，但当前编排已先完成 capture 初始化）。
- [x] CLI 明确 `--frames > 0`；writer 拒绝输出目录/临时文件冲突，用户路径作为 API 参数传入，不拼接 shell 命令。
- [x] JSON 报告状态、输出、采集/入队/丢弃、appsrc push、耗时、主错误和 cleanup error。
- [ ] 输出文件打开失败的专门 CLI 线程收口测试尚未补；writer 早期失败路径会发停止通知并排空队列。
- [x] 线程异常被捕获为结构化错误，不静默吞掉。

## 8. 集成与实机验收

- [x] `[辅助交付]` 使用合成 JPEG fixture 做不依赖摄像头的媒体集成测试。
- [x] `[辅助交付]` 测试不依赖 `/dev/video0`，固定 JPEG 驱动同一个 queue→consumer→appsrc writer。
- [x] `[辅助交付]` 已完成 3 帧 smoke；30/90 帧长测尚未执行。
- [x] 3 帧 MP4 经 `ffprobe` 确认为 H.264、1280×720，帧数为 3（等于成功 push 数）。
- [x] 使用 FFmpeg 完整解码文件，退出 0 且无错误。
- [x] 已保存最小证明命令及输出：

  ```text
  ffprobe -v error -select_streams v:0 -show_entries stream=codec_name,width,height,nb_frames -of json OUT.mp4
  ffmpeg -v error -i OUT.mp4 -f null -
  ```

- [ ] 在 Orange Pi 5 Plus 上运行真实链路（目标板编码器/录制待 HIL）：

  `/dev/video0 → CamCore 帧池/队列 → appsrc → H.264 MP4`

- [ ] 慢消费者场景下的容量/丢帧压测尚未执行。
- [ ] 目标板录制中 SIGINT/SIGTERM、EOS 解码尚未 HIL 验收；主机 writer 已覆盖提前关闭收尾。
- [ ] 目标板线程退出和 `fuser -v /dev/video0` 仍待验收（Day 1 正常单帧的 fuser 证据不替代本项）。
- [ ] 目标板 CPU/内存、编码器、实际帧数和丢帧统计尚未记录。
- [x] 完整模块收口后已运行普通 CTest。
- [x] 已运行最终源码 ASan/UBSan 237/237；LSan 因沙箱 ptrace 限制未启用。
- [ ] 覆盖率已采集但新编排代码未达到 80%，因此覆盖率门禁保持待补。
- [x] 最后集中完成代码检查（`git diff --check`）和证据整理。
- [x] 已更新 [冲刺进度](../sprint-progress.md)，记录命令、输出、阻塞和学习等级。

## 9. 失败矩阵与必须保留的证据

- [ ] 帧池：池耗尽、超长帧、lease 移动/重复归还均有单测；构造分配失败尚未注入。
- [x] 队列：满、关闭后 push/排空、等待者唤醒、析构清空均有单测。
- [x] 采集：poll 超时、停止事件、QBUF 失败、非法/空帧及非阻塞 DQBUF 的瞬时 `EAGAIN` 重试均有单测。
- [ ] 媒体：缺依赖/元素创建和正常 EOS 有证据；caps、push flow、bus ERROR、EOS 超时、磁盘 close 故障注入待补。
- [x] 编排代码保证生产者/消费者最终 join；`queue.close()` 可由任一侧先发起，消费者在关闭后排空 lease 再发送 EOS，pool/session 只在两线程 join 后销毁（生产者致命错误的提前 session shutdown 例外已记录）。
- [ ] 每类均需结构化错误和清理断言；当前媒体故障矩阵尚未逐类补齐。
- [x] 证据目录已建立并包含 `commands.txt`、`build.txt`、`unit-tests.txt`、`media-smoke.txt`、`ffprobe.json`、`decode.txt`、`target-hil.txt` 和 `summary.md`。

## 10. 三天执行时间盒与 Day 3 交接

- [x] 第一个时间盒：完成主机依赖/编码器预检，并记录 RTSP Server 依赖未通过。
- [x] 第二个时间盒：完成帧池 + 队列 + 单元测试并验证 lease 守恒。
- [x] 第三个时间盒：完成消费者 + 合成 JPEG 文件 smoke，主机媒体链路可解码。
- [ ] 第四个时间盒：真实板端短录制、SIGINT 停止、资源检查和证据整理。
- [x] Day 2 已留下 Day 3 接口说明：输入 caps、encoder factory、H.264 时间戳/边界、停止入口、错误对象和线程 owner（见 `docs/sprint-progress.md`）。
- [x] 时间不足时保留最小媒体路径，未加入长测、自动恢复、复杂统计或非必要重构。

## Day 2 明确不做

- [x] 不做 RTSP、客户端连接或断开处理（留给 Day 3）。
- [x] 不做多客户端、录制与推流同时 fan-out。
- [x] 不做 MPP/RGA、DMA-BUF 或零拷贝。
- [x] 不做自动编码器回退、设备自动恢复或完整格式枚举。
- [x] 不做长时间稳定性承诺；当前只证明队列、停止和文件回放的短时路径。

## 推荐执行顺序

1. 依赖与合同。
2. 固定帧池。
3. 有界队列。
4. 连续采集生产者。
5. GStreamer 消费者。
6. CLI 与线程停止。
7. 主机集成。
8. 目标板 HIL。

第一个正式学习行为从“帧池槽位唯一所有权与归还”开始。每个核心小行为仍按“合同 → 用户预测 → RED → 用户尝试或明确接管 → GREEN → 相邻变体验收”推进。
