# 用 GStreamer tee 实现 CamCore 同时录像和直播

学完这篇教程，你应该能做到三件事：画出一帧从摄像头到两路输出的路径；解释播放器变慢时哪边会丢帧；让一份 MP4 覆盖客户端接入、断开和重连的全过程。第一次练习只需 WSL 和测试图，不用连接摄像头。最后才用 Orange Pi 和 Windows 播放器验收。

## 第一课 · 亲眼看见两路的帧数不同

**先预测。** 上游按每秒 30 帧产生 90 帧，录像端能跟上，模拟播放器每 80 ms 才处理一帧。播放器前最多排 3 帧。队列满时，如果生产者必须等待，最后两路各收到多少帧？如果改成丢弃队列里最旧的一帧，哪一份输出应该仍有 90 帧？

在 **WSL 的 Ubuntu 终端**运行下面这个对照实验。两次运行只有直播队列的 `leaky` 策略不同。示例把编码器配置为低缓冲以方便观察，项目中的编码参数留到后面的开发步骤。

```bash
lab=$(mktemp -d)
echo "$lab"

for policy in no downstream; do
  gst-launch-1.0 -e -v \
    videotestsrc is-live=true num-buffers=90 ! \
    video/x-raw,format=I420,width=320,height=240,framerate=30/1 ! \
    x264enc tune=zerolatency bframes=0 key-int-max=30 ! h264parse ! \
    video/x-h264,stream-format=avc,alignment=au ! tee name=t \
    t. ! queue ! mp4mux ! filesink location="$lab/$policy.mp4" \
    t. ! queue max-size-buffers=3 max-size-bytes=0 max-size-time=0 leaky="$policy" ! \
    identity sleep-time=80000 ! fakesink name=preview sync=false async=false silent=false \
    > "$lab/$policy.log" || break

  echo "策略 $policy，模拟播放器收到的帧数"
  grep -c 'GstFakeSink:preview: last-message = chain' "$lab/$policy.log"
done
```

读命令时抓住四处：

- `tee name=t` 给分流器取名。两个 `t.` 各接它的一个输出口，上游只有一个 `x264enc`。两支路可以引用同一份已编码数据。
- 每支路自己的 `queue` 都有输出线程。普通队列满时会让上游等待；只加队列能吸收短时波动，持续慢播还需要明确的溢出策略。[tee](https://gstreamer.freedesktop.org/documentation/coreelements/tee.html) · [queue](https://gstreamer.freedesktop.org/documentation/coreelements/queue.html)
- `identity sleep-time=80000` 只在模拟播放的支路延迟 80,000 微秒。`leaky=downstream` 允许该队列丢旧数据，给最新的帧腾位置。`fakesink` 接收数据并输出日志，用它即可观察分流，还不用搭 RTSP 服务。
- `alignment=au` 表示按 H.264 访问单元（AU）交付；这里每个图像 AU 对应一幅编码画面。实验中数的是到达模拟端的缓冲区。真正播放时，丢掉参考帧还需要在关键帧处恢复，见第四课。

在**同一个 WSL 终端**验录像。这台电脑已安装 Windows 版 FFmpeg，下面用 `wslpath` 把路径交给它：

```bash
for policy in no downstream; do
  file=$(wslpath -w "$lab/$policy.mp4")
  ffprobe.exe -v error -select_streams v:0 -count_frames \
    -show_entries stream=codec_name,nb_read_frames -of default=nw=1 "$file"
  ffmpeg.exe -nostdin -v error -xerror -i "$file" -f null - && echo "完整解码通过"
done
```

本机 GStreamer 1.24.2 的一次实测如下。第二行的 **40** 会随调度变化；比较时看两份录像是否都保住了 90 帧。

| 直播队列策略 | 模拟播放器收到 | MP4 实读 | 完整解码 |
|---|---:|---:|---|
| 满时等待 | 90 | 90 | 通过 |
| 满时丢旧帧 | 40 | 90 | 通过 |

第一行中，测试图可以随上游被拖慢，最终仍送足 90 帧。真实摄像头按自己的时钟采集，应用来不及取帧时可能先在驱动或帧池丢帧。因此板端验收还要查看采集计数。

## 第二课 · 在 CamCore 的录像代码里找到接线位置

以分支 `2026-12-06-restart` 的 `2a18e51` 为阅读起点。下面是**目标结构**；联合命令要在完成实现后才可运行。

```text
/dev/video0 → V4L2 → FramePool → 有界帧队列 → appsrc（MJPEG）
  → jpegparse → jpegdec → videoconvert → I420 → x264enc → h264parse
  → video/x-h264,stream-format=avc,alignment=au → tee
      ├─ 录像 queue → mp4mux → filesink（临时文件）
      └─ 直播 queue → appsink → 会话交接 → RTSP appsrc（H.264）→ rtph264pay
```

两个 `appsrc` 的输入不同。第一个把摄像头拍到的 JPEG 送入公共编码管线；第二个把已经编码好的 H.264 送入播放器连接所对应的 RTSP 管线。`appsink` 是应用从第一条管线取出已编码数据的位置。把直播接在 `h264parse` 后面，开播放器时就能复用正在写 MP4 的那一次编码。

| 读哪里 | 跟踪什么 |
|---|---|
| [采集生产者](../../src/capture/capture_producer.cpp) | 找到 `copy_from`、归还驱动缓冲区、`try_push` 的顺序。分流发生在这些操作之后。 |
| [录像命令](../../src/cli/h264_record_command.cpp) | 在 `record_h264_report_impl` 找到采集和写入线程的启动、停止与汇合。联合模式也只能开一次摄像头。 |
| [H.264 写入器](../../src/media/gstreamer_h264_writer.cpp) | 在 `build_pipeline` 找 `h264-parser` 到 `muxer` 的连接；在 `write_h264_mp4` 找发送 EOS、等总线消息、关闭管线和 `publish_without_replace`。 |
| [录像测试](../../tests/media/gstreamer_h264_writer_test.cpp) | 从 `WritesThreeJpegFramesIntoFinalizedMp4` 学会给帧队列喂合成 JPEG。用 `FinalizesPartialQueueWhenProducerStopsEarly` 检查提前停止仍能封装文件。 |
| 板端 `~/CamCore/projects/day3-rtsp/src/` | 在 `gstreamer_rtsp_server.cpp` 找 `pay0` 和原有 `x264enc`，在 `gstreamer_rtsp_runtime.cpp` 找会话绑定的 `appsrc` 与断开处理。该实现位于板端，本地起点只有录像链路。 |

先在分支上核对板端 Day 3 的源码、测试和 CMake 差异，再按本地模块目录接入所需的 RTSP 部分。保留现有 `record-h264` 的参数和行为。现有两次 MJPEG 复制也先保留，后续做单复制实验时才能用本次结果对照。

## 第三课 · 先在 C++ 里接一条可以计数的支路

**[学习核心]** 这一轮只改管线拓扑。先写一个合成 JPEG 测试：输入三帧，记录第二支路实际收到的 AU 数，同时让录像沿用现有写入器收尾。先运行它，确认当前单路实现缺少这个输出。只检查 `appsrc` 推了三次，无法区分数据有没有到达分支。

在 `build_pipeline` 中按以下顺序实现，每完成一步都能在管线图上指出对应的连线：

1. 保留原有链路直到 `h264parse`，接一个约束 AVC/AU 的 `capsfilter`，再接 `tee`。先创建两条固定支路；每次播放器重连只更换 RTSP 会话。
2. 把原 `mp4mux → filesink` 接到录像 `queue` 后面。录像队列采用有界、满时等待的策略；`flush-on-eos=false` 让已排队的数据有机会写完。直播队列先接 `fakesink`，设 `async=false`、`sync=false`，用 pad probe 计数即可。
3. 练习显式连接一个输出口。对 `tee` 调用 `gst_element_request_pad_simple(tee, "src_%u")`，从目标 queue 取得静态 `sink` pad，用 `gst_pad_link` 连接并检查 `GST_PAD_LINK_OK`。另一路同样处理。取得的静态 pad 引用用完就归还；保存两个 request pad，拆管线时在停止流动后解除连接，逐个 `gst_element_release_request_pad` 并 `gst_object_unref`。若第二路连接失败，第一路已申请的资源也要能回收。
4. 建立分支后再切 PLAYING。原写入器会在送第一帧前等状态转换；用一个会一直等待首帧才能完成状态转换的新 sink，可能让启动卡住。合成测试要覆盖无人接入也能启动、能结束。

**过关证据**：三帧在两条支路都有计数、MP4 解码出三帧、帧池槽位全部归还。移除第二路的连接时，你新加的断言应当失败。再跑原有录像测试，确认单独录像与提前停止都能通过。

```bash
cmake --build build-ninja
ctest --test-dir build-ninja -R GstreamerH264WriterTest --output-on-failure
```

## 第四课 · 将计数端替换成真正的 RTSP 会话

**[辅助交付]** 先在编译机器上核对 `pkg-config --modversion gstreamer-rtsp-server-1.0` 和 `gst-inspect-1.0 rtph264pay`。本地起点的 CMake 只要求 GStreamer Core/App；接入服务端时补上 RTSP Server 的开发依赖、源文件和测试目标。沿用板端验证过的单客户端地址 `/live`。

**[学习核心]** 可以把本课拆成三个独立的小测试。

| 小测试 | 实现动作 | 通过条件 |
|---|---|---|
| 无人观看也录像 | 用 `appsink` 替换 `fakesink`。持续取出 sample，无会话时立即归还；设置有界容量、`sync=false`、`async=false`、`wait-on-eos=false`。回调只做短时交接，网络发送交给独立的会话处理。 | 从头到尾无人接入，录像仍正常结束，appsink 不因等取样而卡住 EOS。 |
| 录像中途加入 | 新 RTSP media 的管线只需 `appsrc name=source is-live=true format=time ! rtph264pay name=pay0 pt=96 config-interval=-1`。在 media 准备阶段绑定 appsrc，从 appsink 样本取得**完整协商 caps**（包括 AVC 的 `codec_data`），设好 caps 后从可解码的 IDR 开始送数据。准备 SDP/首帧可能早于 PLAY，要允许准备阶段取数。 | 先录几秒再连播放器，客户端从关键帧开始显示真实画面；整套进程只有公共管线里的一个编码器。 |
| 慢播、断开、重连 | 限制直播 queue、应用交接和 RTSP appsrc 的积压。接收端容量不足时放弃旧的待发数据，只影响当次会话。断开时清空该会话的引用；新连接重新等待可解码起点。 | 慢播时有直播丢弃计数；客户端退出后录像继续；同一条联合命令内再次连接成功。 |

这里有两个值得自己画时间线的细节：

- **丢了一帧后从哪里恢复？** H.264 的预测帧可能依赖已丢的数据。给编码 AU 在进入 `tee` 前标连续序号，或用经过验证的等价方法，让直播队列之后能发现断档。交接队列溢出也走同一处理：放弃过时帧，等待下一幅 IDR，并保证播放器能拿到解码参数 SPS/PPS。`config-interval=-1` 让 payloader 在 IDR 时重发可用参数。给每一层可能丢数据的队列留可观测的信号；只设一个 `leaky` 参数，播放器仍可能收到无法解码的预测帧。[H.264 parser](https://gstreamer.freedesktop.org/documentation/videoparsersbad/h264parse.html) · [RTP H.264 payloader](https://gstreamer.freedesktop.org/documentation/rtp/rtph264pay.html)
- **谁拥有这帧，时间戳用谁的？** appsink 样本跨线程使用前要持有有效引用，送入 RTSP 的 buffer 由对应的 C API 接管。新会话根据首个有效 AU 和该会话 running time 映射 PTS/DTS，保留后续帧间隔；仅在直播丢帧后也沿用该会话的时间线。需要改时间戳时，为直播创建共享编码内存的独立 buffer 头，避免改到录像分支的时间戳。客户端断开返回 `GST_FLOW_FLUSHING` 时只清理这个会话，旧回调不能释放后来重连的新会话。[GstBuffer](https://gstreamer.freedesktop.org/documentation/gstreamer/gstbuffer.html) · [GstAppSrc](https://gstreamer.freedesktop.org/documentation/applib/gstappsrc.html)

## 第五课 · 停止、封装和板端验收

**[学习核心]** 在纸上走一遍“播放器还在看，用户按下 Ctrl+C”：停止接纳新客户端，通知采集线程结束，按现有停止语义收取已接收的帧，向公共 appsrc 发送 EOS（流结束）。直播侧在关会话时仍能消费或丢弃尾部数据，录像队列则要排空。等主媒体管线收到 EOS 并成功关闭后，再沿用现有临时文件检查和原子发布。总线报错或等待超时时走失败清理；推送完毕本身不能证明 MP4 已完成。关完服务再用一次 `capture-one` 验证设备真的能重新打开。

先为联合模式补一个 [CLI 测试](../../tests/cli/doctor_cli_test.cpp)，约定一条命令只启动一组采集线程和一个编码管线。`record-rtsp --device PATH --output PATH --frames N --json` 是本教程的接口提案。若采用这个名字和顺序，**实现并编译之后**，在开发板上进入包含新 `camcore` 可执行文件的构建目录，再运行：

```bash
run=$(mktemp -d "$HOME/CamCore/runs/tee-XXXXXX") &&
./camcore record-rtsp --device /dev/video0 --output "$run/clip.mp4" --frames 1800 --json
```

选择较大的目标帧数，是为了留出接入、断开和重连的时间。先用下表的场景验收；按 Ctrl+C 的那一轮结束后，立即用 `echo $?` 记录退出码，再执行其他命令。

| 场景 | 你怎么操作 | 你要保存的证据 |
|---|---|---|
| 无人 → 接入 | 板端启动联合命令；先对镜头展示“开始”，过几秒才在 Windows 执行下方播放命令。 | 播放器能看到实时画面；最终录像中存在接入前的“开始”。 |
| 慢播 → 恢复 | 测试构建只在直播队列出口加第一课的延迟，再解除延迟。 | 直播出现过载计数；恢复后从带参数的 IDR 正常出画；确定帧数的合成用例中，MP4 仍包含全部输入帧。 |
| 断开 → 重连 | 在播放窗口按 `Q`，对镜头展示“断开期间”，再用相同 URL 打开播放器。 | 联合命令持续运行，第二次能看到直播；同一份 MP4 包含断开期间的画面。 |
| 正常到帧数 / 提前停止 | 分两次运行，一次等目标帧数，一次在播放中按 Ctrl+C。 | 分别保存命令状态、退出码、MP4 实际帧数及完整解码结果。核对提前停止时已录部分可读、服务无监听、设备能再打开。 |

Windows PowerShell 播放：

```powershell
ffplay -rtsp_transport tcp -fflags nobuffer -flags low_delay -framedrop rtsp://10.42.0.2:8554/live
```

板端验证（在刚才创建 `run` 的同一终端执行）：

```bash
ffprobe -v error -select_streams v:0 -count_frames \
  -show_entries stream=codec_name,width,height,nb_read_frames -of default=nw=1 "$run/clip.mp4"
ffmpeg -nostdin -v error -xerror -i "$run/clip.mp4" -f null - && echo "完整解码通过"
ss -ltn 'sport = :8554'
fuser -v /dev/video0
./camcore capture-one --device /dev/video0 --output "$run/reopen.jpg" --json
```

保存板端采集数、驱动序号缺口、帧池与应用队列的丢帧数、成功送入公共 appsrc 的帧数，以及直播独有的丢弃和重连次数。比较 MP4 实读帧数与本次录像接收的帧数；摄像头枚举的 30 fps 不能代替这项检查。完成后再决定是否另开实验去掉第二次 MJPEG 复制。

**现在动手的第一步**：只做第一课。写下你对两次运行的帧数预测，再运行命令，把两行直播计数和两份 MP4 的实读帧数记在一起。等你能解释“直播只收到一部分，录像为什么仍完整”，再去改 `build_pipeline`。

