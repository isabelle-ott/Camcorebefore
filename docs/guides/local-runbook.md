# CamCore 本机运行手册

本文档主要说明怎样从 Windows 进入这台电脑的 Ubuntu，运行 CamCore、找到输出文件，以及接上摄像头后怎样拍照和录像。

## 跳转目录

- [进入项目并运行 CamCore](#进入项目并运行-camcore)
- [无摄像头也能生成一个视频](#无摄像头也能生成一个视频)
- [检查摄像头](#检查摄像头)
- [拍一张照片](#拍一张照片)
- [录一段视频](#录一段视频)
- [改完代码后编译和测试](#改完代码后编译和测试)
- [常见问题](#常见问题)

## 进入项目并运行 CamCore

**在 Windows PowerShell 里**粘贴这一行。它会打开这台电脑的 WSL（注释：Windows 上的 Linux 子系统），并把当前目录切到 CamCore 项目。

```powershell
wsl -d Ubuntu-24.04 --cd /home/kevin/projects/camcore_project/Camcorebefore
```

**接下来的命令都在 Ubuntu 终端里执行。** 如果你已经打开了 Ubuntu，只需要切换目录：

```bash
cd ~/projects/camcore_project/Camcorebefore
```

**平时只想把程序跑起来，执行这一条就够了**：

```bash
./build-ninja/camcore doctor --json
```

看到包含 `camcore_version` 和 `probes` 的报告，就说明程序已启动并完成诊断。这台电脑实测版本为 `0.2.0`。某项显示 `unknown` 表示本次诊断未能确认该项，可查看同项的 `reason`。想让报告分行显示，可以用：

```bash
./build-ninja/camcore doctor --json | python3 -m json.tool
```

CamCore 按子命令运行，执行完会回到提示符。如果提示找不到程序，先看[编译步骤](#改完代码后编译和测试)。用完输入 `exit` 可退出 Ubuntu。

## 无摄像头也能生成一个视频

想先看一个实际文件，在项目目录复制下面这段。它运行项目自带的编码测试，把三帧合成彩条送入 CamCore 的 H.264 写入器，并保留生成的 MP4。

```bash
mkdir -p build-ninja/demo
TMPDIR="$PWD/build-ninja/demo" CAMCORE_KEEP_MEDIA_ARTIFACT=1 \
  ctest --test-dir build-ninja -V -R '^GstreamerH264WriterTest\.WritesThreeJpegFramesIntoFinalizedMp4$'
```

看到 `1/1` 通过，输出中的 `MEDIA_ARTIFACT=` 就是文件位置。运行下面这行，用 Windows 文件资源管理器打开目录，双击最新的 `*-three-frames.mp4`。样片只有三帧，播放会很快结束。

```bash
(cd build-ninja/demo && explorer.exe .)
```

## 检查摄像头

先看 **Ubuntu 能否看到摄像头**：

```bash
ls -l /dev/video*
```

- **显示 `No such file or directory`**：这就是本次核对时这台电脑的状态。你仍可运行上面的诊断和样片测试。若摄像头插在 Windows 主机上，可按微软说明将 USB（注释：通用串行总线）设备连接到 WSL 2，再检查设备节点；若插在 Orange Pi 上，拍照和录像命令应在板端已构建的项目中执行。[微软 WSL 连接 USB 设备说明](https://learn.microsoft.com/zh-cn/windows/wsl/connect-usb)
- **看到 `/dev/video0`**：单独运行下面的探测命令。示例使用项目验证过的设备路径；如果图像采集节点编号不同，把后续命令中的 `/dev/video0` 换成实际路径。

```bash
./build-ninja/camcore probe --device /dev/video0 --json
```

查看 `formats` 和 `target`。当前项目的目标模式是 `MJPG`（注释：每帧使用 JPEG 压缩）和 `1280×720`，目标帧率为每秒 30 帧。如果报告给出 `probe_incomplete`，可能已经读到部分格式；可用下一节实际拍一张确认。如果是 `invalid_device_path`，先核对设备节点。

## 拍一张照片

确认设备可见后，复制下面这段。每次执行都创建一个新的输出目录，方便保留之前的照片。

```bash
photo_dir=$(mktemp -d "$PWD/build-ninja/photo-XXXXXX")
./build-ninja/camcore capture-one --device /dev/video0 --output "$photo_dir/frame.jpg" --json
```

看到 `"status":"captured"` 后，在**同一个终端**运行下面这行，即可从 Windows 打开照片所在目录：

```bash
(cd "$photo_dir" && explorer.exe .)
```

## 录一段视频

先录 3 帧验证设备和编码器。这里的 `--frames` 是要送入编码管线的**帧数**。每次运行整段都会生成独立目录，因为录像命令会拒绝覆盖同名 MP4。

```bash
record_dir=$(mktemp -d "$PWD/build-ninja/record-XXXXXX")
./build-ninja/camcore record-h264 --device /dev/video0 --output "$record_dir/clip.mp4" --frames 3 --json
```

正常完成时，报告会给出 `"status":"completed"`，且 `stats.pushed_to_appsrc` 等于 `3`。想录久一些，把上面命令的 `--frames 3` 改成 `--frames 30`，重新运行整段。录像过程中可按 **Ctrl+C** 请求停止，等程序输出报告并回到提示符后再查看文件。

```bash
(cd "$record_dir" && explorer.exe .)
```

如果还要检查文件里的实际编码和帧数，可以使用下面的命令。这台 Ubuntu 尚未安装 `ffprobe`，需要时先执行 `sudo apt install ffmpeg`。3 帧录像应看到 `codec_name=h264` 和 `nb_read_frames=3`。

```bash
ffprobe -v error -select_streams v:0 -count_frames \
  -show_entries stream=codec_name,width,height,nb_read_frames \
  -of default=noprint_wrappers=1 "$record_dir/clip.mp4"
```

在安装了 FFmpeg 的 Linux 开发板上，继续检查完整解码与摄像头释放。先确认没有其他程序在用同一设备，然后在录像命令退出后运行。

```bash
ffmpeg -nostdin -v error -xerror -i "$record_dir/clip.mp4" -f null -
fuser -v /dev/video0
./build-ninja/camcore capture-one --device /dev/video0 --output "$record_dir/reopen.jpg" --json
```

解码应成功，`fuser` 应不再列出录像进程，重新拍照应返回 `captured`。首帧前主动停止时没有可供解码的 MP4，单独核对退出状态和设备释放。

## 改完代码后编译和测试

在 Ubuntu 的项目根目录，按需要选一条。快捷命令定义在仓库的 [Makefile](../../Makefile) 中。

| 我想做什么 | 输入什么 |
| --- | --- |
| 忘了有哪些常用命令 | `make help` |
| 第一次编译，或改完源码重新编译 | `make` |
| 编译并运行全部测试 | `make test` |

`make test` 已包含编译步骤，可以直接执行。上文的诊断、拍照和录像通过编译出的 `./build-ninja/camcore` 运行，例如 `./build-ninja/camcore doctor --json`。

2026-12-05 在这台电脑上实测：配置和编译成功，237 项测试全部通过，三帧样片已生成。实机拍照和录像需要 Ubuntu 识别到兼容的摄像头。

## 常见问题

| 终端现象 | 下一步 |
| --- | --- |
| PowerShell 提示无法识别 `./build-ninja/camcore` | 先执行[进入 Ubuntu 的命令](#进入项目并运行-camcore)，再运行程序。 |
| Ubuntu 提示找不到程序或构建目录 | 运行 `pwd`。路径应以 `camcore_project/Camcorebefore` 结尾；回到项目后按[编译步骤](#改完代码后编译和测试)操作。 |
| 只打印 `Usage: camcore ...` | 复制对应小节的整行命令，保留参数顺序和末尾的 `--json`。 |
| 设备存在，但打开时报 `Permission denied` 或设备忙 | 用 `ls -l /dev/video0` 和 `id` 对照设备权限与当前用户组；若另一个程序正占用摄像头，关闭它再试。 |
| 录像报告 `gstreamer_element_missing` | 查看报告指出的插件。若缺的是 H.264 编码器，用 `gst-inspect-1.0 x264enc` 检查；本机该插件已就绪。 |
| 想直接播放局域网直播 | 本地版本提供诊断、探测、单帧拍照和 MP4 录像四个命令。板端 RTSP（注释：实时流协议）原型与本地集成进度见[验收记录](../sprint-progress.md)。 |
