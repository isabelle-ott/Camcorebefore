# CamCore 三天 MVP 冲刺进度（含历史记录）

本文档主要记录三天推流冲刺的实际进度、验证证据、阻塞和学习债务，供接手者判断下一项需要验收的工作。

## 当前执行入口

- **执行标准已于 2026-09-11 调整：不再按原 10 天计划推进，改为三天可推流 MVP。** 原计划仅作历史参考，详见 [协作指南](guides/repository-guidelines.md#当前执行标准三天可推流-mvp)。
- 当前阶段：Day 2 主机帧池/队列/生产者/软件 H.264 文件链路已实现并通过主机回归；Day 1 等待中的停止 HIL 与 Day 2 目标板多帧录制仍待验收，不能用合成媒体测试替代。
- 当前优先级：先在 Orange Pi 复核 `record-h264` 的真实 MJPG 输入、目标板可用编码器和 SIGINT 收尾，再进入单客户端 RTSP；自动恢复后置，保留安全退出和显式重启。

## 2026-12-06 - 板端 Day 3 单客户端直播延迟观测

测量对象为 Orange Pi 上 `~/CamCore/projects/day3-rtsp/build-day3-target/camcore` 提供的 RTSP 直播。用户用约 120 fps 的录像同时拍下真实秒表和 Windows 播放画面中的秒表，逐帧读取同一画面内的两个时间。原视频位于 Windows 的 `D:\camcore_recored\analysis_delay.mp4`。

| 读数一（秒） | 读数二（秒） | 两读数绝对差（毫秒） |
| ---: | ---: | ---: |
| 31.00 | 30.60 | 400 |
| 31.08 | 31.49 | 410 |
| 38.58 | 38.99 | 410 |
| 39.07 | 39.48 | 410 |
| 33.53 | 33.94 | 410 |

表中保留原始抄录顺序。第一组较大的读数在左，其余四组在右，因此按绝对差估算端到端显示延迟。五组均值为 **408 ms**，中位数为 **410 ms**，范围为 **400–410 ms**。秒表读数的最小单位为 10 ms。

用户此前在直播时多次观察到 **26.x fps**，本次五组读数只用于估算延迟。实际显示帧率的定量复测、与 30 fps 目标的差距及延迟原因排查均留待后续处理，本阶段先推进板端功能验收。

## 2026-12-05 - 源码按职责归类

在基于 `4afb421` 的 `codex/source-layout` 分支整理了源码和对应测试。[README 源码阅读入口](README.md#源码阅读入口) 列出各目录职责和录像调用顺序。GCC 13.3 使用项目默认告警选项构建成功，`ctest --test-dir build/layout --output-on-failure` 通过 237/237，E1 的 Python 测试通过 15/15。下一步是目标板短录像验收。

## 起点核对（2026-09-08）

| 内容 | 已知事实与证据范围 |
| --- | --- |
| 工程 | 已有[CMake配置](../CMakeLists.txt)、[构建说明](README.md)和GoogleTest/CTest；本轮复核执行了增量构建与CTest，结果为100/100通过 |
| 现有实现 | doctor CLI、UniqueFd、MappedRegion及部分V4L2 open/QUERYCAP；完整probe/capture/录像/RTSP尚待闭合与验证 |
| 历史硬件记录 | [W1-short gate](../evidence/w1/closeout/20260803T201704Z_d8db0d5ae9c2/gate.md)：UVC smoke通过；OpenH264为unknown/cmInitParaError，MPP为unknown；不能当作本轮实机结果 |
| 测试信息 | 当前 `build-ninja` 增量构建无待编译项；CTest 100/100通过；这不等于新增 probe、capture 或核心代码覆盖率已验收 |
| 工作区 | 本次交接建立前已有4个修改文件：src/mapped_region.cpp、src/v4l2_probe.cpp、src/v4l2_probe.hpp、tests/v4l2_probe_test.cpp；继续实现前核对实时diff，不覆盖这些工作 |

## 阶段状态

状态只用“待验收 / 进行中 / 通过 / 未通过 / 延期”，通过需附命令和证据。下表只维护当前三天 MVP；后文原 10 天记录仅作历史事实参考。

| 阶段 | 验收焦点 | 状态 | 证据/缺口 |
| --- | --- | --- | --- |
| Day 1 | 真实 MMAP capture、poll/eventfd 停止和单帧输出 | 进行中 | 正常目标板单帧/ffprobe/fuser 已有证据；等待中的 SIGINT/SIGTERM、exit 7 仍待验收 |
| Day 2 | 固定帧池、有界队列、消费者和 H.264 文件回放 | 进行中 | 最终源码普通及 ASan/UBSan CTest 各 237/237；3 帧 MP4 经 ffprobe 与 FFmpeg 完整解码；目标板多帧和停止 HIL 待验收 |
| Day 3 | 单客户端 RTSP、播放验证、断开与停止清理 | 待验收 | 不在 Day 1 收口中提前实现 |

## 下一项任务

在目标板先运行 `record-h264 --frames 3` 和 30 帧短录制，确认目标板实际 H.264 encoder；随后在等待中发送 SIGINT/SIGTERM，确认返回 `stopped`、退出码 7、部分 MP4 可解码，并再次检查 `/dev/video0` 无残留占用。主机合成 smoke 不能替代这组 HIL。

## 2026-09-13 - Day 2 主机媒体链路实现与收口

### 实现范围

- 新增固定容量 `FramePool`/move-only `FrameLease`：4 个槽位，槽位容量取 V4L2 session 最大映射长度；槽位地址稳定，释放幂等。
- 新增 `BoundedFrameQueue`：容量 3，单生产者/单消费者 FIFO；`try_push` 区分满/关闭，`wait_pop` 可被 `close()` 唤醒，`wait_pop_for` 允许媒体消费者周期检查 bus，析构排空剩余 lease。
- 新增连续采集生产者：`poll`（等待 I/O 事件）→ `VIDIOC_DQBUF`（取回已完成缓冲区）→ 校验/复制→ `VIDIOC_QBUF`（归还驱动）→ 发布 lease；池满/队列满/非法帧分别计数，错误停止 session。
- 新增 GStreamer 消费者：`appsrc → jpegparse → jpegdec → videoconvert → I420 caps → x264enc → h264parse → mp4mux → filesink`。appsrc 采用 `format=time`、`block=false`、`max-buffers=3`、`max-bytes=16 MiB`；writer 主动等待容量并周期检查 bus/`queue.close()`，最多 5 秒超时，避免同步 push 永久卡住；每次成功 push 后归还 lease，PTS/duration 为 30 fps 的 1/30 秒；空等时每 100 ms 检查 bus，EOS 和状态等待有超时。
- 新增 `record-h264 --device PATH --output PATH --frames N --json` 编排：采集线程与消费者线程各一条，`eventfd`（通过文件描述符发送停止通知）连接停止请求；目标 `--frames` 定义为成功送入 appsrc 的数量；临时文件独占创建，EOS/muxer 成功后以不覆盖目标的方式提交；命令边界把标准异常转换为 JSON。

### 主机验证与证据

- 普通构建（最终源码）：`cmake --build build-ninja -j2` 退出 0；`ctest --test-dir build-ninja --output-on-failure` 退出 0，237/237 通过。
- ASan/UBSan（最终源码）：`ASAN_OPTIONS=detect_leaks=0 cmake --build build-asan-day2 -j2` 与对应 CTest 均退出 0，237/237 通过；LSan 因沙箱 ptrace 限制关闭，已记录为环境限制。
- 合成媒体 smoke：`GstreamerH264WriterTest` 5/5 通过（缺编码器清理、非法选项清理错误、appsrc 单帧容量边界、3 帧文件、提前停止 EOS）；`ffprobe` 报告 H.264、1280×720、3 帧、0.1 秒；`ffmpeg -v error ... -f null -` 退出 0，文件 31778 字节。
- 覆盖率：清理旧 `.gcda` 后覆盖率 CTest 229/229；`lcov` 自有 `src/` 行覆盖率 76.2%（2310/3031），Day2 五个新 `.cpp` 合计 55.0%，未达到 80% 门槛，待补注入测试。
- 依赖：主机运行时 `appsrc`/`jpegparse`/`jpegdec`/`videoconvert`/`h264parse`/`mp4mux`/`filesink`/`x264enc`/`openh264enc`/`rtph264pay` 均可发现；默认系统 pkg-config 缺开发元数据，使用仓库外 `/tmp/camcore-gst-prefix/usr` 完成编译。`gst-rtsp-server-1.0` 开发包未安装。
- 证据目录：[evidence/day2/20260913-host-media-smoke](../evidence/day2/20260913-host-media-smoke/)；问题与修复详见[Day 2 问题与修复](sprint/day2-issues.md)。
- 目标板连接复核：`ping 10.42.0.2` 退出 0，但 BatchMode SSH 返回 255 / `Permission denied (publickey,password)`；因此本会话不能执行板端 `record-h264`，未猜测密码或修改目标板，原 HIL 缺口保持不变。

### Day 3 交接合同

- 输入 caps：`image/jpeg,width=1280,height=720,framerate=30/1`；当前 encoder factory：`x264enc`（不做自动回退）。
- writer 模块内部在 `h264parse` 后形成已解析 H.264，再连接 `mp4mux/filesink`；当前公开 API 仍直接写 MP4。Day 3 需要在本模块内拆出 encoded-AU/sink 边界后接 RTP/RTSP，不能把现状表述为已有可直接消费的 access-unit API；当前不做 fan-out。
- 时间戳：PTS 从成功 push 序号计算，duration 为 1/30 秒；V4L2 原始 timestamp 随 `FrameMetadata` 保留用于诊断。
- 停止入口：消费者错误或达到目标时调用共享 `eventfd`；生产者在进入下一次 `poll` 前观察 stop fd 或 `queue.close()` 后退出；消费者可并发关闭/排空队列，随后发送 appsrc EOS、等待 bus EOS，再将 pipeline 置 NULL。生产者遇到致命采集/QBUF 错误时会在自身失败路径提前 shutdown session，主线程 join 后再做幂等收口。
- owner：V4L2 session 拥有 fd/mmap；生产者暂时拥有 DQBUF 数据，QBUF 成功后把独立 lease 交给队列；消费者拥有 lease 直到 `gst_app_src_push_buffer` 返回；`FrameLease::data()`/`metadata()`/`size()` 视图只在 lease 活跃期间有效。正常路径在两线程 join 后 shutdown session，最后销毁 pool；生产者致命错误的提前 shutdown 例外见上一条。
- 状态：工程实现为 `M0/unverified`（本轮按用户交付模式完成，未把绿测当作掌握证据）；用户需在进入同一核心的 Day 3 前补池/队列/owner/停止顺序的相邻变体解释与测试。目标板 HIL 尚未宣称通过。
- 审查遗留：同步 push 无限阻塞已改为非阻塞 push 前的有界容量等待（5 秒），并在队列关闭时提前取消等待；容量超时和目标板真实下游停滞仍缺故障注入/HIL。并发错误当前按固定优先级选主错误，不代表真实发生时序。

## 交接记录

### 2026-09-08 - 建立执行与进度入口

- 工作：在根AGENTS明确9小时执行版、RTSP优先争取、提前生命周期与首轮长测、Day 9–10求职时间保护；修正“无构建系统”等过时入口说明。
- 验证：本次仅检查文档差异、引用路径和格式；未运行产品构建、测试、硬件或性能实验。
- 范围：只更新执行文档，没有实现capture、编码或推流，不改变原E gate定义。
- 下一步：执行上述Day 1任务，并用实际结果替换对应的待验收状态。

### 2026-09-08 - Day 1 基线复核与主机预检

- 代码版本/工作区：HEAD `a4c1a76`；工作区保留既有修改：`AGENTS.md`、`src/mapped_region.cpp`、`src/v4l2_probe.cpp`、`src/v4l2_probe.hpp`、`tests/v4l2_probe_test.cpp`，以及未跟踪的 `docs/sprint-progress.md`。
- 验证：`cmake --build build-ninja` 无待编译项；`ctest --test-dir build-ninja --output-on-failure` 退出 0，100/100 通过；`git diff --check` 发现 `src/mapped_region.cpp` 两处尾随空格。
- 主机媒体预检：GStreamer `x264enc` 存在；固定 `videotestsrc ! x264enc ! h264parse ! mp4mux` 生成 30 帧、1 秒且可由 `ffprobe` 解码的 H.264 文件，退出 0。当前环境未发现 `gst-rtsp-server`/`rtspclientsink` 开发依赖；这只是主机预检，不替代目标板验证。
- 设备观察：当前主机没有 `/dev/video*`，但 sysfs 显示 `video0`/`video1` 对应 UVC 摄像头；无法在本机运行 CamCore 真实 V4L2 probe。历史 W1 记录仍显示目标设备的 MJPG 1280x720@30，但不能当作本轮实测。
- 未通过/缺口：`query_v4l2_capabilities` 尚无对应单测；格式/尺寸/帧率枚举、`by-id`/`by-path` 解析、probe JSON CLI、真实板端 probe 尚未实现或验收；覆盖率、ASan/UBSan 未在本轮重跑。
- 下一项任务：先清理并补齐当前 `v4l2_probe` 的 QUERYCAP 成功/失败、effective capabilities 和有限 EINTR 重试测试，再实现离散/stepwise/continuous 格式枚举；随后接入 `camcore probe --device PATH --json`，保留 G0 的 schema、退出码和错误对象合同。完成这些后再进入 `REQBUFS`/真实 capture 初始化。

### 2026-09-08 - QUERYCAP 单测 RED

- 测试：在 `tests/v4l2_probe_test.cpp` 增加 QUERYCAP syscall fake 和 5 个行为测试，覆盖 `device_caps` 选择、fallback capabilities、V4L2 定长字符数组的有界复制、原始 `errno`、`VIDIOC_QUERYCAP` 请求号、错误字段和最多 3 次 `EINTR` 重试。
- RED 证据：隔离链接 `/tmp/camcore_v4l2_probe_red_test`，运行 `--gtest_filter=V4l2QueryCapTest.*`；5 个用例实际执行，3 个通过、2 个按预期失败。失败精确指向当前实现尚未分离 `operation=ioctl`/`ioctl=VIDIOC_QUERYCAP`，且尚未实现有限 `EINTR` 重试。既有 V4L2 path/open 9 个用例在同一隔离二进制中全部通过。
- 构建阻塞：标准 `cmake --build build-ninja --target camcore_unit_test -j2` 被本任务前已修改的 `src/mapped_region.cpp` 缺失右花括号阻断；`git diff --check` 同时报告该文件的尾随空格。本次未修改该无关文件。
- 下一项任务：在保留原始 `errno` 的前提下补错误对象 `ioctl` 字段与有限重试实现，跑同一组用例进入 GREEN；完整构建仍需先处理既有 `mapped_region.cpp` 语法问题。

### 2026-09-08 - 交接：Day 1 剩余内容

- 已完成：补齐 `SystemError` 的 `ioctl`、`message`、`ErrorContext`；QUERYCAP 已覆盖成功/失败、`device_caps` 选择、有界字符串复制、原始 `errno` 和最多3次 `EINTR` 重试；`VIDIOC_ENUM_FMT` 已覆盖首个 `EINVAL` 为空、单个 MJPG 格式读取、FourCC/description/flags 保存及一次 `EINTR` 后重试。
- 当前验证：`ctest --test-dir build-ninja -R 'V4l2' --output-on-failure` 为17/17通过；`ctest --test-dir build-ninja --output-on-failure` 为108/108通过。
- 下一项唯一入口：继续 `VIDIOC_ENUM_FMT`，先写“非 `EINVAL` 返回结构化错误并保留 format index/errno”的 RED 测试，再做最小 GREEN；之后补异常驱动的最大枚举条目上限。
- Day 1 尚未完成的代码：frame size 枚举（discrete/stepwise/continuous）、frame interval 枚举（原始 rational 与零分母处理）、目标 `MJPG 1280x720@30` 判断、真实 syscall 默认表；完整 `by-id`/`by-path`、identity resolver 和 probe JSON CLI 可作为明确的 Day 2 缺口，不得误报已完成。
- Day 1 尚未完成的验证：目标板真实 QUERYCAP/格式/尺寸/帧率与权限、节点及稳定身份核对；目标板固定输入 x264enc H.264 输出需可解码并统计实际帧数；RTSP 开发依赖需在目标板预检。当前只有主机 x264enc 的30帧/1秒成功结果。
- Day 1 尚未完成的收口：清理 `src/mapped_region.cpp` 的尾随空格（当前 `git diff --check` 报第90行），复核资源层、运行相应全量回归，并画出应用 fd → `/dev/videoN` → uvcvideo → USB 设备的所有权关系。覆盖率和本轮 ASan/UBSan 尚未执行，不得写成通过。
- 工作区边界：HEAD 仍为 `a4c1a76`；保留 `AGENTS.md`、`src/mapped_region.cpp`、`src/v4l2_probe.cpp/.hpp`、`tests/v4l2_probe_test.cpp` 与本进度文件中的现有修改。不要回退或覆盖用户已完成的 RED/GREEN。
- 协作偏好：一次只告诉用户一个可执行步骤，包含预期 RED 或 GREEN；等用户反馈后再给下一步，不一次列出十几步。

后续每次有意义的实现/验证后追加简短交接：日期、涉及阶段、代码版本/dirty状态、完成的行为、命令与退出结果、run_id/证据路径、未通过项、下一项任务。已有详细日志只链接，不重复抄录。

### 2026-09-09 - Day 1 代码与主机验证收口

- 代码：完成真实 Linux syscall 表、QUERYCAP、format/size/interval 有界枚举、最多3次 `EINTR` 重试、discrete/stepwise/continuous 原始表示、零分母校验、MJPG 1280x720@30 精确 rational 判断，以及 `Present/Missing/Unknown` 聚合。枚举失败保持 `Unknown`，不会误报 `Missing`；`open_v4l2_device`可把close失败接收器传给`UniqueFd`。
- 重构：将原1245行 V4L2 测试拆为device、enumeration、target-mode、syscall与共享fake；将目标判断从828行probe实现拆至独立文件。最大相关测试文件643行，probe实现668行。清理`MappedRegion`尾随空格并保持资源语义不变。
- 审查修复：补齐EINTR上限、未知枚举类型、interval部分结果、size/interval聚合失败和close失败传递测试；修复极限32位rational计算中分母乘法溢出导致的误匹配。
- 复审：未发现CRITICAL/HIGH/MEDIUM正确性问题；Day 2接入完整probe报告时必须提供实际diagnostic sink，不能使用默认忽略策略。
- 回归：普通构建与 `ctest --test-dir build-ninja --output-on-failure` 为148/148通过；`git diff --check`通过。ASan/UBSan独立构建在 `ASAN_OPTIONS=detect_leaks=0` 下148/148通过，关闭LSan是因为沙箱ptrace不兼容。
- 覆盖率：全仓自有`src/`行覆盖率89.3%（1206/1350），函数94.0%（126/134）；Day 1资源/V4L2核心行覆盖率94.4%（440/466），函数91.8%（45/49）。
- 媒体主机验证：固定30帧、1280x720@30输入经 `x264enc ! h264parse ! mp4mux` 成功；`ffprobe`读取H.264、1秒、30帧，完整解码退出0。主机缺少 `gstreamer-rtsp-server-1.0` 与 `rtspclientsink`。
- 所有权：复核[fd、mapping和V4L2 node层次](archive/w2/W2-core.md#43-fdmapping-和-v4l2-node-的层次)：`UniqueFd`只拥有一次open得到的进程fd，`MappedRegion`独立拥有address/length；close/munmap都不拥有或删除物理USB设备。
- 证据：[Day 1 closeout summary](../evidence/day1/20260909-closeout/summary.md)。
- 阻塞：目标板 `10.42.0.2` 不可达；`enx00e04c1c5d20` 为unavailable、carrier off，ping 2/2丢失，SSH无响应。因此真实节点/权限/身份/MJPG目标模式、板端x264输出和RTSP依赖均保持待验收，Day 1不能标为“通过”。
- 下一步：恢复开发板连接后补上述HIL；`camcore probe --device PATH --json`和完整CLI/identity输出属于Day 2。

### 2026-09-09 - Day 1 目标板 HIL 通过

- 连接与身份：本机有线端为`10.42.0.1`，Orange Pi为`ubuntu@10.42.0.2`；板端确认Orange Pi 5 Plus、Ubuntu 24.04、Rockchip 6.1.0、AArch64。用户属于`video`组。
- 节点与权限：`/dev/video0`为`uvcvideo` RGB capture，`/dev/video1`为metadata；USB身份`2bc5:0501`，by-id和by-path均稳定解析到`/dev/video0`。QUERYCAP含Video Capture与Streaming。
- 目标模式：外部工具枚举出离散`MJPG 1280x720@30`；当前CamCore V4L2核心在板端原生编译运行，报告`effective_caps=0x4200001`、目标模式`present`、退出0且无close错误。
- 补充采集：MMAP抓取120帧1280x720 MJPEG并完整解码，报告1次丢帧；驱动接受30 fps，但本次9.76秒、后段约12.9 fps。Day 1模式支持验收通过，真实持续30 fps未通过；诊断过程与后续定位顺序见[帧率不匹配排查记录](learn_log/2026-09-09_day1_frame_rate_mismatch.md)。
- 编码：FFmpeg `libx264`固定输入生成90帧、1280x720@30、3秒H.264，编码0.53秒，完整解码退出0。GStreamer `openh264enc`也生成可解码90帧文件，但仍打印`cmInitParaError`。板端缺少GStreamer `x264enc`。
- RTSP预检：`pkg-config`、`libgstrtspserver-1.0-dev`与`rtspclientsink`未安装，候选包可从apt获得；本次未修改板端软件。
- 证据：[Day 1 closeout summary](../evidence/day1/20260909-closeout/summary.md)与[板端原始日志](../evidence/day1/20260909-closeout/target-hil-raw.txt)。Day 1状态更新为通过。
- 下一步：按用户指示暂停在 Day 1，不执行 Day 2。

### 2026-09-09 - Day 2 probe 非法路径 CLI

- 行为：新增 `probe --device PATH --json` 的非法路径报告路由；路径策略拒绝发生在 `open()` 前，输出固定 schema v1、`probe_status=unknown`、`reason=invalid_device_path`，返回 exit `3`，stderr 为空。
- 测试：新增 `ProbeCliTest.RejectedPathReturnsSchemaJsonAndExitThree`；该测试先 RED（旧程序返回 exit `2`/Doctor usage），再 GREEN。
- 验证：`cmake --build build-ninja --target camcore_cli_test` 成功；Doctor 两项与 Probe 两项 CLI 回归共 4/4 通过；`git diff --check` 通过。
- 范围：尚未实现合法设备 open 后的 QUERYCAP/identity/format 报告；未进入采集初始化。`.git` 当前只读，未创建 checkpoint commit。
- 下一项：补齐 probe 合法路径的 open 失败 JSON/exit `4` RED 测试，再接入真实 QUERYCAP 报告。

### 2026-09-09 - Day 2 probe open 失败报告

- 行为：报告层新增可注入 `V4l2Syscalls` 的入口；合法字符设备路径在 `open()` 返回 `-1/EACCES` 时输出 schema v1、`reason=device_open_failed`、原始 `errno=EACCES`，并返回 exit `4`。
- 资源合同：失败的 `open()` 没有产生 fd owner，因此调用次数为 `lstat/open/fstat/ioctl/close = 1/1/0/0/0`。
- TDD：用户补充 exit `4` 关键断言；RED 为双参数入口未定义的链接错误。用户请求 AI 接管实现和完整断言后，目标测试 GREEN；相关回归 62/62、全量 CTest 151/151 通过，`git diff --check` 通过。
- 掌握记录：`主题=probe open 失败错误传播 | 工程状态=通过 | 掌握级别=M0/unverified | 用户证据=预测 lstat/open/fstat/close 次数并补 exit 4 断言 | 最高提示级别=三级/本步接管 | 学习债务=独立补 open 成功后 fstat 失败且 close 恰好一次的相邻测试`。
- 限制：当前 `.git` 只读，未创建 RED/GREEN checkpoint commit；单参数真实 CLI 入口仍未接入 open/QUERYCAP。

### 2026-09-09 - Day 2 真实 CLI 接入路径检查

- 行为：单参数生产入口委托给双参数报告入口并使用 `system_v4l2_syscalls()`；本步只接通真实 path/open 路径，不接 QUERYCAP。
- TDD：用户补充缺失 `/dev/video999999` 应返回 exit `3` 的关键断言；RED 实际为 exit `5`，接管包装函数后 GREEN。真实命令返回 `reason=invalid_device_path`、`errno=2/ENOENT`，CLI 回归 5/5 通过，`git diff --check` 通过。
- 掌握记录：`主题=生产入口与可测试入口委托 | 工程状态=通过 | 掌握级别=M0/unverified | 用户证据=正确解释 lstat 失败未调用 open，所以不是 exit 4 | 最高提示级别=本步接管 | 学习债务=独立完成 fstat 失败后的单次 close 变体`。

### 2026-09-10 - Day 2 fstat 失败资源迁移测试

- 行为：用户补充 `close_calls == 1` 关键断言，验证 `open()` 成功取得 fd 后，`fstat()` 失败会在错误返回时由局部 `UniqueFd` 析构清理；目标测试通过，相关 open 生命周期测试 4/4 通过。
- 掌握记录：`主题=fd owner 与 fstat 失败清理 | 工程状态=通过 | 掌握级别=M1 | 用户证据=预测 1/1/1/0/1、亲手补 close 断言，并在分步追问后说明 owned_fd owner、失败即 return 和析构清理 | 最高提示级别=三级（AI搭测试框架并分步纠正概念） | 学习债务=无完整答案提示下完成一个新的 fd 清理变体后升 M2`。

### 2026-09-10 - Day 2 QUERYCAP 失败报告

- 行为：open 成功后调用已有 `query_v4l2_capabilities()`；`VIDIOC_QUERYCAP` 返回 `EIO` 时输出 schema v1、`reason=querycap_failed`、`operation=ioctl`、`ioctl=VIDIOC_QUERYCAP`、原始 errno，并返回 exit `5`。
- 资源合同：fd 由 `open_result.fd` 内的 `UniqueFd` 拥有；失败报告返回时析构并 close 一次，调用次数为 `lstat/open/fstat/ioctl/close = 1/1/1/1/1`。
- TDD：目标测试先 RED（实际 `probe_incomplete` 且 errors 为空），最小实现后 GREEN；相关 7/7、全量 CTest 154/154 通过，`git diff --check` 通过，复审无 CRITICAL/HIGH/MEDIUM 问题。
- 掌握记录：`主题=QUERYCAP 失败错误传播与 fd 清理 | 工程状态=通过 | 掌握级别=M0/unverified | 用户证据=无（用户要求跳过提问并直接推进本小板块） | 最高提示级别=本步交付 | 学习债务=解释 ioctl 失败后 errno 保存、fd owner 与返回时 close；独立补 QUERYCAP 相邻失败变体`。

### 2026-09-10 - Day 2 QUERYCAP 成功 JSON

- 行为：QUERYCAP 成功后把 driver/card/bus/version、raw capabilities、effective capabilities、`uses_device_caps`、single/multi capture 与 streaming 写入 schema v1 的 `querycap` 对象。
- 边界：完整 probe 尚未完成，因此仍为 `probe_status=unknown`、`reason=probe_incomplete`、exit `5`；identity 为 null、formats 为空、target 为 unknown，fd 返回时 close 一次。
- TDD：成功测试先因 `querycap=null` RED，最小序列化实现后 GREEN；相关 8/8、全量 CTest 155/155 通过，`git diff --check` 通过，复审无 CRITICAL/HIGH/MEDIUM 问题。
- 掌握记录：`主题=QUERYCAP 成功 observation 到 JSON | 工程状态=通过 | 掌握级别=M0/unverified | 用户证据=无（本步直接交付） | 最高提示级别=本步交付 | 学习债务=说明 raw/device/effective capabilities 的选择关系`。
- 低风险缺口：报告层尚未单独覆盖无 `V4L2_CAP_DEVICE_CAPS` 时的 fallback 序列化；底层 effective capability 测试已覆盖，不阻塞本步。

### 2026-09-10 - Day 2 ENUM_FMT 失败报告

- 行为：QUERYCAP 成功后复用同一个 fd 调用 `enumerate_v4l2_formats()`；第一次 `VIDIOC_ENUM_FMT` 返回 `EIO` 时，报告 `reason=format_enumeration_failed`，保留已取得的 QUERYCAP 事实，并写入原始 errno 与 `format_index=0`。
- 资源合同：唯一 fd owner 仍是局部 `open_result.fd` 内的 `UniqueFd`；格式枚举失败返回时析构并 close 一次，调用次数为 `lstat/open/fstat/ioctl/close = 1/1/1/2/1`，两次 ioctl 顺序为 QUERYCAP、ENUM_FMT。
- TDD：两条目标测试先 RED（旧实现只有 1 次 ioctl，仍报告 `probe_incomplete` 且 errors 为空），最小接线后 GREEN；相关测试 15/15、全量 CTest 156/156 通过，`git diff --check` 通过。
- 掌握记录：`主题=ENUM_FMT 失败错误传播与 fd 清理 | 工程状态=通过 | 掌握级别=M0/unverified | 用户证据=正确预测调用次数 1/1/1/2/1 | 最高提示级别=本步交付 | 学习债务=解释为何两次 ioctl 共用一个 fd owner，并独立完成相邻 ENUM_FMT 失败变体`。
- 边界：本步没有序列化格式成功结果，也未进入尺寸、帧率、identity 或采集初始化。

### 2026-09-10 - Day 2 单个格式 JSON

- 行为：`make_report()` 接收 `V4l2FormatObservation` 列表并显式转换为 JSON；单个 MJPG 格式输出 `pixel_format`、FourCC 原始整数 `fourcc_value`、description 和空 `sizes`，末尾 `EINVAL` 仍表示正常枚举结束。
- 数据与资源：`format_result.formats` 不再被报告层丢弃；QUERYCAP、ENUM_FMT index 0 成功和 index 1 的正常结束共 3 次 ioctl，同一个 fd 始终由局部 `UniqueFd` 唯一拥有并在返回时 close 一次，调用次数为 `1/1/1/3/1`。
- TDD：用户亲手补 `formats.size() == 1` 关键断言，目标测试实际 RED（实际 0、期望 1）；最小序列化后 GREEN。相关测试 16/16、全量 CTest 157/157 通过，`git diff --check` 通过，复审无 CRITICAL/HIGH/MEDIUM 问题。
- 掌握记录：`主题=ENUM_FMT 成功结果到 JSON | 工程状态=通过 | 掌握级别=M0/unverified | 用户证据=正确预测调用次数 1/1/1/3/1、定位 make_report 中硬编码的空 formats、亲手补关键断言并尝试增加参数 | 最高提示级别=本步交付 | 学习债务=解释 Observation 与 EnumerationResult 的层级区别，并独立完成一个相邻格式/尺寸变体`。
- 边界：完整 probe 仍为 `probe_incomplete`/exit `5`；本步没有调用 `VIDIOC_ENUM_FRAMESIZES`，也未进入 interval、identity、target 结论或采集初始化。

### 2026-09-10 - Day 2 FRAMESIZES 失败报告

- 行为：格式列表非空时，报告链路使用首个已枚举格式的原始 `pixel_format` 调用 `enumerate_v4l2_frame_sizes()`；首次 `VIDIOC_ENUM_FRAMESIZES` 返回 `EIO` 时输出 `frame_size_enumeration_failed`、原始 errno 和 `size_index=0`，同时保留 QUERYCAP 与格式 JSON。
- 边界与资源：格式列表为空时不凭空查询硬编码 MJPG；唯一 fd owner 仍是局部 `UniqueFd`，错误返回时 close 一次。目标失败路径调用次数为 `lstat/open/fstat/ioctl/close = 1/1/1/4/1`。
- TDD：用户亲手补失败原因断言并实际得到 RED（旧实现为 `probe_incomplete`）；第一次实现已能让新测试通过，但因无条件查询硬编码 MJPG 导致两条相邻测试失败，随后在用户明确要求接管后增加空保护并改用 `format_result.formats.front().pixel_format`。相关测试 25/25、全量 CTest 158/158 通过，`git diff --check` 通过，复审无 CRITICAL/HIGH/MEDIUM 问题。
- 掌握记录：`主题=FRAMESIZES 失败错误传播与前置格式约束 | 工程状态=通过 | 掌握级别=M0/unverified | 用户证据=正确预测调用次数 1/1/1/4/1、亲手补 RED 断言并完成首次调用及错误分支 | 最高提示级别=本步交付 | 学习债务=独立解释为何空格式不得查询尺寸，并完成相邻离散尺寸成功变体`。
- 限制：当前只处理第一个格式的尺寸失败；未序列化尺寸成功结果，也未进入 stepwise/continuous、interval、identity、target 结论或采集初始化。

### 2026-09-10 - Day 2 单个离散尺寸 JSON

- 行为：首个格式的 `frame_size_result.sizes` 被显式传入报告层；离散 `1280x720` 输出 `kind=discrete`、整数 width/height、`range=null` 与空 intervals，并保持 `probe_incomplete`/exit `5`。
- 数据与资源：测试提供一个格式和一个离散尺寸；size index 0 成功、index 1 以 `EINVAL` 正常结束，因此调用次数为 `lstat/open/fstat/ioctl/close = 1/1/1/5/1`。空格式仍不访问 `front()`，fd 仍由局部 `UniqueFd` 在返回时 close 一次。
- TDD：用户正确预测调用次数和 `sizes.size()==1`，并亲手补数量断言；目标测试实际 RED（JSON sizes 实际 0、期望 1），接管实现后 GREEN。相关测试 26/26、全量 CTest 159/159 通过，`git diff --check` 通过，复审无 CRITICAL/HIGH/MEDIUM 问题。
- 掌握记录：`主题=离散 FRAMESIZES 结果到 JSON | 工程状态=通过 | 掌握级别=M0/unverified | 用户证据=正确推导 1/1/1/5/1 和 sizes 数量，并能从 fake 响应数理解 index 0 成功/index 1 正常结束 | 最高提示级别=本步交付 | 学习债务=独立解释 frame_size_result.sizes 到 formats[0].sizes 的数据关联，并完成相邻 stepwise 尺寸变体`。
- 边界：当前序列化器只输出 discrete 尺寸；stepwise/continuous、interval、identity、target 结论和采集初始化均未实现。

### 2026-09-10 - Day 2 单个 stepwise 尺寸 JSON

- 行为：首个格式的 stepwise 尺寸输出 `kind=stepwise`；离散 `width/height` 为 null，`range` 完整保留宽高各自的 min/max/step 六个字段，`intervals` 仍为空。
- 数据与资源：测试提供一个格式和一个 stepwise 尺寸；size index 0 成功、index 1 以 `EINVAL` 正常结束，调用次数为 `lstat/open/fstat/ioctl/close = 1/1/1/5/1`；同一个 fd 由局部 `UniqueFd` 在返回时 close 一次。
- TDD：数量断言先实际 RED（JSON sizes 实际 0、期望 1），用户分步实现 stepwise 分支、null 字段和 range；补齐完整字段断言后目标测试、相关 16/16 与全量 CTest 160/160 均通过，`git diff --check` 通过。
- 掌握记录：`主题=stepwise FRAMESIZES 结果到 JSON | 工程状态=通过 | 掌握级别=M0/unverified | 用户证据=亲手实现 stepwise 序列化并补 step_height 断言，但迁移验收依赖完整答案 | 最高提示级别=三级/本步交付收口 | 学习债务=不看答案解释 null 与 range 合同，并独立完成相邻 continuous 尺寸变体`。
- 边界：本步没有进入 continuous、interval、identity、target 结论或采集初始化。

### 2026-09-11 - Day 2 continuous 尺寸 JSON

- 行为：`frame_sizes_to_json()` 新增 continuous 分支；输出 `kind=continuous`、`width/height=null`，并保留最小/最大宽高范围，省略 step 字段。
- TDD：补充 continuous JSON 关键断言后目标测试先 RED（`sizes.size()` 实际 0、期望 1）；最小实现后目标测试 GREEN。
- 验证：`cmake --build build-ninja --target camcore_unit_test -j2` 成功；`./build-ninja/tests/camcore_unit_test --gtest_filter='V4l2ProbeReportTest.FrameSizeEnumerationSuccessPopulatesOneContinuousSize'` 通过 1/1。
- 掌握记录：`主题=continuous 尺寸 observation 到 JSON | 工程状态=通过 | 掌握级别=M1 | 用户证据=能定位枚举结果已存在但在报告序列化层被跳过 | 最高提示级别=一级 | 学习债务=独立完成 continuous 相邻边界或解释 step 字段为何省略`。
- 下一项：进入帧间隔（interval）报告链路前，先完成 continuous 尺寸的相邻边界验收，确认范围字段与资源调用次数不回归。

### 2026-09-11 - Day 2 离散帧间隔 JSON

- 行为：报告链路对首个离散尺寸调用 `enumerate_v4l2_frame_intervals()`，将离散 `1/30` interval 输出到 `sizes[0].intervals[0]`，并保留同一 fd owner 与错误返回清理。
- TDD：目标测试先验证 intervals 数量为 1，实际为空而 RED；接入枚举与离散 interval 序列化后 GREEN。
- 验证：仅运行必要目标命令：`cmake --build build-ninja --target camcore_unit_test -j2` 成功；目标测试 `FrameIntervalEnumerationSuccessPopulatesOneDiscreteInterval` 通过 1/1。
- 掌握记录：`主题=离散帧间隔枚举到 JSON | 工程状态=通过 | 掌握级别=M0/unverified | 用户证据=预测枚举层级与 ioctl 计数并明确接管本步 | 最高提示级别=本步接管 | 学习债务=解释 interval 查询只对具体离散尺寸进行，并独立完成 interval 失败清理变体`。
- 测试策略：遵循必要测试原则，本步未重复运行全量 CTest。

### 2026-09-11 - 帧间隔范围 JSON 参数化验证

- 修改：将报告层原 stepwise interval 数量测试改为 `RangeKinds/V4l2IntervalRangeReportTest.PreservesRangeJson` 参数化测试，复用同一 fixture 验证 stepwise 与 continuous；本轮未修改生产实现，也未重复新增底层枚举测试。
- 证据范围：完整比较输出对象的 kind、interval=null、range.min/max/step 六个整数；同时验证 errors 为空、probe_incomplete/exit 5、ioctl 7 次与 close 1 次。
- 验证：`cmake --build build-ninja --target camcore_unit_test -j2` 成功；`./build-ninja/tests/camcore_unit_test --gtest_filter='RangeKinds/V4l2IntervalRangeReportTest.*'` 一次运行 2/2 通过。本轮是现有实现的测试补强，无新增 RED，不宣称完整回归通过。
- 掌握记录：`主题=帧间隔范围 JSON 与枚举测试边界 | 工程状态=上述目标验证通过 | 掌握级别=M0/mastery=unverified | 用户证据=指出已有 continuous 底层枚举测试，要求复用并直接完成报告验证 | 最高提示级别=本步交付 | 学习债务=独立解释 observation.kind 与 JSON kind 的区别，并修改一个范围值及对应断言`。
- 范围提醒：本轮仅收口已授权的报告测试；后续回到当前三天 MVP 的真实 capture 主线，不自动扩展 probe 枚举树。

### 2026-09-11 - 三天 MVP Day 1：缓冲区申请辅助函数

- 用户尝试：填写请求数量、采集类型、内存映射方式及设备控制调用；成功返回驱动实际数量。首次构建因使用不存在的 `SystemError::from_errno()` 失败，目标用例未执行。
- 本步接管修正：直接聚合构造 `SystemError`，失败后立即保存 errno；删除多余返回与占位语句，添加解释注释。借用 fd，不在该函数中关闭。
- 验证：`cmake --build build-ninja --target camcore_unit_test -j2` 成功；`./build-ninja/tests/camcore_unit_test --gtest_filter='V4l2CaptureTest.RequestMmapBuffers*'` 一次运行 2/2 通过，覆盖请求 4/实际 2 和 EIO 错误保留、无数量、借用 fd 不关闭；`git diff --check` 通过。未跑全量回归；失败用例是本轮新增验证，不声称单独经历运行时 RED。
- 边界：仅完成缓冲区申请辅助函数；完整初始化失败清理、映射、启动采集及真实硬件输出仍未验收，不代表 Day 1 完成。
- 掌握记录：`主题=缓冲区申请与结构化错误 | 工程状态=目标测试通过 | 掌握级别=M0/mastery=unverified（接管修正部分） | 用户证据=预测实际数量 2，亲手填写参数、调用及成功返回 | 最高提示级别=框架提示/本步接管 | 学习债务=独立解释错误对象各字段、errno 保存时机和借用 fd 的清理责任`。

### 2026-09-11 - 缓冲区申请失败的组合清理验证

- 按用户要求扩展现有失败测试：用 `open_v4l2_device` 获得局部 UniqueFd，借给缓冲区申请函数；失败返回时 close 为 0，局部 owner 退出作用域后 close 恰好为 1。未新增重复用例或生产实现。
- 增量构建成功；目标 `V4l2CaptureTest.RequestMmapBuffersPreservesFailureWithoutClosingBorrowedFd` 一次运行 1/1 通过。
- 边界：此证据验证测试作用域内的打开/申请函数组合；完整采集初始化入口尚未实现，不能写成初始化端到端通过。
- 掌握记录：`主题=借用 fd 与 owner 析构 | 工程状态=组合清理测试通过 | 掌握级别=M0/mastery=unverified | 用户证据=初次预测 1/1，经解释应为 0/1，要求 AI 添加断言 | 最高提示级别=本步交付 | 学习债务=独立解释为何申请失败后只能由外层 owner 关闭一次`。

### 2026-09-11 - Day 1 QUERYBUF 查询

- 行为：新增 `query_v4l2_buffer()`；设置 index、Video Capture 类型和 MMAP 内存方式，调用 `VIDIOC_QUERYBUF`（注释：查询指定视频缓冲区参数），成功返回驱动填写的 length 与映射 offset，失败返回结构化错误并保留 size_index 上下文。
- TDD：目标测试先因占位实现返回空 buffer 而 RED；按用户明确要求接管后完成最小实现，目标测试 GREEN。
- 验证：`cmake --build build-ninja --target camcore_unit_test -j2` 成功；`./build-ninja/tests/camcore_unit_test --gtest_filter='V4l2CaptureTest.QueryBufferReturnsLengthAndOffset'` 通过 1/1。未跑全量回归。
- 资源边界：函数借用 fd，不执行 close；本步只查询参数，尚未执行 MMAP（注释：把驱动缓冲区映射到进程地址空间）。

### 2026-09-11 - Day 1 QUERYBUF 失败清理验收

- 行为：补充 `VIDIOC_QUERYBUF` 返回 `EIO` 的失败测试，验证 `buffer_query_failed`、`query_buffer`、`ioctl`、`fd=7`、请求名、原始 errno 和 `size_index` 均保留；失败时不返回 buffer。
- 资源合同：`query_v4l2_buffer()` 借用外部 fd，函数内部 `close_calls == 0`；外层 `UniqueFd` owner 退出作用域后 `close_calls == 1`。
- 验证：`cmake --build build-ninja --target camcore_unit_test -j2` 成功；`./build-ninja/tests/camcore_unit_test --gtest_filter='V4l2CaptureTest.QueryBuffer*'` 通过 2/2；`git diff --check` 通过。
- 掌握记录：`主题=QUERYBUF 失败错误传播与借用 fd 清理 | 工程状态=通过 | 掌握级别=M0/mastery=unverified（本步接管） | 用户证据=先预测内部 close=0、外部 close=1；AI补充完整失败断言 | 最高提示级别=本步接管 | 学习债务=解释 SystemError 字段并独立完成 MMAP 映射失败变体`。
- 边界：尚未实现或验收 `mmap`、映射区域集合、`STREAMON`、`poll`、停止通知及真实单帧输出。

### 2026-09-11 - Day 1 单缓冲区 MMAP 映射

- 行为：新增 `map_v4l2_buffer()`，使用 QUERYBUF 的 length/offset 调用 `mmap`（注释：把设备缓冲区映射到进程地址空间）；成功返回由 `MappedRegion` 唯一拥有的区域，析构时调用注入的 `munmap`（注释：解除映射）。
- 失败路径：`mmap` 返回 `MAP_FAILED` 时保存 `ENOMEM`，输出 `buffer_map_failed`、`map_buffer`、`mmap`、fd 和 `size_index`，不返回 region 且不调用 `munmap`。
- 验证：`cmake --build build-ninja --target camcore_unit_test -j2` 成功；`./build-ninja/tests/camcore_unit_test --gtest_filter='V4l2CaptureTest.*Buffer*'` 通过 6/6（含新增映射成功/失败 2 条）；`git diff --check` 通过。未跑全量回归。
- 资源边界：映射函数借用 fd，不关闭 fd；成功 region 在 owner 离开作用域时恰好解除映射；失败路径不产生 mapping。
- 掌握记录：`主题=单缓冲区 MMAP 映射与失败清理 | 工程状态=目标测试通过 | 掌握级别=M0/mastery=unverified（本步接管） | 用户证据=预测 munmap=0、外层 close=1；AI补充实现与完整断言 | 最高提示级别=本步接管 | 学习债务=解释 mmap 参数与 MappedRegion owner 关系，并独立完成映射长度为零或相邻失败变体`。
- 边界：尚未实现映射区域集合、多缓冲区初始化、`STREAMON`、`poll`、停止通知及真实单帧输出。

### 2026-09-11 - Day 1 多缓冲区映射失败清理

- 行为：新增 `map_v4l2_buffers()`，按 index 依次复用单缓冲区映射；第 0 个映射成功、第 1 个返回 `MAP_FAILED/ENOMEM` 时，返回错误并让已取得的 `MappedRegion` 集合在失败返回时释放。
- 资源合同：本步验证 `mmap_calls == 2`、已成功映射区域的 `munmap_calls == 1`、失败映射不产生额外 `munmap`，借用 fd 在函数内不关闭，外层 owner 最终 `close_calls == 1`。
- 实现修正：首次构建发现 `MappedRegion` 不可拷贝；将局部结果改为可移动对象后，用移动语义转移唯一 owner，避免重复释放。
- 验证：`cmake --build build-ninja --target camcore_unit_test -j2` 成功；`./build-ninja/tests/camcore_unit_test --gtest_filter='V4l2CaptureTest.MapBuffersReleasesEarlierRegionsWhenLaterMapFails'` 通过 1/1；`git diff --check` 通过。未跑全量回归。
- 掌握记录：`主题=多缓冲区映射集合与部分失败回滚 | 工程状态=目标测试通过 | 掌握级别=M0/mastery=unverified（本步接管） | 用户证据=预测 munmap=1、close=1；AI完成实现与测试 | 最高提示级别=本步接管 | 学习债务=解释 move-only owner 如何避免映射重复释放，并独立完成 QUERYBUF 失败后的集合清理变体`。
- 边界：尚未接入 `STREAMON`、`QBUF`（注释：把缓冲区放回驱动队列等待采集）、`poll`、停止通知和真实单帧输出。

### 2026-09-11 - Day 1 QBUF 入队

- 行为：新增 `queue_v4l2_buffer()`，设置 Video Capture 类型和 MMAP 内存方式，调用 `VIDIOC_QBUF`（注释：把缓冲区交给驱动等待采集）；失败时保留 `EIO`、索引和 fd 上下文。
- 资源合同：函数借用 fd，不关闭 fd，也不释放映射；成功和失败均只调用一次 ioctl。
- 验证：`cmake --build build-ninja --target camcore_unit_test -j2` 成功；`./build-ninja/tests/camcore_unit_test --gtest_filter='V4l2CaptureTest.*Queue*'` 通过 2/2；`git diff --check` 通过。未跑全量回归。
- 边界：尚未实现 `STREAMON`（注释：启动视频流）、`DQBUF`（注释：取回已填充缓冲区）、`poll`、停止通知和真实单帧输出。
- 掌握记录：`主题=QUERYBUF 长度与偏移 | 工程状态=目标测试通过 | 掌握级别=M0/mastery=unverified（本步接管） | 用户证据=能预测 offset 是映射参数并明确三项实现要求 | 最高提示级别=本步接管 | 学习债务=独立完成 QUERYBUF 失败错误断言或解释 offset 到 mmap 的数据流`。

### 2026-09-11 - Day 1 STREAMON 启动视频流

- 行为：新增 `stream_on_v4l2_capture()`，以 `V4L2_BUF_TYPE_VIDEO_CAPTURE` 调用 `VIDIOC_STREAMON`（注释：启动视频流）；成功无错误，失败保留 `EIO`、请求名和 fd 上下文。
- 资源合同：函数借用 fd，不关闭 fd，也不解除 MMAP；成功/失败均只调用一次 `ioctl`。
- 验证：`cmake --build build-ninja --target camcore_unit_test -j2` 成功；`./build-ninja/tests/camcore_unit_test --gtest_filter='V4l2CaptureTest.*Stream*'` 通过 2/2；`git diff --check` 通过。未跑全量回归。
- 掌握记录：`主题=STREAMON 启动采集与失败传播 | 工程状态=通过 | 掌握级别=M0/mastery=unverified（本步接管） | 用户证据=预测失败时 close=0、映射不解除；AI补充实现与断言 | 最高提示级别=本步接管 | 学习债务=解释 STREAMON 的 type 参数及失败后由上层执行的逆序清理`。

### 2026-09-11 - Day 1 DQBUF RED 脚手架

- 测试脚手架：fake 支持 `VIDIOC_DQBUF`（注释：取回已填充缓冲区）的请求记录与响应回填；新增 `DequeuesFilledBuffer`，准备验证 index=2、bytesused=1500 及借用资源不清理。
- RED 证据：构建按预期失败，因生产接口 `dqbuf_v4l2_buffer` 尚不存在；未运行全量测试。
- 文件位置：fake 字段/分支在 `tests/v4l2_probe_test_support.hpp`；关键测试在 `tests/v4l2_capture_test.cpp`。下一步实现生产接口并运行该单目标。

### 2026-09-11 - Day 1 DQBUF 本步接管收口

- 行为：用户明确“接管”后完成 `dqbuf_v4l2_buffer()`，成功返回驱动填写的 index、bytesused；失败立即保存 errno，返回结构化错误且不返回 buffer，不把未确认的索引写入错误上下文。
- 资源边界：借用设备句柄，函数不关闭句柄、不解除映射、不自动归还缓冲区；返回的是元数据，不是帧副本。调用方后续须验证索引和有效长度，处理数据后归还缓冲区。
- 必要验证：沿用上一轮已记录的缺接口编译 RED，不重复执行；扩展成功用例验证请求参数，补一条 EIO 失败/资源不释放用例。`cmake --build build-ninja --target camcore_unit_test -j2` 成功；一次运行 `./build-ninja/tests/camcore_unit_test --gtest_filter='V4l2CaptureTest.Dequeue*'`，2/2 通过；`git diff --check` 通过。新增失败用例未单独运行 RED；未跑全量 CTest、覆盖率或硬件验证。
- 掌握记录：`主题=DQBUF 元数据与错误传播 | 工程状态=上述目标测试通过 | 掌握级别=M0/mastery=unverified | 用户证据=明确要求本步接管并少测试，尚无独立实现或迁移验收 | 最高提示级别=本步接管 | 学习债务=独立解释索引如何定位映射及 bytesused 与映射长度的区别，并完成一个相邻错误变体 | 复测日期=待定`。
- 下一项：先阅读本步实现并完成相邻理解验收；后续继续三天 MVP 采集主线，完整初始化、停止清理和真实单帧输出仍待实现/验收。下一个核心行为恢复学习模式。

### 2026-09-11 - DQBUF bytesused 边界验收

- 修改：新增 `is_v4l2_buffer_bytes_used_valid()`，只检查 `bytesused <= mapped_length`；不接触 fd、映射或 QBUF，越界时由外层报告错误并负责后续清理/归还。
- 验证：增量构建成功；一次运行 DQBUF 成功、失败及边界目标，共 3/3 通过；`git diff --check` 通过。未跑全量 CTest。
- 掌握记录：`主题=bytesused 与映射长度边界 | 工程状态=目标验证通过 | 掌握级别=M0/mastery=unverified（本步接管） | 用户证据=说明 index=2 从对应区域起始地址读取到 bytesused，并指出越界应报错、由外层 QBUF | 最高提示级别=本步接管 | 学习债务=解释零字节帧与 index 越界策略，并独立完成消费者读取/归还变体 | 复测日期=待定`。

### 2026-09-11 - DQBUF index 边界验收

- 修改：新增 `is_v4l2_buffer_index_valid()`，仅接受 `index < mapped_count`；越界判断不释放 `MappedRegion`，也不触碰借用 fd 或 QBUF。
- 验证：增量构建成功；一次运行 DQBUF 与两个边界目标，共 4/4 通过；`git diff --check` 通过。未跑全量 CTest。
- 掌握记录：`主题=DQBUF index 与映射数组边界 | 工程状态=目标验证通过 | 掌握级别=M0/mastery=unverified（本步接管） | 用户证据=预测 3 个区域中 index=2 有效、index=3 无效，并指出 fd/映射由外层 owner 管理 | 最高提示级别=本步接管 | 学习债务=解释 MappedRegion owner 与 mmap 创建者的区别，并独立完成消费者越界错误传播变体 | 复测日期=待定`。

### 2026-09-11 - 采集等待超时：预测与测试脚手架

- 用户预测：返回超时，取帧 0 次、关闭设备 0 次，符合当前合同。
- AI-OWNED 支撑：系统调用表末尾增加可注入的 poll 函数指针；fake 记录等待参数并立即返回超时，新增 `WaitTimeoutDoesNotDequeueOrReleaseResources`，关键状态断言留给用户填写。
- 当前状态：未运行构建或测试，不宣称 RED/GREEN；等待接口 `wait_v4l2_capture` 及 `V4l2WaitStatus` 尚未实现，真实 poll 尚未绑定。下一步由用户补充 TODO 断言，再运行一次目标 RED；不重复已完成的 DQBUF 测试。
- 掌握记录：`主题=采集等待超时 | 工程状态=脚手架待补断言 | 掌握级别=unverified | 用户证据=正确预测超时与 0/0 调用次数 | 最高提示级别=接口定位 | 学习债务=待核心分支尝试和相邻验收 | 复测日期=待定`。

### 2026-09-11 - 采集等待超时：用户断言与编译 RED

- 用户已在 `tests/v4l2_capture_test.cpp:304` 补入 `EXPECT_EQ(result.status, camcore::detail::V4l2WaitStatus::Timeout)`；该断言与预测一致。
- 一次运行 `cmake --build build-ninja --target camcore_unit_test -j2`，退出 1：第 301 行找不到 `wait_v4l2_capture`，第 304 行未声明 `V4l2WaitStatus`。这是测试引用尚不存在接口的编译 RED，未执行测试用例，未跑全量回归。
- 下一步：用户在 `src/v4l2_capture.hpp` 定义等待状态、返回结构并声明接口，再尝试等待核心分支；本轮仅只读核对代码和记录证据，没有代写核心实现。
- 掌握记录：`主题=等待超时断言 | 工程状态=编译 RED 已确认 | 掌握级别=unverified | 用户证据=亲手补充超时状态关键断言 | 最高提示级别=接口定位 | 学习债务=等待函数实现和相邻边界验收 | 复测日期=待定`。

### 2026-09-11 - 采集等待超时：本步接管收口

- 行为：用户明确要求 AI 完成本步后，新增 `V4l2WaitStatus`、`V4l2WaitResult` 和 `wait_v4l2_capture()`；借用设备 fd，通过 `poll`（注释：等待文件描述符事件）监听 `POLLIN`（注释：有数据可读）。返回 0 时报告 `Timeout`，不调用 DQBUF、不关闭 fd、不解除映射。
- 生产接线：`system_v4l2_syscalls()` 已绑定真实 `poll`。专用 reviewer 因环境缺少其固定模型未启动，改由通用只读复审；复审发现正返回未检查 `revents` 的 MEDIUM 风险。
- 审查修复：新增 `POLLERR` 异常事件测试并实际 RED（旧实现错误返回 `Ready` 且无错误）；随后要求只有 `POLLIN` 且无 `POLLERR/POLLHUP/POLLNVAL` 才返回 `Ready`，其他正返回事件报告结构化 `Error`，仍不释放借用资源。
- 验证：沿用上一轮已记录的缺接口编译 RED；首次超时目标 GREEN 1/1。审查修复后一次运行 `./build-ninja/tests/camcore_unit_test '--gtest_filter=V4l2CaptureTest.Wait*'`，2/2 通过；增量构建成功。未跑全量 CTest、覆盖率或真实硬件验证。
- 掌握记录：`主题=poll 超时与异常事件分流 | 工程状态=目标测试通过 | 掌握级别=M0/mastery=unverified（本步接管） | 用户证据=正确区分 poll 与 ioctl，并说明应用处理完缓冲区后用 QBUF 归还驱动；核心实现由 AI 完成 | 最高提示级别=本步接管 | 学习债务=独立解释 poll 返回值与 revents 的区别，并完成 Ready 或 poll=-1 相邻变体 | 复测日期=待定`。
- 下一项：本步结束后恢复学习模式。继续 Day 1 时一次只选一个相邻行为；优先完成 `poll=-1` 错误传播或 `Ready` 事件验收，再进入停止通知与完整采集生命周期。

### 2026-09-11 - POLLIN Ready 就绪路径验收

- 行为：新增 `V4l2CaptureTest.WaitReadyDoesNotDequeueOrReleaseResources`；fake `poll` 返回 1 且 `revents=POLLIN` 时，等待结果为 `Ready`、无错误，仅调用一次 `poll`，不调用 ioctl、不关闭 fd、不解除映射。
- 测试性质：生产 `Ready` 分支在本步前已经存在，因此新增测试直接 GREEN；未伪造或声称 RED，未修改生产实现。
- 必要验证：增量构建 `cmake --build build-ninja --target camcore_unit_test -j2` 成功；仅运行新增目标 `./build-ninja/tests/camcore_unit_test --gtest_filter=V4l2CaptureTest.WaitReadyDoesNotDequeueOrReleaseResources`，1/1 通过；未运行相邻测试或全量 CTest。
- 掌握记录：`主题=POLLIN Ready 与 DQBUF 边界 | 工程状态=目标测试通过 | 掌握级别=M0/mastery=unverified（本步直接完成） | 用户证据=预测 Ready、无错误及资源不释放，但最初将 ioctl 次数预测为 1；经解释确认等待就绪不等于已经 DQBUF | 最高提示级别=本步直接完成 | 学习债务=独立解释 poll 返回值与 revents 的区别，并完成 poll=-1 错误传播变体 | 复测日期=待定`。
- 下一项：恢复学习模式，只处理 `poll=-1` 错误传播；不提前进入停止通知或完整采集生命周期。

### 2026-09-11 - poll 失败错误传播验收

- 行为：新增 `V4l2CaptureTest.WaitPollFailurePreservesErrnoWithoutReleasingResources`；fake `poll` 返回 `-1/EIO` 时，等待结果为 `Error`，错误对象保留原始 `EIO`，仅调用一次 `poll`，不调用 ioctl、不关闭 fd、不解除映射。
- 用户尝试与收口：用户先纠正预测为 `Error` 且由外层 owner 关闭 fd，并亲手写入“错误对象存在”的关键断言；初稿的测试名为空、fake 字段名错误且缺少被测调用，由 AI 修正并补齐必要资源断言。
- 测试性质：生产错误分支在本步前已经存在，因此新增测试直接 GREEN；未伪造或声称 RED，未修改生产实现。
- 必要验证：增量构建 `cmake --build build-ninja --target camcore_unit_test -j2` 成功；仅运行新增目标 `./build-ninja/tests/camcore_unit_test --gtest_filter=V4l2CaptureTest.WaitPollFailurePreservesErrnoWithoutReleasingResources`，1/1 通过；未运行相邻测试或全量 CTest。
- 掌握记录：`主题=poll=-1 错误传播与借用 fd | 工程状态=目标测试通过 | 掌握级别=M1 | 用户证据=纠正后能说明返回 Error、fd 由外层 owner 关闭，并亲手补错误存在断言 | 最高提示级别=AI 修正测试骨架并收口 | 学习债务=独立解释 poll 返回值与 revents 的区别，并在至多一级提示下完成未见过的等待边界变体以达到 M2 | 复测日期=待定`。
- 下一项：先做等待行为的学习迁移验收；通过后再进入固定模式与完整采集初始化。

### 2026-09-11 - poll 组合事件迁移验证

- 变体：用户将既有异常事件测试改为 `revents=POLLIN|POLLERR`，并说明虽然存在可读数据，但设备错误时数据可能无效，因此错误事件必须优先且不得继续取帧。
- 必要验证：增量构建 `cmake --build build-ninja --target camcore_unit_test -j2` 成功；仅运行 `./build-ninja/tests/camcore_unit_test --gtest_filter=V4l2CaptureTest.WaitRejectsPollErrorEventWithoutReleasingResources`，1/1 通过；未运行其他测试。
- 证据边界：测试仍证明结果为 `Error`、不调用 ioctl、不关闭 fd、不解除映射。用户首次把事件写成 `POLLERR|POLLERR`，经指出后修正；且 AI 事先给过完整单行改法，因此不能作为“不依赖完整答案”的 M2 证据。
- 掌握记录：`主题=poll 返回值与 revents 错误优先级 | 工程状态=组合事件目标测试通过 | 掌握级别=M1 | 用户证据=能解释 POLLIN 与 POLLERR 同时出现时错误优先 | 最高提示级别=完整单行答案及一次纠错 | 学习债务=在没有完整答案时独立处理一个未见过的等待边界，达到 M2 | 复测日期=待定`。
- 下一项：等待行为工程收口完成；学习债务保留。后续可进入不依赖该债务的固定模式配置小行为。

### 2026-09-11 - 固定格式配置编译 RED

- 合同：新增固定格式设置行为，借用相机 fd，通过 `VIDIOC_S_FMT` 请求 `MJPG 1280x720`，成功后返回驱动在 `v4l2_format` 中回填的实际宽、高和像素格式；本函数不关闭 fd。
- 测试支撑：fake 新增 `set_format_requested/set_format_response`，记录传给驱动的格式并模拟原地回填。成功测试故意请求 `1280x720 MJPG`、回填 `640x480 YUYV`，用于区分请求值与驱动实际值。
- 用户证据：用户说明应采用驱动回填值，否则调用方按不匹配格式解释帧数据可能造成画面异常；用户不知道如何写 optional 结果断言并要求 AI 接管，AI 补充“无错误、格式存在、width=640”三个最小断言。
- RED：仅运行 `cmake --build build-ninja --target camcore_unit_test -j2` 一次，退出 1；编译精确报告 `V4l2CaptureFormat` 类型和 `set_v4l2_capture_format()` 接口不存在。未运行测试二进制、相邻测试或全量 CTest。
- 掌握记录：`主题=VIDIOC_S_FMT 请求值与驱动回填值 | 工程状态=有效编译 RED | 掌握级别=M1 | 用户证据=能解释必须使用驱动实际接受值 | 最高提示级别=测试断言本步接管 | 学习债务=亲手完成生产接口或相邻字段断言，并解释借用 fd 的失败清理 | 复测日期=待定`。
- 用户接口尝试：在 `src/v4l2_capture.hpp` 定义 `V4l2CaptureFormat`、`V4l2CaptureFormatResult` 和 `set_v4l2_capture_format()` 声明；输入、输出和借用 syscall 表的形状正确。
- RED 推进：只再次运行同一增量构建一次，测试与生产对象均编译成功，最终链接因 `set_v4l2_capture_format()` 尚无定义而退出 1；说明类型/声明问题已解除，当前唯一目标缺口是生产实现。未运行测试二进制。
- 下一项：由用户在 `src/v4l2_capture.cpp` 提交首次最小实现；同时将字段名 `pixelformat` 调整为与项目现有 C++ 命名一致的 `pixel_format`。AI 在用户首次实现前不修改该生产范围。

### 2026-09-11 - 固定格式配置成功路径 GREEN

- 实现：用户明确要求 AI 直接完成本步；在 `src/v4l2_capture.cpp` 新增 `set_v4l2_capture_format()`，设置单平面采集类型、请求宽高、像素格式和 `V4L2_FIELD_ANY`，调用 `VIDIOC_S_FMT`，成功返回驱动回填的实际宽、高和像素格式。
- 错误与资源：ioctl 失败时立即保存原始 errno，返回 `capture_format_set_failed` 且不返回格式；函数只借用 fd，不关闭设备。头文件字段统一为项目现有命名 `pixel_format`，参数名明确为 `requested_format`。
- 必要验证：增量构建 `cmake --build build-ninja --target camcore_unit_test -j2` 成功；仅运行 `./build-ninja/tests/camcore_unit_test --gtest_filter=V4l2CaptureTest.SetFormatReturnsDriverAcceptedValues`，1/1 通过；未运行相邻测试或全量 CTest。
- 复审：实现本身无 CRITICAL/HIGH 问题。MEDIUM 测试缺口为成功返回的 height/pixel_format 尚未直接断言，以及 `VIDIOC_S_FMT` 失败时 errno/空格式/借用 fd 尚无测试；LOW 缺口为请求的 `V4L2_FIELD_ANY` 未直接断言。本步不为补字段重复运行测试，留到下一相关小行为集中验证。
- 掌握记录：`主题=VIDIOC_S_FMT 成功路径 | 工程状态=目标 GREEN | 掌握级别=M1（生产实现 mastery=unverified） | 用户证据=能解释必须采用驱动回填值，接口结构由用户完成，函数体由 AI 接管 | 最高提示级别=本步直接完成 | 学习债务=阅读函数并解释请求结构、驱动回填、errno 保存和借用 fd；独立完成相邻失败测试 | 复测日期=待定`。
- 下一项：恢复学习模式，先收口格式设置失败路径和复审指出的必要字段断言，再把固定格式函数接入完整采集初始化。

### 2026-09-11 - 固定格式配置失败路径验收

- 行为：新增 `V4l2CaptureTest.SetFormatPreservesFailureWithoutClosingBorrowedFd`；fake 让 `VIDIOC_S_FMT`（注释：设置并确认采集格式）返回 `-1/EIO`，验证返回错误、保留原始 `EIO`、不返回未经驱动确认的格式，并且只借用 fd、不在辅助函数内关闭。
- 用户证据：用户说明设置失败后不能继续使用请求格式，并亲手补入 `result.error->error_number == EIO` 关键断言；输入请求仍为 `MJPG 1280x720`，失败输出没有有效格式。
- 测试性质：生产失败分支此前已经存在，本用例直接 GREEN，不伪造 RED。增量构建成功；仅运行 `./build-ninja/tests/camcore_unit_test --gtest_filter=V4l2CaptureTest.SetFormatPreservesFailureWithoutClosingBorrowedFd`，1/1 通过；未运行相邻测试、全量 CTest 或硬件验证。
- 掌握记录：`主题=VIDIOC_S_FMT 失败错误传播 | 工程状态=目标测试通过 | 掌握级别=M1 | 用户证据=能判断失败后请求值不能作为实际格式，并补原始 EIO 断言 | 最高提示级别=AI 提供测试骨架与断言目标 | 学习债务=独立说明 fd owner、失败清理和测试证明范围，并完成未见过的格式相邻变体以达到 M2 | 复测日期=待定`。
- 下一项：先完成格式行为的迁移验收；之后把格式设置接入完整采集初始化，集中覆盖请求缓冲区数量为 0 或初始化中途失败的逆序清理。

### 2026-09-11 - 固定格式驱动回填字段迁移验证

- 用户修改：在既有成功用例中补齐驱动回填的 `height=480`、`pixel_format=YUYV`，以及请求字段 `V4L2_FIELD_ANY` 的断言；与原有 `width=640` 一起证明返回的是驱动确认值，而非请求的 `MJPG 1280x720`。
- 必要验证：增量构建成功；仅运行 `V4l2CaptureTest.SetFormatReturnsDriverAcceptedValues`，1/1 通过。未重复运行失败用例或全量 CTest。
- 掌握边界：三条断言由 AI 事先给出完整写法，因此保留 `M1`，不记为独立 M2 证据。下一行为直接采用“驱动成功但回填模式不符合固定 MVP 要求时，初始化必须在 REQBUFS 前拒绝”的新变体完成迁移并推进工程。

### 2026-09-11 - 初始化格式不匹配 RED

- 合同：完整采集初始化应先打开设备并执行 `VIDIOC_S_FMT`（注释：设置并确认采集格式）；若驱动成功但回填模式不是请求的固定 `MJPG 1280x720`，必须立即返回 `capture_format_mismatch`，不得调用 `VIDIOC_REQBUFS`（注释：向驱动申请一组采集缓冲区）或建立映射/视频流。
- 测试：新增 `V4l2CaptureTest.InitializeRejectsDriverChangedFormatBeforeRequestingBuffers`，fake 回填 `YUYV 640x480`，并验证无 session、无 `mmap`/`munmap`、最终关闭 fd 一次；调用序列关键断言待用户补齐。
- RED 证据：一次运行 `cmake --build build-ninja --target camcore_unit_test -j2` 退出 1，编译精确报告生产接口 `initialize_v4l2_capture` 尚不存在；未运行测试二进制、相邻测试或全量 CTest。
- 下一项：用户补齐 `ioctl_requests.size()==1` 与首个请求为 `VIDIOC_S_FMT` 的关键断言后，再实现最小初始化入口；本入口只覆盖格式匹配检查，不提前实现完整 MMAP 生命周期。

### 2026-09-11 - 固定格式配置阶段 GREEN

- 实现：用户给出调用序列关键断言后明确要求 AI 补充本步；新增 `configure_v4l2_capture_device()`，依次 open、调用 `VIDIOC_S_FMT` 并精确比较宽、高和像素格式。成功时将 `UniqueFd` 移入 `V4l2ConfiguredCaptureDevice`，失败时局部 owner 析构关闭 fd。
- 命名边界：没有沿用临时测试名 `initialize_v4l2_capture()`，因为当前对象尚未申请、映射、入队或启动视频流，不能冒充完整初始化 session；最终接口和测试改为 configuration/device 语义。
- 失败行为：驱动回填 `YUYV 640x480` 时返回 `capture_format_mismatch`，不返回 configured device；测试证明配置阶段仅发生一次 `VIDIOC_S_FMT`，无 `mmap`、`munmap`，并 close 一次。
- 必要验证：增量构建成功；当时仅运行 `./build-ninja/tests/camcore_unit_test --gtest_filter=V4l2CaptureTest.ConfigureRejectsDriverChangedFormatBeforeRequestingBuffers`，1/1 通过；审查后仅把测试名改准为 `ConfigureRejectsDriverChangedFormatAndClosesDevice`，未因纯重命名重复运行测试，也未运行全量 CTest、覆盖率或硬件验证。
- RED 证据边界：此前编译 RED 使用临时符号 `initialize_v4l2_capture`；落地时为准确表达阶段语义改成 `configure_v4l2_capture_device`，未为最终符号另跑一次 RED，因此不声称最终接口拥有独立编译 RED。
- 掌握记录：`主题=配置阶段格式不匹配与 fd 回滚 | 工程状态=目标 GREEN | 掌握级别=M1/mastery=unverified（本步接管） | 用户证据=能解释格式不匹配后缓冲区布局可能不适用，并补调用次数/请求号断言 | 最高提示级别=本步接管 | 学习债务=独立解释配置成功时 fd 所有权转移，并完成缓冲区数量为 0 的相邻失败变体 | 复测日期=待定`。
- 复审：无 CRITICAL/HIGH 问题；MEDIUM 证据边界是配置辅助函数本身没有申请缓冲区的职责，因此当前用例不能替代未来完整初始化层的 `S_FMT -> REQBUFS` 顺序验证。
- 下一项：恢复学习模式，把 configured device 接入缓冲区申请；先覆盖驱动实际返回 count=0 时不查询、不映射、不启动流并关闭 fd 一次。

### 2026-09-12 - 三天 MVP Day 1 实现与主机验证收口

- 交付模式：用户明确要求直接完成 Day 1 剩余实现。完成固定 `MJPG 1280x720` 初始化、REQBUFS/QUERYBUF/MMAP/QBUF/STREAMON、move-only session、单帧 DQBUF/复制/归还、JSON 命令、eventfd 停止和 STREAMOFF/munmap/close 逆序清理；未扩展 Day 2 队列或媒体管线。
- 错误策略：超时和空帧可重试；索引越界或 QBUF 失败会停止 session；`V4L2_BUF_FLAG_ERROR` 帧先归还再拒绝输出；STREAMOFF、munmap 和 close 的首个清理错误可返回，同时继续释放后续资源。SIGINT/SIGTERM 安装期间阻塞信号，handler 保留 `errno`，`poll` 遇到 EINTR 后重试并读取停止 eventfd。
- 必要 TDD：EINTR 停止场景先 0/1 RED 后 1/1 GREEN；损坏帧及 munmap/close 诊断一次运行 0/3 RED，最小实现后 3/3 GREEN。最终 capture 生命周期 17/17 通过；没有为近似路径继续堆测试。
- 集中验证：`ctest --test-dir build-ninja --output-on-failure` 为 204/204；`ASAN_OPTIONS=detect_leaks=0 ctest --test-dir build-asan-day1 --output-on-failure` 为 204/204。关闭 LeakSanitizer 是既有沙箱 ptrace 限制，AddressSanitizer/UndefinedBehaviorSanitizer 保持启用。
- 覆盖率：清理旧 gcda 后，coverage 构建 CTest 204/204；仅统计仓库自有 `src/*.cpp`，行覆盖率 84.7%（1806/2133），函数覆盖率 95.5%（189/198）；`v4l2_capture.cpp` 行覆盖率 81.0%。未采集 branch coverage。
- 审查：最终只读复审未发现 CRITICAL/HIGH/MEDIUM 遗留问题；早先发现的信号窗口、清理诊断丢失和损坏帧误输出均已修复并复核。
- HIL 阻塞：`ping -c 2 -W 2 10.42.0.2` 为 2/2、0% 丢包；`ssh -o BatchMode=yes -o ConnectTimeout=5 ubuntu@10.42.0.2 true` 返回 255 和 `Permission denied (publickey,password)`。因此当前 `capture-one` 的板端单帧、ffprobe 和实机停止仍未验收，旧外部工具证据不替代本次结果。
- 证据：[20260912 capture closeout](../evidence/day1/20260912-capture-closeout/summary.md)。工程状态为“主机完成、HIL 待验收”；掌握状态为 `M1/mastery=unverified`，学习债务是用户独立说明完整数据流/owner/失败清理/停止顺序，并完成一个未见变体达到 M2。
