# CamCore 开发路线与验收指南

**目标**　在 Orange Pi 上只打开一次摄像头，同一组输出参数只编码一次。录像保留真实时间，播放器可以随时接入、断开、重连。慢客户端不会拖停录像，最后一位观众离开时按实际需求释放摄像头。

**从哪里开始**　先做 [1.1 录像时间轴](#11-录像时间轴)。第一项工作只需三张合成图片，主机即可复现。板端可以同时确认编码器是否可用。每次开工先查[最新进度与证据](sprint-progress.md)，按下表的编号找到当前任务。阶段没有固定天数。

| 顺序 | 交付结果 | 判断完成的关键证据 |
| --- | --- | --- |
| [1 录像正确性](#1-录像正确性) | 保留真实帧间隔，停止和失败有明确结果 | 不等间隔样片、板端短录像、停止与超时结果 |
| [2 单次编码分流](#2-单次编码分流) | 录像和直播支路可以独立消费 | 模拟慢播时 MP4 帧数与时间轴不变 |
| [3 常驻直播](#3-常驻直播) | 同一进程支持重连和按需采集 | 断开重连录像连续，无人观看时按模式决定是否停采 |
| [4 板端性能](#4-板端性能) | 按设备能力选择编码路径，减少数据复制 | 同一输入、同一负载的板端对照数据 |
| [5 设备与多客户端](#5-设备与多客户端) | 换设备不改代码，多个播放器共享同一条流 | 两台设备分别通过，两个客户端互不影响 |
| [6 可靠性与发布](#6-可靠性与发布) | 断流恢复、访问控制、可重复构建和长时间运行 | 拔插、异常、鉴权、离线构建及分段长测记录 |

## 起点与目标架构

本地基线为 `2026-12-06-restart` 分支的 `2a18e51`。[命令入口](../src/cli/main.cpp) 已提供 `doctor`、`probe`、`capture-one` 和 `record-h264`。录像固定为 MJPG（注释：逐帧压缩的 JPEG 图像）1280×720，使用 `x264enc` 软件编码。`--frames` 统计成功送入 `appsrc` 的帧数，成片帧数还要独立核对。

板端曾在 `~/CamCore/projects/day3-rtsp` 演示单客户端 RTSP（注释：实时流协议）。本地基线没有这份服务源码。接入前先核对板端提交、未提交改动、依赖和断开行为。文中的 `serve-rtsp` 和 `record-rtsp` 是目标接口，当前可用命令见[运行手册](guides/local-runbook.md)。

**下图是目标结构。** 由 V4L2（注释：Linux 视频采集接口）取得图像。初期先走 MJPG 软件编码路径，分开验证录像和直播。

```text
摄像头 → V4L2 → 帧池 → 有界帧队列 → appsrc
  ↓
按输入格式选择一条路径
  ├─ MJPG 或原始图像 → 按需解码、转换 → H.264 编码
  └─ 摄像头原生 H.264 → 校验码流并直接传递
  ↓
h264parse → tee
             ├─ 录像队列 → mp4mux → 临时文件 → 正式 MP4
             └─ 直播队列 → appsink → 有界交接 → RTSP appsrc → rtph264pay → 播放器
```

采集会话拥有设备和驱动映射。生产者把图像复制到独占的 `FrameLease`（帧池槽位租约），归还驱动缓冲区后才发布租约。消费者当前会再复制一次，提交后归还租约。分流点位于编码之后，直播端拿到的是编码数据。具体归属见[采集资源说明](reference/unique-fd.md#采集资源的归属)。

## 1 录像正确性

### 1.1 录像时间轴

**第一项改动只验证写入器能否保留采集间隔。** 复用[现有三帧测试](../tests/media/gstreamer_h264_writer_test.cpp)的 JPEG 生成和文件收尾逻辑。从 `WritesThreeJpegFramesIntoFinalizedMp4` 进入，沿 [FrameMetadata](../src/frame/frame_pool.hpp) → [write_h264_mp4](../src/media/gstreamer_h264_writer.cpp) → MP4 文件跟踪一帧。

| 样本 | 第 1 帧 | 第 2 帧 | 第 3 帧 |
| --- | ---: | ---: | ---: |
| 临时实验输入，相对时间（毫秒） | 0 | 66.667 | 200.000 |
| 旧写入器的成片读数（毫秒） | 0 | 33.333 | 66.667 |
| 修复后预期的相对显示时间（毫秒） | 0 | 66.667 | 200.000 |

1. 让测试观察实际成片的 PTS（注释：显示时间戳）。先确认旧实现会把 200 毫秒压缩到约 66.667 毫秒。保留原有的推送计数和槽位归还检查，另做完整解码。
2. 录像以首个有效输入帧为时间原点，使用采集时间差，保留中间丢帧形成的间隔。同步检查每帧时长和封装时间基，明确末帧时长的估算规则。
3. 用首帧时间非零的相邻样本复验。重复、倒退或来源未知的时间戳要有明确处理策略，记录回退次数，避免时间倒退或无符号下溢。

**验收**　逐帧比较相对 PTS，允许封装时间基的舍入误差。第三帧应在约 200 毫秒处显示。文件总时长还包含最后一帧的显示时间，不能直接拿 200 毫秒作为总时长。旧三帧测试只验证文件生成，原样运行无法复现这个时间差。

### 1.2 帧率与时间来源

在 [采集配置](../src/capture/v4l2_capture.cpp) 中先确定图像格式。用 `VIDIOC_G_PARM`（注释：读取驱动采集参数）检查帧间隔能力，支持时再用 `VIDIOC_S_PARM`（注释：向驱动请求采集帧间隔）设置目标值，并核对回填结果。驱动不支持设置时仍要报告实际可知的信息。

[采集生产者](../src/capture/capture_producer.cpp) 目前传递了时间值，未把时间戳类型带进帧元数据。保留来源标志，优先使用驱动单调时间。必要时采用取帧时的本机单调时钟，并标明估算来源。将协商结果传给媒体管线，分开记录请求帧率、协商帧率、实测采集帧率和成片帧数。

**验收**　此阶段先给测试配置提供帧率入口，阶段 5 再统一命令行参数。在板端分别测试每秒 15 帧和 30 帧的可用模式，先录 3 帧和 30 帧验证可解码，再测 120 帧。用帧序号定位实际写入的首末帧，比较这两帧的采集时间差与成片 PTS 差，另记丢帧。历史上设置每秒 30 帧后，采集 120 帧仍耗时 9.76 秒，见[排查记录](learn_log/2026-09-09_day1_frame_rate_mismatch.md)。

参考 [Linux 采集参数](https://docs.kernel.org/userspace-api/media/v4l/vidioc-g-parm.html) 和[驱动时间戳标志](https://docs.kernel.org/userspace-api/media/v4l/buffer.html)。

### 1.3 停止、清理与无帧超时

读 [录像命令](../src/cli/h264_record_command.cpp) 的 `record_h264_report_impl`。当用户在首帧前停止时，`gstreamer_no_frames` 占据了主错误，清理错误无法提升。随后主错误被清空，报告可能一边写着 `stopped`，一边带有 `cleanup_error`。先识别可以豁免的空录像，再合并其余错误。

| 输入场景 | 期望的命令结果 | 还要检查 |
| --- | --- | --- |
| 达到请求帧数，写入和清理均成功 | `completed`，退出码 0 | 输出可完整解码，不覆盖已有文件 |
| 首帧前主动停止，清理成功 | `stopped`，退出码 7 | 不发布空 MP4 |
| 已写入部分帧后主动停止，收尾成功 | `stopped`，退出码 7 | 保留可解码的部分录像 |
| 首帧前停止且清理失败 | `error`，按当前通用错误映射退出码 5 | 清理失败可定位，不能误报正常停止 |
| 编码失败且清理也失败 | `error` | 同时保留主错误和清理错误 |
| 设备持续无有效帧 | 在配置的时限内退出并报告超时 | 区分首帧等待和运行中停帧，显式停止可唤醒等待 |

单次等待超时可以继续重试，同时应追踪距离上次有效帧的总时长。对[生产者](../src/capture/capture_producer.cpp)和写入器一起验证。正常停止时唤醒等待者、停止采集输入、排空应保留的录像数据，发送 EOS（注释：媒体流结束信号），确认封装完成后再发布文件。工作线程退出后才能销毁队列。对照[板端检查清单](../evidence/day2/20260913-host-media-smoke/target-hil.txt)验证中断与终止信号，并检查摄像头能否再次打开。

### 1.4 局部整理

- 合并[单帧命令](../src/cli/v4l2_capture_command.cpp)与录像命令的信号注册和错误序列化。`eventfd`（注释：用内核事件计数器唤醒采集线程）允许累加通知。检查重复停止的行为和失败返回值，保留队列关闭的备用退出路径。
- 在 [FrameLease::copy_from](../src/frame/frame_pool.cpp) 中利用独占写入条件缩小锁范围。锁仍保护槽位借出与归还。先核对[帧池测试](../tests/frame/frame_pool_test.cpp)和[队列测试](../tests/frame/bounded_frame_queue_test.cpp)，本阶段保留两次图像复制。
- 逐步提取共用采集配置。仅对“成功值或失败二选一”的接口引入符合 C++17 的 `Result`。命令层仍要同时表达主错误和清理错误。统一通过 `gst_init_check` 报告初始化失败，保留诊断信息。

## 2 单次编码分流

沿[分流教程](guides/tee-record-rtsp.md)先做不依赖摄像头的实验。第一个版本只在 [build_pipeline](../src/media/gstreamer_h264_writer.cpp) 中接入 `tee` 与两条队列。保留 `record-h264` 的入口和文件发布规则，直播端先用计数器代替网络。

| 分支 | 数据和拥堵策略 | 验收场景 |
| --- | --- | --- |
| 公共管线 | `h264parse` 后按 AU（注释：对应一幅编码画面的访问单元）分流，同一组参数只编码一次 | 三帧输入，两路都能观察到三帧，录像能解码 |
| 录像 | 独立有界队列，正常排空。磁盘长期阻塞时明确报告失败，避免无限堆积 | 无观众也能启动、结束、发布文件 |
| 直播 | 独立有界队列，优先保留新鲜画面。交接处不能同步等待网络 | 用教程的 90 帧样本模拟慢播，直播允许少收，录像仍实读 90 帧 |

丢掉 H.264 参考帧后，后续预测帧可能无法解码。直播分支需检测断档，等待能独立解码的 IDR（注释：即时解码刷新帧），同时提供解码参数。直播重新计时只能改动直播缓冲区的独立头部，避免影响录像。参考 [GStreamer 分流器](https://gstreamer.freedesktop.org/documentation/coreelements/tee.html)和 [H.264 打包器](https://gstreamer.freedesktop.org/documentation/rtp/rtph264pay.html)。

## 3 常驻直播

先比对板端 `gstreamer_rtsp_server.cpp`、`gstreamer_rtsp_runtime.cpp` 和本地 [CMake 配置](../CMakeLists.txt)。核实是否存在断开即退出、限制单会话、无人时仍拷贝等行为。将共享的编码数据接到 RTSP，避免板端的旧管线重复编码。

**先验证一个播放器的完整生命周期。** 服务负责监听，采集会话管理摄像头，播放器只持有本次直播会话。准备媒体时允许获取首帧。把采集时间映射到新媒体管线的运行时间，旧连接的迟到回调不能关闭新连接。参考 [GStreamer 实时输入](https://gstreamer.freedesktop.org/documentation/application-development/advanced/pipeline-manipulation.html)。

| 当前需求 | 摄像头与编码器 | 客户端离开后 |
| --- | --- | --- |
| 仅直播，无人观看 | 保持监听，空闲宽限期后停采、停编 | 新需求到来时恢复，等待中的停采任务应取消 |
| 仅直播，有人观看 | 一条采集与编码管线 | 最后一份直播需求消失才开始计时 |
| 录像中，无论有无观众 | 从开始录像起保持采集 | 仅释放直播资源，录像持续到主动停止或目标达到 |

**板端验收顺序**

1. 无人启动纯直播，确认监听进程仍在，采集计数和图像复制计数在空闲期后停止增长。
2. 用同一个地址接入、正常关闭、强制断开再重连，分别验证 TCP（可靠传输）与 UDP（数据报传输）。服务进程不重启，新会话从可解码画面开始。
3. 联合模式下先录像，再接入、慢播、断开、重连。核对一份 MP4 覆盖全过程，录像时间线未因重连清零。停止后验证设备可重新打开。

## 4 板端性能

**探测现在就能做，替换后端放在录播稳定之后。** 在开发板上先记录插件和输入模式，再用真实相机短片确认格式协商、编码、解码。参考 [doctor 入口](../src/doctor/doctor.cpp)、[GStreamer 探针](../src/doctor/gstreamer_probe.cpp)和 [MPP 探针](../src/doctor/mpp_probe.cpp)。缺外部测试素材时沿用 [unknown 状态](reference/doctor_contract.md)，报告缺少的条件。

| 输入和目标 | 建议路径 | 验证重点 |
| --- | --- | --- |
| 摄像头原生 H.264，参数满足需求 | 解析后直接分流 | 关键帧、解码参数和 MP4 封装 |
| MJPG，只需要 JPEG 直播 | 支持时直接打包 JPEG | 播放器兼容性、带宽。此路径不产生 H.264 |
| MJPG 或原始画面，需要 H.264 | 按需解码和转换，试用 Rockchip MPP（媒体处理平台）的 `mpph264enc` 或 `v4l2h264enc` | 实际输入格式、内存类型、码率单位、成片解码 |
| 自动选择模式下硬编不可用 | 回退到 `x264enc` 并报告原因 | 指定某个后端时，失败要明确告知调用者 |

历史 Astra Pro 枚举只见 MJPG 和 YUYV（注释：一种未压缩的像素排列格式）。优先验证这台相机的 MJPG 转 H.264 路径。下一步单独对比两项优化，每次只改变一个变量。

- **减少第二次复制**。用 [gst_buffer_new_wrapped_full](https://gstreamer.freedesktop.org/documentation/gstreamer/gstbuffer.html) 让媒体缓冲区持有租约，最后一个内存引用释放时归还槽位。保留驱动到帧池的第一次复制。现有池仅 4 槽，应用队列与 `appsrc` 各能排 3 帧，需测量同时持有的租约峰值。检查推送失败、停机和断流后的槽位是否全部归还。
- **改进反压等待**。现有 10 毫秒轮询只在容量不足时发生。测量等待开销后，再用 [appsrc 回调](https://gstreamer.freedesktop.org/documentation/applib/gstappsrc.html)和条件变量唤醒写入线程。保留容量复查、关闭取消、总线错误与超时处理。

**验收**　同一设备、分辨率、光照、码率、播放器缓存和网络下，比较纯采集、单独录像、录播并行。记录处理器占用、常驻内存、温度、实际帧率、端到端延迟、池与队列丢帧。若复制次数减少却导致池耗尽或延迟上升，保留旧路径并分析租约持有时长。

## 5 设备与多客户端

- **换摄像头**。将固定参数顺序改为选项解析，共用采集配置。现有 `--device` 保持兼容，新增分辨率、格式、帧率、码率、编码器、端口和挂载点。按设备实际能力校验，`doctor` 解除对 Astra Pro 的固定匹配。核对[设备身份排查笔记](learn_log/后续需要了解的知识点.md)，避免混用图像节点与元数据节点。
- **共享直播**。同一输出使用 [RTSP 共享媒体](https://gstreamer.freedesktop.org/documentation/gst-rtsp-server/rtsp-media-factory.html)。分别处理媒体、会话、连接和超时。共享开关本身无法完成需求计数和故障隔离。一个客户端退出不能让其他客户端丢失公共管线。
- **验收**。换一台支持不同模式的摄像头，使用同一可执行文件完成探测与录像。两名观众错时加入，让其中一名慢播、退出、重连，另一名持续看到画面。检查采集、编码实例数与录像完整性。

## 6 可靠性与发布

| 工作 | 可复查的结果 |
| --- | --- |
| 设备掉线 | 拔出后释放失效资源，直播服务有上限地退避重试，按身份确认重插设备。恢复后从关键帧重新出画。中断的录像单独报告并验证能否收尾 |
| 鉴权 | 用 `GstRTSPAuth` 验证合法、错误和缺失凭据。日志与验收记录不包含口令 |
| 异常收尾 | 模拟磁盘写失败、编码器停滞、总线错误、结束超时和停止通知失败。线程能退出，临时文件有明确去向，已有目标文件未被覆盖 |
| 构建与发布 | 优先 `find_package`，支持预置依赖和显式离线配置。GoogleTest 只在测试构建引入。GitHub Actions 分别执行普通构建、CTest、地址与未定义行为检查。发布前由项目所有者选择 LICENSE |
| 稳定性 | 建议按 4、24、72 小时逐段验证。记录初末及周期内存、温度、线程和打开文件数、丢帧、重连与解码结果。排除持续增长和卡死后再延长测试 |

离线构建和持续集成可与阶段 1 并行。每项验收都写明代码版本、设备、负载、持续时间与未覆盖的场景。在[进度页](sprint-progress.md)添加证据链接，避免把计划时长写成实测成绩。

## 验证命令

### 主机检查三帧样片

从项目根目录运行，先按[构建说明](README.md#构建与测试)编译。下面的测试名来自当前分支。原样执行得到均匀时间间隔的基线，在阶段 1.1 更换测试输入并重新编译后，用相同方法再读时间。若另建了测试用例，相应调整筛选名称和样片保留逻辑。

```bash
sample_dir=$(mktemp -d "$PWD/build-ninja/pts-XXXXXX")
TMPDIR="$sample_dir" CAMCORE_KEEP_MEDIA_ARTIFACT=1 \
  ctest --test-dir build-ninja -V --no-tests=error \
  -R '^GstreamerH264WriterTest\.WritesThreeJpegFramesIntoFinalizedMp4$'
```

测试成功后，在同一终端执行。下面兼容 Linux 的 FFmpeg 工具和本机 Windows 子系统中的 `ffprobe.exe`、`ffmpeg.exe`。

```bash
clip=$(find "$sample_dir" -name '*.mp4' -print -quit)
if command -v ffprobe >/dev/null && command -v ffmpeg >/dev/null; then
  probe=ffprobe
  decode=ffmpeg
else
  probe=ffprobe.exe
  decode=ffmpeg.exe
  clip=$(wslpath -w "$clip")
fi
"$probe" -v error -select_streams v:0 -show_entries \
  packet=pts_time,duration_time:frame=pts_time:stream=time_base,nb_frames,duration \
  -of compact "$clip"
"$decode" -nostdin -v error -xerror -i "$clip" -f null -
```

按显示顺序比较各帧的 `pts_time`（秒），同时核对包的时间戳和时长。包与帧是同一段视频的两种视图，不能把两者相加来统计帧数。完整解码命令无错误且退出码为 0，说明该文件通过解码检查。板端录制和设备释放步骤见[本机与板端运行手册](guides/local-runbook.md#录一段视频)。

### 板端核对依赖

```bash
git rev-parse --short HEAD
git status --short
v4l2-ctl -d /dev/video0 --list-formats-ext
pkg-config --modversion gstreamer-1.0 gstreamer-app-1.0
pkg-config --modversion gstreamer-rtsp-server-1.0
for element in jpegparse jpegdec videoconvert h264parse mp4mux rtph264pay mpph264enc v4l2h264enc x264enc
do
  if gst-inspect-1.0 "$element" >/dev/null 2>&1; then
    echo "$element found"
  else
    echo "$element unavailable"
  fi
done
```

按实际图像节点替换 `/dev/video0`。开发包检查说明能否编译，插件检查说明能否发现对应元素。最终采用哪个后端，以同一台板上的真实编码和完整解码结果为准。
