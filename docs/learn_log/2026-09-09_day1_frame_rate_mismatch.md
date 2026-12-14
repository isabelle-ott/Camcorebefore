# 2026-09-09 - Day 1 摄像头帧率不匹配排查

本文档主要记录 Astra Pro 摄像头在 1280×720 模式下声明支持 30 帧/秒、实测平均约 12.30 帧/秒的排查过程、验收结论和后续定位顺序。

## 1. 问题与结论

Orange Pi 上的 Astra Pro 摄像头明确枚举出 `MJPG 1280x720@30 fps`，驱动也接受
`--set-parm=30`，CamCore 的目标模式判断返回 `present`。但是，真实 MMAP 抓取
120 帧耗时 9.76 秒，平均约 12.30 fps，`v4l2-ctl` 后段显示约 12.90 fps，没有
达到持续 30 fps。

本次解决了**验收结论不清楚**的问题：

- `MJPG 1280x720@30` 的能力枚举和 CamCore probe 通过。
- 真实采集链路没有证明能够持续 30 fps，不能把枚举结果写成实测性能。
- 120 帧均可解码，说明不是文件损坏或把 metadata 节点当成图像节点。
- 去掉文件写入后仍明显低于 30 fps，因此不能把问题简单归因于磁盘。
- Day 1 的 probe 验收通过；实际吞吐问题保留，后续采集阶段继续定位。

本次没有找到造成低帧率的最终根因，也没有通过修改代码或设备配置把实际帧率
提升到 30 fps。因此，“解决”指正确区分能力、配置和实际吞吐，并留下可复核的
证据；不表示性能问题已经修复。

## 2. 为什么看起来互相矛盾

排查时出现了四种不同的“帧率”。它们含义不同，不能相互替代。

| 观察 | 本次结果 | 它能证明什么 |
| --- | --- | --- |
| `VIDIOC_ENUM_FRAMEINTERVALS` | `MJPG 1280x720` 包含 `1/30` | 驱动声明该模式可选 |
| `--set-parm=30` / `--get-parm` | 显示 `30.000 (30/1)` | 驱动接受并读回请求值 |
| 120 帧墙钟时间 | 9.76 秒，约 12.30 fps | 本次真实交付吞吐 |
| `ffprobe` 对裸 MJPEG 显示 `25/1` | `r_frame_rate=25/1` | 裸流解复用器采用的默认解释，不能证明采集帧率 |

裸 MJPEG 文件是一系列 JPEG 图像的拼接，没有容器时间戳。`ffprobe` 可以正确统计
图像数量和尺寸，但它显示的 `25/1` 不是摄像头真实时间测量。因此，本次使用“收到
的帧数 ÷ 墙钟耗时”判断实际吞吐，并用 `ffmpeg` 完整解码验证帧内容。

## 3. 分层排查过程

### 3.1 先确认没有选错节点

板端有两个节点：

```text
/dev/video0  Video Capture
/dev/video1  Metadata Capture
```

`v4l2-ctl --list-devices`、`udevadm info`、`by-id` 和 `by-path` 一致证明：

- `/dev/video0` 对应 `uvcvideo` 的 RGB capture 节点。
- USB 身份是 `2bc5:0501`，设备为 Astra Pro HD Camera。
- `/dev/video1` 只提供 UVC payload metadata，不能用于 RGB 图像测试。
- `ubuntu` 用户属于 `video` 组，对 `root:video` 的 `/dev/video0` 有读写权限。

相关命令：

```bash
v4l2-ctl --list-devices
v4l2-ctl -d /dev/video0 --all
v4l2-ctl -d /dev/video1 --all
udevadm info --query=property --name=/dev/video0
readlink -f /dev/v4l/by-id/usb-Astra_Pro_HD_Camera_Astra_Pro_HD_Camera-video-index0
```

### 3.2 核对模式是否真的被枚举

```bash
v4l2-ctl -d /dev/video0 --list-formats-ext
```

关键输出为：

```text
[1]: 'MJPG' (Motion-JPEG, compressed)
    Size: Discrete 1280x720
        Interval: Discrete 0.033s (30.000 fps)
        Interval: Discrete 0.067s (15.000 fps)
```

当前 CamCore V4L2 核心也在板端原生编译运行，得到：

```text
driver=uvcvideo
effective_caps=0x4200001
target_mjpg_1280x720_interval_1_30=present
cleanup_errno=0
```

这一步证明 probe 的 `present` 判断与内核枚举一致。它是只读能力探测，不执行持续
采集，因此不能据此声称运行时达到 30 fps。

### 3.3 用固定帧数和墙钟时间测真实抓取

```bash
/usr/bin/time -f 'capture_elapsed_seconds=%e' \
  v4l2-ctl -d /dev/video0 \
  --set-fmt-video=width=1280,height=720,pixelformat=MJPG \
  --set-parm=30 \
  --stream-mmap=4 \
  --stream-count=120 \
  --stream-poll \
  --stream-to=/tmp/camcore-day1-camera.mjpg
```

本次观察：

```text
Frame rate set to 30.000 fps
capture_elapsed_seconds=9.76
后段显示约 12.90 fps
dropped buffers: 1
```

若持续 30 fps，120 帧理论上约需 4 秒；9.76 秒明显不符合。平均吞吐按实际墙钟
时间计算为：

```text
120 / 9.76 = 12.30 fps
```

### 3.4 验证文件和帧本身没有损坏

```bash
ffprobe -v error -f mjpeg -count_frames -select_streams v:0 \
  -show_entries stream=codec_name,width,height,r_frame_rate,nb_read_frames \
  -of default=noprint_wrappers=1 \
  /tmp/camcore-day1-camera.mjpg

ffmpeg -hide_banner -loglevel error -f mjpeg \
  -i /tmp/camcore-day1-camera.mjpg -f null -
```

结果为：

```text
codec_name=mjpeg
width=1280
height=720
nb_read_frames=120
ffmpeg decode exit_code=0
```

因此，低帧率不是因为只写入了一部分帧，120 帧都存在且可解码。

### 3.5 去掉文件写入，排除明显的磁盘瓶颈

又执行了不落盘的 GStreamer 测试：

```bash
/usr/bin/time -f 'elapsed_seconds=%e' \
  gst-launch-1.0 -q \
  v4l2src device=/dev/video0 num-buffers=120 \
  ! image/jpeg,width=1280,height=720,framerate=30/1 \
  ! fakesink sync=false
```

120 帧仍用了约 12.26 秒，明显低于 30 fps。`fakesink sync=false` 不等待播放时钟，
也不写文件；它会尽快消费上游交付的帧。这说明本次低吞吐并非单纯由保存 20 MB
MJPEG 文件造成。

### 3.6 核对 USB 链路

```bash
lsusb -t
```

摄像头挂在 `uvcvideo` 的 480 Mbit/s USB 2.0 链路上，没有误接到 12 Mbit/s 的
低速链路。这个观察只能排除明显的 USB 速度枚举错误，不能排除线缆、Hub、供电、
UVC 传输错误或设备内部行为。

## 4. 本次采用的处理方式

1. 保留 CamCore 的精确模式判断：离散帧间隔必须等于原始 rational `1/30`，不把
   浮点显示值或实际吞吐混进 capability probe。
2. Day 1 只将“目标模式存在、真实 QUERYCAP 可读、帧内容可解码”标为通过。
3. 在进度和验收报告中明确写入 9.76 秒、约 12.30 fps 和一次 dropped buffer，
   不使用“稳定 30 fps”表述。
4. 将真实性能问题移交到后续 capture 测量阶段，不为了让 Day 1 变绿而修改测试、
   删除失败数据或用固定输入编码速度代替摄像头速度。

这套处理避免了两个常见误判：看到 `--set-parm=30` 就宣称实采 30 fps，以及看到
裸 MJPEG 的 `ffprobe r_frame_rate=25/1` 就认为摄像头被设置成了 25 fps。

## 5. 后续定位顺序

如果恢复采集性能排查，按以下顺序进行：

1. 在自研 DQBUF 循环记录每帧 `sequence`、内核 timestamp、进程接收时间和超时，
   区分摄像头没产生帧、内核丢帧和用户态消费不及时。
2. 预热后做多轮至少 30 秒的测试，分别统计首帧延迟、稳定阶段 fps、序号缺口和
   dropped buffer，避免短测启动时间影响结论。
3. 对比 `MJPG 1280x720@30`、`MJPG 1280x720@15` 与 `MJPG 640x480@30`，判断问题
   是否与分辨率、声明帧率或单帧大小相关。
4. 测试光照与曝光设置。部分 UVC 摄像头在低光下会延长曝光，但必须用实际 control
   读回和 timestamp 证明，不能直接把它写成当前根因。
5. 每轮测试后检查 `dmesg` 中的 `uvcvideo`、USB reset、带宽、超时和传输错误；
   必要时更换线缆、Hub、端口或独立供电后做同样的可比较测试。
6. 同时记录 CPU 占用和调度延迟。当前 MJPEG 测试只抓取压缩数据，没有进行 JPEG
   解码或 H.264 编码，因此软件编码速度不能解释这次 capture 低帧率。

## 6. 证据

- [Day 1 收口报告](../../evidence/day1/20260909-closeout/summary.md)
- [目标板 HIL 原始输出](../../evidence/day1/20260909-closeout/target-hil-raw.txt)
- [帧率与时间来源的改进计划](../roadmap.md#12-帧率与时间来源)

原始日志 SHA-256：

```text
dcab576afbf49188f4ff5156ceb199d8787551815042e3dda0d8713f6408b1b8
```
