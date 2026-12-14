# CamCore

面向 Linux 开发板的 C++17 摄像头采集和录像项目。后续目标是让录像、实时直播和多客户端共用一条采集与编码管线。

**[从《CamCore 开发路线与验收指南》开始](roadmap.md)**　先确认[当前进度](sprint-progress.md)，再按路线图对应章节开发。当前本地命令支持环境诊断、设备探测、单帧拍照和 H.264 录像。板端直播原型与本地工程分开验证。

| 要查什么 | 从这里开始 |
| --- | --- |
| 在这台电脑上运行 CamCore | [本机运行手册](guides/local-runbook.md) · [无摄像头生成样片](guides/local-runbook.md#无摄像头也能生成一个视频) |
| 学习同时录像和直播 | [用 tee 从单编码分出 MP4 和 RTSP](guides/tee-record-rtsp.md) |
| 接口与协作规则 | [诊断报告](reference/doctor_contract.md) · [设备资源归属](reference/unique-fd.md) · [仓库协作指南](guides/repository-guidelines.md) |
| 板端排查 | [实测帧率偏低](learn_log/2026-09-09_day1_frame_rate_mismatch.md) · [设备身份](learn_log/后续需要了解的知识点.md) · [开发板网络](learn_log/2026-07-27_orangepi_ssh_network.md) |

## 源码阅读入口

从 [main.cpp](../src/cli/main.cpp) 进入[录像命令](../src/cli/h264_record_command.cpp)，沿[采集生产者](../src/capture/capture_producer.cpp) → [帧池](../src/frame/frame_pool.hpp) → [队列](../src/frame/bounded_frame_queue.hpp) → [媒体写入器](../src/media/gstreamer_h264_writer.cpp) 跟踪一帧。设备初始化与清理见[采集会话](../src/capture/v4l2_capture.cpp)。[测试目录](../tests/)按对应模块组织。

## 构建与测试

在 Linux 项目根目录执行。需要支持 C++17 的编译器、CMake 3.20 或更新版本、Ninja、pkg-config 及 GStreamer Core/App 1.20 或更新版本的开发包。首次配置默认下载 nlohmann/json，开启测试时还需 GoogleTest。

```bash
cmake -S . -B build-ninja -G Ninja -DBUILD_TESTING=ON
cmake --build build-ninja
ctest --test-dir build-ninja --output-on-failure
```

也可使用 `make test`。非系统安装的 GStreamer 可在配置时传入 `-DCAMCORE_GSTREAMER_ROOT=/path/to/prefix`。已有离线源码时，分别指定 `FETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON` 和 `FETCHCONTENT_SOURCE_DIR_GOOGLETEST` 的绝对路径，再加 `-DFETCHCONTENT_FULLY_DISCONNECTED=ON`。

录像要求运行时能找到 `appsrc`、`jpegparse`、`jpegdec`、`videoconvert`、`x264enc`、`h264parse`、`mp4mux` 和 `filesink`。无摄像头时可先执行[三帧样片检查](roadmap.md#主机检查三帧样片)。
